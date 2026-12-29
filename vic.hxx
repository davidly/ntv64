#pragma once
#include "machine.hxx"
#include <array>
#include <algorithm>
#include <cstdint>
#include "mos6502.hxx"
#include "cartridge.hxx"

extern const uint8_t *characterROM;

namespace vic {
// Raster position in system clocks including CPU stalls. Sprite zero
// starts on cycle 58 on PAL and cycle 59 on the 65-cycle NTSC chip.
inline bool ntsc=false;
constexpr unsigned palCycles=63,ntscCycles=65,palLines=312,ntscLines=263;
inline unsigned lineCycles=palCycles,frameLines=palLines,frameCycles=palCycles*palLines;
inline unsigned spriteStart=57,earlySlots=10;
inline int lineDots=504;
inline void setTiming(bool useNTSC) {
    ntsc=useNTSC;
    machine::clockHz=ntsc ? 1022727 : 985248;
    machine::mainsHz=ntsc ? 60 : 50;
    lineCycles=ntsc ? ntscCycles : palCycles;
    frameLines=ntsc ? ntscLines : palLines;
    frameCycles=frameLines*lineCycles;
    lineDots=8*lineCycles;
    spriteStart=ntsc ? 58 : 57;
    earlySlots=16-(lineCycles-spriteStart);
}
// The 6567R8 repeats eight horizontal positions near the end of
// the line. The active picture starts on the same dot on both chips.
inline unsigned rasterX(unsigned t) {
    if (!ntsc) return (404+t)%504;
    return (412+t-(t>=496 ? 8 : 0))%512;
}
inline unsigned phase=0;
inline bool mos8565=false,mos6569r1=false;

// CIA1 PB4 shares the active-low light pen input with joystick 1 fire.
// Timing follows VICE viciisc/vicii-lightpen.c and vicii-cycle.c.
struct LightPen {
    bool low=false,pulse=false,latched=false;
    int aim=-1;
    unsigned aimX=0;
    void pin(bool levelLow) {
        if (levelLow && !low) pulse=true;
        low=levelLow;
    }
    void clock(unsigned row,unsigned dot) {
        // The first clock still belongs to the old frame for the pen.
        // Sample PB4 on clock two, including a change on clock one.
        bool start=!row && dot==1;
        bool held=start && low;
        if (start) latched=false;
        bool hit=aim==int(row*lineCycles+dot);
        if (hit) aim=-1;
        bool edge=pulse;
        pulse=false;
        if ((!row && !dot) || latched || !(edge || held || hit)) return;
        latched=true;
        if (row+1==frameLines && dot) return;
        // PB4 has already advanced to the clock following the write.
        // X counts pairs of dots. The 8565 samples one pair earlier.
        unsigned x=rasterX(8*dot)/2-(mos8565 ? 1 : 0);
        memory[0xd013]=held ? (ntsc ? 0xd5 : 0xd1) : hit ? aimX : x;
        memory[0xd014]=uint8_t(row);
        if (!mos6569r1 || held) memory[0xd019]|=8;
    }
};
inline LightPen pen;
inline bool frameStartPending=false;
// Earliest instruction boundary that can see the new request, relative
// to this CPU slice. A register write can cause a match mid-scanline.
inline unsigned rasterReady=0;
inline unsigned collisionReady[2]{};
// Each collision source generates a request only when its latch changes
// from empty to nonempty. Reading the sprite bits does not acknowledge IRQ.
inline void collision(unsigned address,unsigned sprites,unsigned ready=0) {
    if (!memory[address]) {
        unsigned bit=address==0xd01e ? 4 : 2;
        if (!(memory[0xd019]&bit)) collisionReady[address-0xd01e]=ready;
        memory[0xd019]|=bit;
    }
    memory[address]|=sprites;
}
inline bool irqPending() { return memory[0xd019]&memory[0xd01a]&15; }
inline unsigned untilSample() {
    const unsigned sample=251*lineCycles;
    return phase<sample ? sample-phase : frameCycles-phase+sample;
}
// The 6510 polls IRQ on the penultimate instruction cycle. A raster
// match arrives on clock one (clock two on line zero). Keep the raw
// D019 latch visible and leave older or independent requests alone.
inline bool irqSampled(unsigned cycles) {
    if (!irqPending()) return false;
    unsigned pending=memory[0xd019]&memory[0xd01a];
    return (pending&8) || ((pending&1) && cycles>=rasterReady) ||
           ((pending&4) && cycles>=collisionReady[0]) ||
           ((pending&2) && cycles>=collisionReady[1]);
}
inline unsigned line(unsigned cycles) { return ((phase+cycles)%frameCycles)/lineCycles; }

// The raster counter changes on the second clock of line zero.
// Keep beam and DMA timing independent of the CPU-visible counter.
inline unsigned rasterCounter(unsigned cycles) {
    unsigned pos=(phase+cycles)%frameCycles;
    return pos ? pos/lineCycles : frameLines-1;
}

// DEN need only be high for one cycle on raster $30 to arm this frame.
// YSCROLL is sampled again on each access, including after writes to $d011.
inline bool displayLatched=false;
inline const uint8_t *source(unsigned offset);
inline int screenBase();

struct SpriteDMA {
    // MCBASE is the first byte of a row. MC increments after each
    // access and wraps within the 64-byte block, even after a crunch.
    uint8_t base[8]{},mc[8]{},pointer[8]{};
    uint8_t active=0,display=0,repeat=0,crunch=0;
    unsigned request=0,fetch=0;
    struct Data {
        uint8_t visible=0;
        uint8_t bytes[8][3]{};
    };
    // The CPU can finish an instruction after crossing a raster boundary.
    // Keep earlier data intact until the renderer catches up.
    Data lines[4]{};
    Data& lineData(unsigned row) { return lines[row==frameLines ? 0 : row%4]; }

    void sample(unsigned row,unsigned dot) {
        if (dot==spriteStart-3) request=fetch=0;
        bool lateZero=ntsc && dot==spriteStart-2 && !(active&1);
        for (int i=0;i<8;++i) {
            unsigned bit=1u<<i;
            if (!(active&bit) && (memory[0xd015]&bit) &&
                memory[0xd001+2*i]==uint8_t(row)) {
                active|=bit;
                base[i]=0;
                repeat&=~bit;
            }
            if (!(active&bit)) continue;
            request|=31u<<(2*i);
            fetch|=3u<<(2*i+3);
        }
        // A late start leaves only two BA warning clocks. Sprite 0
        // misses its first Phi2 slot, though the byte counter advances.
        if (lateZero) fetch&=~(1u<<3);
        // Both chips sample expansion on clock 56. On the 6567R8
        // DMA can also start on clock 57, too late to repeat row zero.
        if (dot==55) repeat=(repeat^active)&memory[0xd017];
    }

    void expansionWrite(uint8_t value,unsigned cycles) {
        unsigned clock=(phase+cycles-1)%lineCycles+1;
        uint8_t cleared=memory[0xd017]&~value;
        if (clock==15) crunch|=repeat&cleared;
        repeat&=value;
        // Preserve the PAL clock-56 write behavior. The NTSC chip
        // has sampled expansion before the CPU writes on that clock.
        if (!ntsc && clock==56) repeat|=active&value&~memory[0xd017];
    }

    void advanceRow() {
        for (int i=0;i<8;++i) {
            unsigned bit=1u<<i;
            if (!(active&bit)) continue;
            // PAL VIC-II rule 7a. Alternate bits use AND and OR when
            // expansion is cancelled just before the MCBASE transfer.
            if (crunch&bit)
                base[i]=(0x2a&(base[i]&mc[i]))|(0x15&(base[i]|mc[i]));
            else if (!(repeat&bit)) base[i]=mc[i];
            if (base[i]==63) active&=~bit;
        }
        crunch=0;
    }

    // Sprite 0 starts on PAL cycle 58. The pairs for 3..7 wrap to
    // cycles 1..10. Their data belongs to the same displayed line.
    void access(unsigned row,unsigned dot,unsigned half) {
        unsigned slot=dot>=spriteStart ? dot-spriteStart : dot+lineCycles-spriteStart;
        unsigned i=slot/2;
        auto& data=lineData(dot>=spriteStart ? row+1 : row);
        if (dot==spriteStart && !half) {
            display&=active;
            for (int n=0;n<8;++n) {
                mc[n]=base[n];
                if ((active&(1<<n)) && memory[0xd001+2*n]==uint8_t(row))
                    display|=1<<n;
            }
            data.visible=display;
        }
        unsigned part=2*(slot&1)+half;
        if (!part) {
            pointer[i]=*source(screenBase()+1016+i);
            return;
        }
        if (!(active&(1<<i))) return;
        bool missed=!i && part==1 && (request&1) && !(fetch&(1u<<3));
        data.bytes[i][part-1]=missed ? 0xff : *source(64*pointer[i]+mc[i]);
        mc[i]=(mc[i]+1)&63;
    }
};
inline SpriteDMA dma;
#ifdef TEST_SCROLL
inline unsigned stalledClocks=0,spriteClocks=0;
#endif

// Bit zero of writes is the first clock of this instruction. A pending
// write can complete during a BA warning but never while AEC is low.
inline unsigned busWait(unsigned elapsed,unsigned count,unsigned writes) {
    // Divide by constants so ARM cores without integer division avoid
    // two runtime library calls per instruction. Preserve frame wrap.
    unsigned pos=phase+elapsed;
    if (pos>=frameCycles) pos=ntsc ? pos%(ntscCycles*ntscLines) : pos%(palCycles*palLines);
    unsigned row=ntsc ? pos/ntscCycles : pos/palCycles;
    unsigned dot=pos-row*lineCycles;
    unsigned delay=0;
    while (count) {
        if ((!row && dot==1) || pen.pulse || pen.aim>=0) pen.clock(row,dot);
        if (row==0) displayLatched=false;
        if (row==48 && (memory[0xd011]&16)) displayLatched=true;
        bool bad=displayLatched && row>=48 && row<=247 && !((row^memory[0xd011])&7);
        // Most instructions are entirely inside an uncontended interval.
        if (pen.aim<0 && dot>=10 && dot+count<=54 && (!bad || dot+count<=11)) {
            if (dma.active && dot<=15 && dot+count>15) dma.advanceRow();
            break;
        }
        unsigned warning=spriteStart-3;
        if (dot==warning || dot==warning+1) dma.sample(row,dot);
        if (dot>=spriteStart || dot<earlySlots) dma.access(row,dot,0);
        if (dot==15 && dma.active) dma.advanceRow();
        bool blocked=false;
        if (dot>=warning || dot<earlySlots) {
            unsigned slot=1u<<(dot>=warning ? dot-warning : dot+lineCycles-warning);
            blocked=(dma.request&slot) && (!(writes&1) || (dma.fetch&slot));
#ifdef TEST_SCROLL
            if (blocked) ++spriteClocks;
#endif
        } else if (bad && dot>=11 && dot<54 && (dot>=14 || !(writes&1))) {
            // No CPU access can change YSCROLL before cycle 55.
            if (dot<15 && dma.active) dma.advanceRow();
            if (pen.aim>=0 && unsigned(pen.aim)/lineCycles==row && pen.aim%lineCycles<54)
                pen.clock(row,pen.aim%lineCycles);
            delay+=54-dot;
            dot=54;
            continue;
        }
        if (dot>=spriteStart || dot<earlySlots) dma.access(row,dot,1);
        if (blocked) ++delay;
        else {
            writes>>=1;
            --count;
        }
        if (++dot==lineCycles) {
            dot=0;
            if (++row==frameLines) row=0;
        }
    }
#ifdef TEST_SCROLL
    stalledClocks+=delay;
#endif
    return delay;
}

// CIA2 PA0/PA1 select a 16K bank (active low, input pins pulled high).
// VIC addresses below are bank-relative, including sprite pointers.
inline unsigned bank() { return (~memory[0xdd00] & memory[0xdd02] & 3)<<14; }
inline std::array<uint8_t,65536> hiddenRAM{};
inline const uint8_t *source(unsigned offset) {
    if (cart::mode==cart::Ultimax && offset>=0x3000)
        return cart::page(true)+(offset&8191);
    unsigned addr=bank()+offset;
    if ((addr&0x7000)==0x1000) return characterROM+(addr&4095);
    if ((addr>=0xa000 && addr<0xc000) || addr>=0xd000) return hiddenRAM.data()+addr;
    return memory+addr;
}
inline int screenBase() { return (memory[0xd018]>>4)*1024; }
// Can the renderer still read this bank-relative byte? Sprite pointers and
// data are fetched on their own clocks. Other stores need no beam catch-up.
inline bool displayed(unsigned offset) {
    if (offset-unsigned(screenBase())<1024) return true;
    unsigned size=memory[0xd011]&32 ? 8192 : 2048;
    unsigned base=(memory[0xd018]&(size==8192 ? 8 : 14))*1024;
    return offset-base<size || offset==0x3fff || offset==0x39ff;
}
inline const uint8_t *font() { return source((memory[0xd018]&14)*1024); }

// Low nibble is the palette index. Bit 4 marks foreground for sprite
// priority and collision, bit 5 marks the closed border.
constexpr int foreground=16, border=32;
struct Cell {
    uint8_t code,ink;
};
inline Cell matrixCell(int cell) {
    return {source(screenBase())[cell],uint8_t(memory[0xd800+cell]&15)};
}
inline uint8_t graphicByte(Cell c,int cell,int row) {
    // ECM forces graphics address bits 9 and 10 low, even in bitmap mode.
    bool extended=memory[0xd011]&64;
    if (memory[0xd011]&32)
        return *source((memory[0xd018]&8)*1024+8*(extended ? cell&0x33f : cell)+row);
    return font()[8*(extended ? c.code&63 : c.code)+row];
}
inline int decode(Cell c,int bits,int bit) {
    auto v=memory+0xd000;
    bool bitmap=v[0x11]&32, multi=v[0x16]&16;
    if (v[0x11]&64) {
        // Invalid ECM combinations blank color output but retain the
        // foreground mask for sprite priority and collision detection.
        if (bitmap || multi) {
            if (multi && (bitmap || (c.ink&8))) bit&=~1;
            return (bits&(128>>bit)) ? foreground : 0;
        }
        return (bits&(128>>bit)) ? foreground|c.ink : v[0x21+(c.code>>6)]&15;
    }
    if (multi && (bitmap || (c.ink&8))) {
        int pair=(bits>>(6-(bit&6)))&3;
        if (!bitmap) {
            int color=pair==3 ? c.ink&7 : v[0x21+pair]&15;
            return color|(pair>=2 ? foreground : 0);
        }
        switch (pair) {
        case 0: return v[0x21]&15;
        case 1: return c.code>>4;
        case 2: return foreground|(c.code&15);
        default: return foreground|c.ink;
        }
    }
    bool on=bits&(128>>bit);
    if (bitmap) return on ? foreground|(c.code>>4) : c.code&15;
    return on ? c.ink|foreground : v[0x21]&15;
}

// Live RAM view while the BASIC editor is stopped at READY.
inline int background(int x,int y,int cursor=-1) {
    auto v=memory+0xd000;
    int h=v[0x16], vertical=v[0x11];
    if (!(vertical&16) || (!(h&8) && (x<7 || x>=311)) ||
        (!(vertical&8) && (y<4 || y>=196))) return border|(v[0x20]&15);
    x-=h&7;
    y+=3-(vertical&7);
    if (x<0 || y<0 || y>=200) return v[0x21]&15;
    int cell=y/8*40+x/8;
    auto c=matrixCell(cell);
    int bits=graphicByte(c,cell,y%8);
    if (!(vertical&32) && bank()+screenBase()+cell==cursor) {
        bits^=255;
        c.ink=memory[0x286]&15;
    }
    return decode(c,bits,x&7);
}

// Both the display and collision latches use the same opaque sprite dots.
// Visit sprite 0 first so it wins priority over higher-numbered sprites.
// Static snapshot for paused BASIC and non-raster collision sampling.
template<class Plot> void sprites(Plot plot) {
    auto reg=memory+0xd000;
    uint8_t enabled=reg[0x15];
    for (int i=0;i<8;++i) {
        int mask=1<<i;
        if (!(enabled&mask)) continue;
        int left=reg[2*i]+((reg[0x10]&mask)?256:0)-24;
        int top=reg[2*i+1]-50;
        int sx=(reg[0x1d]&mask)?2:1,sy=(reg[0x17]&mask)?2:1;
        auto data=source(*source(screenBase()+1016+i)*64);
        bool multi=reg[0x1c]&mask;
        // In multicolor mode a pair occupies two dots before X expansion.
        // 00 is transparent. 01 and 11 use the shared VIC colors.
        const uint8_t colors[]={0,reg[0x25],reg[0x27+i],reg[0x26]};
        for (int row=0;row<21*sy;++row) {
            int y=top+row;
            if (y<0 || y>=200) continue;
            for (int col=0;col<24*sx;++col) {
                int x=left+col;
                if (x<0 || x>=320) continue;
                int bit=col/sx;
                uint8_t b=data[3*(row/sy)+bit/8];
                int index=multi ? (b>>(6-(bit&6)))&3 : ((b&(128>>(bit%8))) ? 2 : 0);
                if (!index) continue;
                bool fg=background(x,y)&foreground;
                plot(x,y,i,fg,colors[index]&15);
            }
        }
    }
}

// The monitor captures lines even when a program polls $d012 with IRQs
// disabled. Keep the last finished image separate from the one being drawn.
constexpr int width=384,height=272,left=32,top=36,firstLine=51-top;
using Layer=std::array<uint8_t,width*height>;
using Picture=std::array<uint8_t,width*height>;
inline Layer layers[2]{};
inline Picture pictures[2]{};
inline unsigned drawing=0,nextLine=0;
inline int column=0;
inline bool capture=false;
inline unsigned long long frames=0;
inline bool rasterEnabled() { return memory[0xd01a]&1; }
inline const Layer& completed() { return layers[drawing^1]; }
inline const Picture& picture() { return pictures[drawing^1]; }

// PAL 6569 border comparators and graphics sequencer. See sections
// 3.6, 3.7 and 3.9 of https://www.cebix.net/VIC-Article.txt .
struct Pipeline {
    struct Shift {
        uint32_t bits=0;
        int remaining=0,index=0;
        bool armed=false,held=false,second=false;
    } shift[8];
    int spriteTime=0;
    bool vertical=true,closePending=false,closed=true;
    bool display=false,started=false,bad=false,wake=false;
    int base=0,row=7;
    int skipped=0,unavailable=0;
    uint8_t busInk=0;
    Cell cells[40]{};
    uint8_t bitmapBackground=0;
    uint8_t graphics[40]{};
    int fetched=0,latched=0,current=-1,bit=8;

    void verticalCompare(unsigned line) {
        bool tall=memory[0xd011]&8;
        if (line==(tall ? 251u : 247u)) closePending=true;
        if (line==(tall ? 51u : 55u) && (memory[0xd011]&16)) vertical=false;
    }
    void finish(unsigned line) {
        if (closePending) vertical=true;
        closePending=false;
        if (!line) base=0;
        // On clock 58, RC=7 transfers VC to VCBASE. A bad line
        // can hold display active and wrap RC instead of going idle.
        if (display && row==7) {
            base=(base+40-skipped)&1023;
            display=bad;
        }
        if (display) row=(row+1)&7;
        if (wake) display=true;
        wake=false;
        fetched=latched=skipped=unavailable=0;
        current=-1;
        bit=8;
        started=bad=false;
    }
    void scrollWrite(unsigned elapsed,uint8_t value,uint8_t nextOpcode) {
        unsigned y=line(elapsed-1);
        int clock=(phase+elapsed-1)%lineCycles+1;
        if (clock==lineCycles || y<48 || y>247 || !displayLatched) return;
        bool was=!((y^memory[0xd011])&7), now=!((y^value)&7);
        if (was==now) return;
        // Even a single phase-one match starts the sequencer. If it
        // goes away before clock 14, RC is not reset (line crunch).
        if (clock<14 && was) display=true;
        if (clock<12) return;
        // A match after the RC test awakens the sequencer for the next
        // line without clocking RC. The last clock has no following sample.
        if (clock>=58) {
            if (now) wake=true;
            return;
        }
        if (clock>=14) bad=now; // RC was already sampled in phase one of clock 14.
        if (!now) return;
        if (clock>=14) {
            latched=std::min(40,clock-14);
            // VSP: while idle, missed graphics accesses do not advance
            // either the video counter or the matrix line index.
            if (!display) {
                skipped=latched;
                // The idle fetch immediately before a late DMA start
                // uses a partially decoded address on PAL chips.
                if (clock>=15 && clock<=54) {
                    graphics[clock-15]=*source(mos8565 ? 0x3807 : 0x38ff);
                    fetched=latched;
                }
            }
            display=true;
        }
        // BA must be low for three clocks before the VIC owns the bus.
        unavailable=clock-11;
        busInk=nextOpcode&15;
    }
    void fetch(unsigned line,int end,bool graphicsNeeded=true) {
        // Sample the row counter reset at clock 14. A change to YSCROLL
        // later in the line cannot retarget bytes already in the pipeline.
        if (!started && end>left-28) {
            started=true;
            bad=displayLatched && line>=48 && line<=247 && !((line^memory[0xd011])&7);
            if (bad) {
                row=0;
                display=true;
            }
        }
        // Cycle 15 starts a bad-line matrix/color fetch. The following
        // clock fetches the first graphics byte, 12 dots before output.
        if (bad)
            while (latched<40 && left+8*latched-20<end) {
                int index=latched-skipped;
                cells[index]=latched<unavailable ? Cell{255,busInk}
                                                  : matrixCell((base+index)&1023);
                ++latched;
            }
        if (!graphicsNeeded) return;
        while (fetched<40 && left+8*fetched-12<end) {
            int index=fetched-skipped;
            graphics[fetched]=display && index>=0 ? graphicByte(cells[index],(base+index)&1023,row)
                                                  : *source((memory[0xd011]&64) ? 0x39ff : 0x3fff);
            ++fetched;
        }
    }
    int pixel(unsigned line,int x) {
        int h=memory[0xd016];
        // Equality matters. A timed mode change can miss both comparisons.
        if (x==((h&8) ? 320 : 311)) closed=true;
        if (x==((h&8) ? 0 : 7)) {
            if (closePending) vertical=true;
            if (!vertical) closed=false;
        }
        if (x>=0 && x<320 && (x&7)==(h&7)) {
            // Fine scrolling exposes the previous matrix color until
            // the first byte enters the high-resolution bitmap shifter.
            if (display || !vertical)
                bitmapBackground=display && x/8>=skipped ? cells[x/8-skipped].code&15 : 0;
            current=x/8;
            bit=0;
        }
        int color=memory[0xd021]&15;
        // In hires bitmap mode an open side border exposes the last
        // matrix background until the next scanline loads its first cell.
        if ((current<0 || x>=320) && (memory[0xd011]&0x60)==0x20 && !(h&16))
            color=bitmapBackground;
        if (!vertical && bit<8 && current>=0 && current<fetched)
            color=decode(display && current>=skipped ? cells[current-skipped] : Cell{},graphics[current],bit);
        if (bit<8) ++bit;
        return closed ? border|(memory[0xd020]&15) : color;
    }
    // A register write can split a cell at any dot. Keep partial cells
    // and both border comparisons on the normal pixel path. Between
    // those edges a complete high-resolution cell has just two colors.
    void render(unsigned line,uint8_t *out,int x,int end) {
        int h=memory[0xd016],v=memory[0xd011];
        if (x>=end) return;
        // A closed vertical border cannot reopen within this span. Only
        // the last shifter load and the dots since it remain observable.
        if (closed && vertical) {
            int origin=left+(h&7);
            int bitStart=x;
            int last=std::min(end-1,left+319);
            int load=last-((last-origin)&7);
            if (load>=origin && load>=x) {
                current=(load-origin)/8;
                bit=0;
                bitStart=load;
                if (display) bitmapBackground=current>=skipped ? cells[current-skipped].code&15 : 0;
            }
            bit=std::min(8,bit+end-bitStart);
            std::fill(out+x,out+end,border|(memory[0xd020]&15));
            return;
        }
        // Outside the matrix there are no shifter loads. Leave both
        // horizontal border comparisons to pixel(), including dot 320.
        if (closed && x<left) {
            int stop=std::min(end,left);
            std::fill(out+x,out+stop,border|(memory[0xd020]&15));
            bit=std::min(8,bit+stop-x);
            x=stop;
        }
        // Invalid ECM combinations stay on the pixel path.
        if (display && (!(v&64) || (!(v&32) && !(h&16))) && end-x>=8) {
            int origin=left+(h&7);
            int first=std::max({1,skipped,(x-origin+7)/8});
            int last=std::min({fetched,(end-origin)/8,(left+311-origin)/8});
            if (first<last) {
                while (x<origin+8*first) {
                    out[x]=pixel(line,x-left);
                    ++x;
                }
                if (!closed && !vertical) {
                    auto reg=memory+0xd000;
                    bool bitmap=v&32,multi=h&16;
                    for (int i=first;i<last;++i) {
                        auto c=cells[i-skipped];
                        unsigned bits=graphics[i];
                        if (multi && (bitmap || (c.ink&8))) {
                            // Four double-width dots, as in decode().
                            uint8_t colors[4]={uint8_t(reg[0x21]&15)};
                            colors[1]=bitmap ? c.code>>4 : reg[0x22]&15;
                            colors[2]=foreground|(bitmap ? c.code&15 : reg[0x23]&15);
                            colors[3]=foreground|(bitmap ? c.ink : c.ink&7);
                            for (int shift=6;shift>=0;shift-=2,x+=2)
                                out[x]=out[x+1]=colors[(bits>>shift)&3];
                            continue;
                        }
                        int fg=foreground|(bitmap ? c.code>>4 : c.ink);
                        int bg=bitmap ? c.code&15 : reg[v&64 ? 0x21+(c.code>>6) : 0x21]&15;
                        for (int b=0;b<8;++b)
                            out[x++]=(bits&(128>>b)) ? fg : bg;
                    }
                    // A later mode switch can observe the final cell's state.
                    current=last-1;
                    bitmapBackground=cells[current-skipped].code&15;
                    bit=8;
                }
            }
        }
        int stop=std::min(end,left+321);
        for (;x<stop;++x) out[x]=pixel(line,x-left);
        if (closed && x<end) {
            std::fill(out+x,out+end,border|(memory[0xd020]&15));
            bit=std::min(8,bit+end-x);
            return;
        }
        for (;x<end;++x) out[x]=pixel(line,x-left);
    }
};
inline Pipeline pipe;

// PAL X starts at 404. The captured area starts at X=496.
constexpr int viewport=504-404+24-left;
inline void paint(unsigned line,int limit) {
    if (!capture && !rasterEnabled()) {
        pipe.fetch(line,limit-viewport);
        return;
    }
    int first=pipe.spriteTime;
    if (limit<=first) return;
    pipe.spriteTime=limit;
    // Each span has a constant D011. A bottom match persists even
    // if RSEL changes before the left edge. Apply it there or, if
    // that edge already passed, when advancing to the next line.
    pipe.verticalCompare(line);
    bool visible=line>=firstLine && line<firstLine+height;
    int pos=visible ? width*(line-firstLine) : 0;
    auto out=pictures[drawing].data()+pos;
    auto dst=layers[drawing].data()+pos;
    int end=std::clamp(limit-viewport,0,width);
    if (visible && end>column) {
        pipe.fetch(line,end);
        pipe.render(line,out,column,end);
        std::fill(dst+column,dst+end,0);
        column=end;
    }
    // Replay DMA in beam order. The CPU may already have fetched the
    // next line, but each byte enters the shifter on its own half-clock.
    const uint8_t incoming=dma.lineData(line+1).visible;
    bool busy=incoming!=0;
    for (auto& sh:pipe.shift) busy|=sh.armed || sh.remaining || sh.bits;
    if (!busy) return;
    auto reg=memory+0xd000;
    uint8_t occupied[520]{};
    for (int i=0;i<8;++i) {
        int mask=1<<i;
        auto& sh=pipe.shift[i];
        auto& data=dma.lineData(i<3 ? line+1 : line);
        bool next=incoming&mask;
        // Bits left by a DMA halt must survive until the reload clears them,
        // even if a register or RAM write starts a new span in between.
        if (!next && !sh.armed && !sh.remaining && !sh.bits) continue;
        int raw=reg[2*i]+((reg[0x10]&mask)?256:0);
        // The 6567R8 compares X=384..391 twice. A DMA halt can
        // suppress the first comparison but leave the second available.
        bool repeated=ntsc && raw>=384 && raw<392;
        int target=ntsc ? (raw<412 ? raw+100+(raw>=392 ? 8 : 0) : raw-412) :
                          (raw>=504 ? -1 : raw<404 ? raw+100 : raw-404);
        // Sprite X comparison starts four dots before the CPU clock
        // used for the DMA fetch. Sprite 3 wraps across the line boundary.
        int pointerTime=(int(spriteStart)*8-4+16*i)%lineDots;
        // On the first line of sprites 3..7 the shifter still holds
        // idle bus data at the late X compare. R1 also matches $163
        // one dot late without suppressing the normal sprite row.
        bool idleRow=i>=3 && next && !(data.visible&mask);
        if (idleRow && mos6569r1 && target==455) target=456;
        int arm=int(spriteStart)*8+(idleRow ? 0 : 4);
        int t=first;
        while (t<limit) {
            // PAL dot offsets follow VICE viciisc/vicii-draw-cycle.c.
            // Hold the last pixel during DMA, stop the old stream, then
            // transfer all three fetched bytes before reopening X compare.
            if (repeated && t>raw+100) target=raw+108;
            int slot=t-pointerTime;
            if (slot<0) slot+=lineDots;
            else if (slot>=lineDots) slot-=lineDots;
            bool halted=slot>=3 && slot<15;
            if (t==arm) {
                sh.armed=next;
                if (idleRow)
                    sh.bits=0xff00ff|(uint32_t(*source(0x3fff))<<8);
            }
            if (slot==10) sh.remaining=0;
            if (slot==12) {
                auto bytes=data.bytes[i];
                sh.bits=(data.visible&mask) ?
                    (uint32_t(bytes[0])<<16)|(bytes[1]<<8)|bytes[2] : 0;
            }
            if (!halted && sh.armed && !sh.remaining && t==target) {
                // X can match again after DMA refills the shifter.
                sh.held=sh.second=false;
                sh.remaining=24;
            }
            if (!sh.remaining) {
                int event=limit;
                if (sh.armed && target>t) event=std::min(event,target);
                if (repeated && sh.armed && raw+108>t) event=std::min(event,raw+108);
                if (t<arm) event=std::min(event,arm);
                int reload=(pointerTime+12)%lineDots;
                if (t<reload) event=std::min(event,reload);
                t=event;
                continue;
            }
            if (!halted) {
                if (!sh.held) {
                    if (reg[0x1c]&mask) {
                        if (!sh.second) sh.index=sh.bits>>22;
                        sh.second=!sh.second;
                    } else sh.index=(sh.bits&0x800000) ? 2 : 0;
                }
                if ((reg[0x1d]&mask) && !sh.held) sh.held=true;
                else {
                    sh.held=false;
                    sh.bits=(sh.bits<<1)&0xffffff;
                    --sh.remaining;
                }
            }
            int index=sh.index;
            int x=t++-viewport;
            if (!index) continue;
            auto& other=occupied[t-1];
            bool covered=other!=0;
            // The collision latch trails the shifter by one clock.
            // IRQ is sampled one clock earlier than a register read.
            auto ready=[&]() {
                unsigned end=nextLine+3+(t+3)/8;
                return end>lineCycles ? end-lineCycles : 0;
            };
            if (covered) collision(0xd01e,other|mask,ready());
            other|=mask;
            if (!visible || x<0 || x>=width) continue;
            bool fg=out[x]&foreground;
            if (!covered && (!fg || !(reg[0x1b]&mask)))
                dst[x]=(reg[index==2 ? 0x27+i : index==1 ? 0x25 : 0x26]&15)+1;
            if (fg) collision(0xd01f,mask,ready());
        }
    }
}

inline void scanLine(unsigned line) {
    if (capture || rasterEnabled()) {
        paint(line,lineDots);
        pipe.finish(line);
        if (line+1==std::min(unsigned(firstLine+height),frameLines)) {
            // Keep the monitor geometry and 320x200 picture fixed.
            // Pad the shorter NTSC raster with the lower border color.
            if (ntsc) {
                int offset=width*(frameLines-firstLine);
                std::fill(pictures[drawing].begin()+offset,pictures[drawing].end(),border|(memory[0xd020]&15));
                std::fill(layers[drawing].begin()+offset,layers[drawing].end(),0);
            }
            drawing^=1;
            ++frames;
        }
    }
    else {
        // Even without video output the VIC retains matrix bytes across
        // scanlines. Graphics data is only needed up to the last bus read.
        pipe.fetch(line,width,false);
        pipe.finish(line);
    }
    pipe.spriteTime=0;
    column=0;
}

inline unsigned rasterTarget() {
    return memory[0xd012]+2*(memory[0xd011]&128);
}

inline void latchRaster(unsigned elapsed) {
    // Masking the IRQ line does not stop the raster match latch.
    if (!(memory[0xd019]&1)) {
        memory[0xd019]|=1;
        rasterReady=elapsed+2;
    }
}

// A store may cross a line during an instruction or a DMA stall.
// Complete those lines before changing any visible state.
inline void finishLines(unsigned elapsed,bool compare=true) {
    while (elapsed>=nextLine) {
        unsigned row=line(nextLine-1);
        scanLine(row);
        frameStartPending=row+1==frameLines;
        if (compare && !frameStartPending && row+1==rasterTarget())
            latchRaster(nextLine);
        nextLine+=lineCycles;
    }
    if (frameStartPending && (phase+elapsed)%frameCycles) {
        frameStartPending=false;
        if (compare && !rasterTarget()) latchRaster(nextLine-lineCycles+1);
    }
}

// Compare the old pair of counter and target values with the new pair.
// When both change together, only a false-to-true transition raises IRQ.
inline void writeTarget(unsigned elapsed,unsigned target) {
    finishLines(elapsed-1);
    finishLines(elapsed,false);
    if (rasterCounter(elapsed)==target && rasterCounter(elapsed-1)!=rasterTarget())
        latchRaster(elapsed);
}

inline void beforeAccess(unsigned elapsed,unsigned offset=0) {
    if (offset && elapsed) {
        // An IRQ poll can look back into an already completed line.
        // Repainting it would consume the new line's sprite shifters.
        if (elapsed+lineCycles<=nextLine) return;
        finishLines(elapsed-1);
        paint(line(elapsed-1),((phase+elapsed-1)%lineCycles)*8+offset);
        return;
    }
    finishLines(elapsed);
    // PAL: 8 dots per clock, X starts at 404 and wraps at 504.
    // Compare the current cycle before advancing to the next group
    // of eight dots. A cycle-56 CSEL write precedes the X=344 edge.
    int beam=(int((phase+elapsed)%lineCycles)-1)*8;
    paint(line(elapsed),beam);
}

// The VIC drives the data bus in phase one, immediately before a CPU
// read. On PAL, sprite pointers straddle the line boundary at clock 58.
inline uint8_t floatingBus(unsigned cycles) {
    unsigned pos=(phase+(cycles?cycles-1:0))%frameCycles;
    unsigned dot=pos%lineCycles, row=pos/lineCycles;
    if (dot>=10 && dot<15)
        return *source(0x3f00 | ((255-5*row-(dot-10))&255));
    if (dot>=15 && dot<55) {
        beforeAccess(cycles,7);
        if (pipe.display && pipe.fetched>int(dot-15)) return pipe.graphics[dot-15];
        return *source(memory[0xd011]&64 ? 0x39ff : 0x3fff);
    }
    if (dot>=spriteStart || dot<earlySlots) {
        unsigned slot=(dot+lineCycles-spriteStart)%lineCycles;
        unsigned i=slot/2;
        if (!(slot&1)) return *source(screenBase()+1016+i);
        if (dma.active&(1<<i)) return dma.lineData(dot>=spriteStart?row+1:row).bytes[i][1];
    }
    return *source(0x3fff);
}

// Offsets are relative to the first dot of the CPU store cycle.
inline void beforeWrite(unsigned elapsed,unsigned address,uint8_t value) {
    if (address==0xdd00 || address==0xdd02) {
        beforeAccess(elapsed);
        unsigned clock=(phase+elapsed-1)%lineCycles+1;
        if (clock<15 || clock>54) return;
        unsigned old=bank()>>14;
        unsigned next=address==0xdd00 ? (~value & memory[0xdd02] & 3)
                                       : (~memory[0xdd00] & value & 3);
        // x64sc 6569 and 6567R8: swapping the two bank pins passes
        // through bank 3 for one graphics fetch, in either direction.
        if ((old==1 && next==2) || (old==2 && next==1)) {
            auto port=memory[0xdd00], direction=memory[0xdd02];
            memory[0xdd00]&=0xfc;
            memory[0xdd02]|=3;
            beforeAccess(elapsed,8);
            memory[0xdd00]=port;
            memory[0xdd02]=direction;
        } else if (address==0xdd02 && old>next && (old^next)!=3) {
            // Releasing a single low output via DDRA leaves the old
            // bank selected for one more fetch.
            beforeAccess(elapsed,8);
        }
    } else if (address>=0xd025 && address<=0xd02e && elapsed>1) {
        // The sprite pipeline samples color four dots before border
        // color. On the 8565 the first affected dot is light gray.
        if (mos8565) {
            beforeAccess(elapsed-1,4);
            auto old=memory[address];
            memory[address]=15;
            beforeAccess(elapsed-1,5);
            memory[address]=old;
        } else beforeAccess(elapsed-1,5);
    } else if (address>=0xd020 && address<=0xd02e) {
        // The first dot retains the previous color on a 6569. On an
        // 8565 only pixels selecting the written register turn gray.
        if (mos8565) {
            if (elapsed) {
                finishLines(elapsed-1);
                paint(line(elapsed-1),((phase+elapsed-1)%lineCycles)*8);
            }
            auto old=memory[address];
            memory[address]=15;
            beforeAccess(elapsed,1);
            memory[address]=old;
        } else if (address==0xd021 && elapsed>1) {
            // PAL 6569 background color reaches the graphics pipeline
            // four dots earlier than the border color.
            beforeAccess(elapsed-1,5);
        } else beforeAccess(elapsed,1);
    } else if (address==0xd011 && mos8565 && ((memory[address]^value)&0x60)) {
        // On the 8565 both edges of BMM and ECM reach the decoder
        // four dots into the store. Keep the other D011 bits on time.
        beforeAccess(elapsed);
        auto old=memory[address];
        memory[address]=(value&~0x60)|(old&0x60);
        beforeAccess(elapsed,4);
        memory[address]=old;
    } else if (address==0xd011 && !mos8565 && (memory[address]&~value&0x60)) {
        // On PAL 6569, BMM and ECM rising edges reach the pixel
        // decoder two dots before falling edges. Switching between
        // them briefly selects the invalid combined mode.
        beforeAccess(elapsed);
        auto old=memory[address];
        memory[address]=value|(old&0x60);
        beforeAccess(elapsed,2);
        memory[address]=old;
    } else if (address==0xd016) {
        // Preserve the existing CSEL and mode comparisons. XSCROLL
        // reaches the graphics sequencer four dots into the store.
        auto old=memory[address];
        if (elapsed && ((old^value)&7)) {
            finishLines(elapsed-1);
            unsigned row=line(elapsed-1);
            unsigned beam=((phase+elapsed-1)%lineCycles)*8;
            if ((old^value)&0xf8) {
                paint(row,beam);
                memory[address]=(value&0xf8)|(old&7);
            }
            paint(row,beam+4);
            memory[address]=old;
        } else beforeAccess(elapsed);
    } else if (address==0xd01c) {
        beforeAccess(elapsed,mos8565 ? 2 : 3);
        for (int i=0;i<8;++i) {
            auto& sh=pipe.shift[i];
            if ((value^memory[address])&(1<<i)) {
                if (!mos8565) sh.second=true;
                else if (sh.held) sh.second=!sh.second;
            }
        }
    } else if (address==0xd01b || address==0xd01d) beforeAccess(elapsed,2);
    else beforeAccess(elapsed,address<=0xd010 || address==0xd015 || address==0xd017 ? 4 : 0);
}

// Sample once per emulated frame just below the text area, independently
// of host rendering. Both VIC collision registers latch until read.
inline void advance(unsigned cycles) {
    for (auto& ready:collisionReady) ready=ready>cycles ? ready-cycles : 0;
    rasterReady=rasterReady>cycles ? rasterReady-cycles : 0;
    bool crossed=cycles>=untilSample();
    phase=(phase+cycles)%frameCycles;
    if (capture || rasterEnabled() || !crossed || !memory[0xd015]) return;
    std::array<uint8_t,320*200> occupied{};
    sprites([&](int x,int y,int i,bool fg,int){
        auto& other=occupied[y*320+x];
        if (other) collision(0xd01e,other|(1<<i));
        other|=1<<i;
        if (fg) collision(0xd01f,1<<i);
    });
}
}
