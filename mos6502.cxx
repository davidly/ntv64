// 6502 emulator.
// Written by David Lee
// Useful:   https://pastraiser.com/cpu/6502/6502_opcodes.html
//           http://www.righto.com/2012/12/the-6502-overflow-flag-explained.html
//           https://www.masswerk.at/6502/6502_instruction_set.html
//           https://www.masswerk.at/6502/
//           https://en.wikibooks.org/wiki/6502_Assembly#Absolute_Indexed_with_Y:_a.2Cy
//           http://www.righto.com/2012/12/the-6502-overflow-flag-explained.html
//           https://onlinedisassembler.com/odaweb/
// Tested with a handful of small apps and apps compiled with the BA BASIC compiler in my TTT repo.
// 100% success with 6502_functional_test.a65 from https://github.com/Klaus2m5/6502_65C02_functional_tests
// Success with that test means an infinite loop at address 0x347d (if you don't modify the sources).
// Tested with the Wozniak Apple 1 Monitor and BASIC interpreter.
// Tested with C apps compiled with Aztec and CC65 compilers.

#include <assert.h>
#include <djltrace.hxx>
#include "banking.hxx"
#include "drive.hxx"

static uint8_t g_State = 0;

#define stateTraceInstructions 1
#define stateEndEmulation 2

void MOS_6502::trace_instructions( bool t ) { if ( t ) g_State |= stateTraceInstructions; else g_State &= ~stateTraceInstructions; }
void MOS_6502::end_emulation() { g_State |= stateEndEmulation; }

uint8_t memory[ 65536 ];
MOS_6502 cpu;

struct Instruction
{
    uint8_t length;            // # of bytes used by the instruction
    uint8_t cycles;            // base # of cpu cycles. conditional branches and page-crossing addressing use more
    const char assembly[ 14 ]; // 14 so indexing the array is a power of 2 since this struct is 16 bytes.
};

static constexpr Instruction ins_6502[256] = {
    /*00*/ {2,7,"brk"},       {2,6,"ora (a8,x)"}, {1,2,"jam"},       {2,8,"slo (a8,x)"},
    /*04*/ {2,3,"nop a8"},    {2,3,"ora a8"},    {2,5,"asl a8"},    {2,5,"slo a8"},
    /*08*/ {1,3,"php"},       {2,2,"ora #d8"},   {1,2,"asl a"},     {2,2,"anc #d8"},
    /*0c*/ {3,4,"nop a16"},   {3,4,"ora a16"},   {3,6,"asl a16"},   {3,6,"slo a16"},
    /*10*/ {2,2,"bpl r8"},    {2,5,"ora (a8),y"}, {1,2,"jam"},       {2,8,"slo (a8),y"},
    /*14*/ {2,4,"nop a8,x"},  {2,4,"ora a8,x"},  {2,6,"asl a8,x"},  {2,6,"slo a8,x"},
    /*18*/ {1,2,"clc"},       {3,4,"ora a16,y"}, {1,2,"nop"},       {3,7,"slo a16,y"},
    /*1c*/ {3,4,"nop a16,x"}, {3,4,"ora a16,x"}, {3,7,"asl a16,x"}, {3,7,"slo a16,x"},
    /*20*/ {3,6,"jsr a16"},   {2,6,"and (a8,x)"}, {1,2,"jam"},       {2,8,"rla (a8,x)"},
    /*24*/ {2,3,"bit a8"},    {2,3,"and a8"},    {2,5,"rol a8"},    {2,5,"rla a8"},
    /*28*/ {1,4,"plp"},       {2,2,"and #d8"},   {1,2,"rol a"},     {2,2,"anc #d8"},
    /*2c*/ {3,4,"bit a16"},   {3,4,"and a16"},   {3,6,"rol a16"},   {3,6,"rla a16"},
    /*30*/ {2,2,"bmi r8"},    {2,5,"and (a8),y"}, {1,2,"jam"},       {2,8,"rla (a8),y"},
    /*34*/ {2,4,"nop a8,x"},  {2,4,"and a8,x"},  {2,6,"rol a8,x"},  {2,6,"rla a8,x"},
    /*38*/ {1,2,"sec"},       {3,4,"and a16,y"}, {1,2,"nop"},       {3,7,"rla a16,y"},
    /*3c*/ {3,4,"nop a16,x"}, {3,4,"and a16,x"}, {3,7,"rol a16,x"}, {3,7,"rla a16,x"},
    /*40*/ {1,6,"rti"},       {2,6,"eor (a8,x)"}, {1,2,"jam"},       {2,8,"sre (a8,x)"},
    /*44*/ {2,3,"nop a8"},    {2,3,"eor a8"},    {2,5,"lsr a8"},    {2,5,"sre a8"},
    /*48*/ {1,3,"pha"},       {2,2,"eor #d8"},   {1,2,"lsr a"},     {2,2,"alr #d8"},
    /*4c*/ {3,3,"jmp a16"},   {3,4,"eor a16"},   {3,6,"lsr a16"},   {3,6,"sre a16"},
    /*50*/ {2,2,"bvc r8"},    {2,5,"eor (a8),y"}, {1,2,"jam"},       {2,8,"sre (a8),y"},
    /*54*/ {2,4,"nop a8,x"},  {2,4,"eor a8,x"},  {2,6,"lsr a8,x"},  {2,6,"sre a8,x"},
    /*58*/ {1,2,"cli"},       {3,4,"eor a16,y"}, {1,2,"nop"},       {3,7,"sre a16,y"},
    /*5c*/ {3,4,"nop a16,x"}, {3,4,"eor a16,x"}, {3,7,"lsr a16,x"}, {3,7,"sre a16,x"},
    /*60*/ {1,6,"rts"},       {2,6,"adc (a8,x)"}, {1,2,"jam"},       {2,8,"rra (a8,x)"},
    /*64*/ {2,3,"nop a8"},    {2,3,"adc a8"},    {2,5,"ror a8"},    {2,5,"rra a8"},
    /*68*/ {1,4,"pla"},       {2,2,"adc #d8"},   {1,2,"ror a"},     {2,2,"arr #d8"},
    /*6c*/ {3,5,"jmp (a16)"}, {3,4,"adc a16"},   {3,6,"ror a16"},   {3,6,"rra a16"},
    /*70*/ {2,2,"bvs r8"},    {2,5,"adc (a8),y"}, {1,2,"jam"},       {2,8,"rra (a8),y"},
    /*74*/ {2,4,"nop a8,x"},  {2,4,"adc a8,x"},  {2,6,"ror a8,x"},  {2,6,"rra a8,x"},
    /*78*/ {1,2,"sei"},       {3,4,"adc a16,y"}, {1,2,"nop"},       {3,7,"rra a16,y"},
    /*7c*/ {3,4,"nop a16,x"}, {3,4,"adc a16,x"}, {3,7,"ror a16,x"}, {3,7,"rra a16,x"},
    /*80*/ {2,2,"nop #d8"},   {2,6,"sta (a8,x)"}, {2,2,"nop #d8"},   {2,6,"sax (a8,x)"},
    /*84*/ {2,3,"sty a8"},    {2,3,"sta a8"},    {2,3,"stx a8"},    {2,3,"sax a8"},
    /*88*/ {1,2,"dey"},       {2,2,"nop #d8"},   {1,2,"txa"},       {2,2,"xaa #d8"},
    /*8c*/ {3,4,"sty a16"},   {3,4,"sta a16"},   {3,4,"stx a16"},   {3,4,"sax a16"},
    /*90*/ {2,2,"bcc r8"},    {2,6,"sta (a8),y"}, {1,2,"jam"},       {2,6,"ahx (a8),y"},
    /*94*/ {2,4,"sty a8,x"},  {2,4,"sta a8,x"},  {2,4,"stx a8,y"},  {2,4,"sax a8,y"},
    /*98*/ {1,2,"tya"},       {3,5,"sta a16,y"}, {1,2,"txs"},       {3,5,"tas a16,y"},
    /*9c*/ {3,5,"shy a16,x"}, {3,5,"sta a16,x"}, {3,5,"shx a16,y"}, {3,5,"ahx a16,y"},
    /*a0*/ {2,2,"ldy #d8"},   {2,6,"lda (a8,x)"}, {2,2,"ldx #d8"},   {2,6,"lax (a8,x)"},
    /*a4*/ {2,3,"ldy a8"},    {2,3,"lda a8"},    {2,3,"ldx a8"},    {2,3,"lax a8"},
    /*a8*/ {1,2,"tay"},       {2,2,"lda #d8"},   {1,2,"tax"},       {2,2,"lxa #d8"},
    /*ac*/ {3,4,"ldy a16"},   {3,4,"lda a16"},   {3,4,"ldx a16"},   {3,4,"lax a16"},
    /*b0*/ {2,2,"bcs r8"},    {2,5,"lda (a8),y"}, {1,2,"jam"},       {2,5,"lax (a8),y"},
    /*b4*/ {2,4,"ldy a8,x"},  {2,4,"lda a8,x"},  {2,4,"ldx a8,y"},  {2,4,"lax a8,y"},
    /*b8*/ {1,2,"clv"},       {3,4,"lda a16,y"}, {1,2,"tsx"},       {3,4,"las a16,y"},
    /*bc*/ {3,4,"ldy a16,x"}, {3,4,"lda a16,x"}, {3,4,"ldx a16,y"}, {3,4,"lax a16,y"},
    /*c0*/ {2,2,"cpy #d8"},   {2,6,"cmp (a8,x)"}, {2,2,"nop #d8"},   {2,8,"dcp (a8,x)"},
    /*c4*/ {2,3,"cpy a8"},    {2,3,"cmp a8"},    {2,5,"dec a8"},    {2,5,"dcp a8"},
    /*c8*/ {1,2,"iny"},       {2,2,"cmp #d8"},   {1,2,"dex"},       {2,2,"axs #d8"},
    /*cc*/ {3,4,"cpy a16"},   {3,4,"cmp a16"},   {3,6,"dec a16"},   {3,6,"dcp a16"},
    /*d0*/ {2,2,"bne r8"},    {2,5,"cmp (a8),y"}, {1,2,"jam"},       {2,8,"dcp (a8),y"},
    /*d4*/ {2,4,"nop a8,x"},  {2,4,"cmp a8,x"},  {2,6,"dec a8,x"},  {2,6,"dcp a8,x"},
    /*d8*/ {1,2,"cld"},       {3,4,"cmp a16,y"}, {1,2,"nop"},       {3,7,"dcp a16,y"},
    /*dc*/ {3,4,"nop a16,x"}, {3,4,"cmp a16,x"}, {3,7,"dec a16,x"}, {3,7,"dcp a16,x"},
    /*e0*/ {2,2,"cpx #d8"},   {2,6,"sbc (a8,x)"}, {2,2,"nop #d8"},   {2,8,"isc (a8,x)"},
    /*e4*/ {2,3,"cpx a8"},    {2,3,"sbc a8"},    {2,5,"inc a8"},    {2,5,"isc a8"},
    /*e8*/ {1,2,"inx"},       {2,2,"sbc #d8"},   {1,2,"nop"},       {2,2,"sbc #d8"},
    /*ec*/ {3,4,"cpx a16"},   {3,4,"sbc a16"},   {3,6,"inc a16"},   {3,6,"isc a16"},
    /*f0*/ {2,2,"beq r8"},    {2,5,"sbc (a8),y"}, {1,2,"jam"},       {2,8,"isc (a8),y"},
    /*f4*/ {2,4,"nop a8,x"},  {2,4,"sbc a8,x"},  {2,6,"inc a8,x"},  {2,6,"isc a8,x"},
    /*f8*/ {1,2,"sed"},       {3,4,"sbc a16,y"}, {1,2,"nop"},       {3,7,"isc a16,y"},
    /*fc*/ {3,4,"nop a16,x"}, {3,4,"sbc a16,x"}, {3,7,"inc a16,x"}, {3,7,"isc a16,x"},
};

static uint8_t readByte(uint16_t a,unsigned cycles,unsigned remaining=0);
static uint16_t get_word(uint16_t a,unsigned cycles=0) {
    uint8_t lo=readByte(a,cycles);
    return lo | (readByte(uint16_t(a+1),cycles) << 8);
}


// Real 6502 hardware fetches a pointer's low byte from "offset" and its high byte from
// (offset with only the low 8 bits incremented, no carry into the high byte) -- it never
// crosses a page boundary. This is required for zero-page indirect modes ((a8,x) and
// (a8),y wrap within page 0 when the pointer address is $xxFF) and is also the source of
// the famous JMP ($xxFF) indirect bug. get_word() must not be used for these pointer
// fetches; this replicates the hardware quirk instead.
static uint16_t get_word_pagewrap( uint16_t offset,unsigned cycles )
{
    uint16_t hi_addr = ( offset & 0xff00 ) | ( ( offset + 1 ) & 0xff );
    uint8_t lo=readByte(offset,cycles);
    return lo | (readByte(hi_addr,cycles)<<8);
} //get_word_pagewrap

#include "keyboard.hxx"
#include "timers.hxx"
extern bool diskChannel(uint16_t pc);
extern void diskTransfer(bool save);
extern int prepareDiskLoad();
extern uint8_t sid_read(unsigned reg,unsigned cycles);
static uint8_t readByte(uint16_t a,unsigned cycles,unsigned remaining) {
    if (drive::running) return drive::read(a);
#ifdef TEST_6502
    return memory[a]; // Flat 64K address space for standalone CPU vectors.
#endif
    // Most accesses are to RAM below BASIC without a cartridge.
    if (a<0xa000 && a>=2 && cart::mode==cart::Off) return memory[a];
    if (cart::mode==cart::Ultimax && a>=0x1000 && (a<0x8000 || (a>=0xa000 && a<0xd000)))
        return vic::floatingBus(cycles);
    if (a>=0xde00 && a<0xe000 && banking::io() &&
        (a<0xdf00 || !reu::enabled) && !cart::drivesIO(a)) {
        auto bus=vic::floatingBus(cycles);
        // Action Replay also clocks the undriven IO1 bus on reads.
        if (a<0xdf00 && cart::hardware==cart::ActionReplay) cart::write(a,bus);
        return bus;
    }
    if (a>=0xdf00 && a<=0xdfff && reu::enabled && banking::io())
        return reu::read(a&31);
    if (a<0xd000 || a>=0xde00 || !banking::io()) return banking::peek(a);
    if (a<0xd400) {
        // The VIC decodes only A0..A5. Unconnected bits read high.
        a&=0xd03f;
        if (a>=0xd02f) return 0xff;
        if (a>=0xd020) return memory[a]|0xf0;
        if (a==0xd016) return memory[a]|0xc0;
        if (a==0xd018) return memory[a]|1;
    }
    if (a>=0xd800 && a<0xdc00)
        return (memory[a]&15) | (vic::floatingBus(cycles)&0xf0);
    if (a>=0xd400 && a<0xd800) {
        unsigned reg=a&31;
        if (reg==27 || reg==28) banking::sidBus=sid_read(reg,cycles);
        else if (reg==25 || reg==26) banking::sidBus=memory[0xd400+reg];
        return banking::sidBus;
    }
    if (a==0xd019 && cycles) {
        if (memory[0xd015] && cycles>1) vic::beforeAccess(cycles-1,4);
        vic::finishLines(cycles-1);
    }
    if (a==0xd01a) return memory[a]|0xf0;
    if (a==0xd019) return memory[a]|0x70|(vic::irqPending() ? 128 : 0);
    // Sample the final bus cycle of the read, before the next instruction.
    if (a==0xd012) return uint8_t(vic::rasterCounter(cycles ? cycles-1 : 0));
    if (a==0xd011) return (memory[a]&127)|((vic::rasterCounter(cycles ? cycles-1 : 0)>>1)&128);
    if (a==0xd01e || a==0xd01f) {
        // The collision latch trails the sprite shifter by one clock.
        if (cycles>1) vic::beforeAccess(cycles-1,4);
        uint8_t latch=memory[a];
        // The latch is cleared at the end of the read, after sampling.
        if (cycles) vic::beforeAccess(cycles,8);
        memory[a]=0;
        return latch;
    }
    if ((a&0xfe00)==0xdc00) {
        a&=0xff0f;
        auto& chip=cia::chips[(a>>8)&1];
        // An ICR read clears the pin, but cannot undo a request
        // sampled on the penultimate clock of the instruction.
        if (a==0xdc0d && remaining<=1 && chip.asserted && chip.delay<=remaining) cpu.polledIRQ=true;
        if (cia::timerRegister(a&15)) return chip.read(a&15);
        if (a==0xdc00) return readPort(0);
        if (a==0xdc01) return chip.portB(readPort(1));
        if (a==0xdd00) {
            // CIA2 PA6/7 sample the IEC clock/data lines. Released lines
            // float high. PA4/5 drive them low through inverting buffers.
            uint8_t outputs=memory[a]&memory[0xdd02];
            uint8_t inputs=~memory[0xdd02];
            if (drive::enabled()) {
                // Approximate the input sampling point 0.1 clock into
                // the CIA read cycle. Calibrated with the IEC edge test.
                drive::catchUp(900000);
                auto lines=drive::lines();
                return outputs | (inputs & ~(lines&1 ? 128:0) & ~(lines&4 ? 64:0));
            }
            return outputs | (inputs & ~(outputs<<2 & 0xc0));
        }
        if (a==0xdd01) return chip.portB(memory[a]|~memory[0xdd03]);
    }
    return memory[a];
}
#define get_byte(addr) readByte((addr),cycles)
extern void sid_write(unsigned reg,uint8_t value,unsigned cycles);
static void set_byte(uint16_t a,uint8_t v,unsigned cycles) {
    if (drive::running) return drive::write(a,v);
#ifdef TEST_6502
    memory[a]=v;
    return;
#endif
    if (a<2 && !reu::active) {
        // The 6510 drives its internal port but leaves the external
        // data bus undriven. RAM captures the preceding VIC fetch.
        if (a) banking::latch=v;
        else {
            banking::floating=banking::port()&0xc8;
            banking::direction=v;
        }
        memory[a]=vic::floatingBus(cycles);
        return;
    }
    if (a==0xff00 && reu::armed) reu::start();
    if (cart::ramLow && (a&0xe000)==0x8000 && (cart::mode==cart::Ultimax ||
        (cart::mode!=cart::Off && (banking::port()&3)==3))) {
        cart::ram[a&8191]=v;
        return;
    }
    if (cart::mode==cart::Ultimax && a>=0x1000 && (a&0xf000)!=0xd000) return;
    if ((a&0xf000)!=0xd000 || !banking::io()) {
        // Draw up to the beam only if this store can change the picture.
        auto& cell=banking::ram(a);
        if (cell!=v && (a&0xc000)==vic::bank() && vic::displayed(a&0x3fff))
            vic::beforeAccess(cycles);
        cell=v;
        return;
    }
    if (a>=0xdf00 && reu::enabled) return reu::write(a&31,v);
    if (a>=0xde00) return cart::write(a,v);
    if (a<0xd400) {
        a&=0xd03f;
        if (a>=0xd02f || a==0xd013 || a==0xd014 || a==0xd01e || a==0xd01f) return;
        if (a>=0xd020) v&=15;
    }
    if (a>=0xd800 && a<0xdc00) v&=15;
    if ((a&0xfe00)==0xdc00) {
        a&=0xff0f;
        if (cia::timerRegister(a&15)) {
            cia::chips[(a>>8)&1].write(a&15,v);
            return;
        }
    }
#ifdef TEST_VICE
    if (a==0xd7ff) {
        extern int testResult;
        if (testResult<0) testResult=v;
        return;
    }
#endif
    if (a>=0xd400 && a<0xd800) {
        a=0xd400+(a&31);
        banking::sidBus=v;
        if ((a&31)>=25) return;
        sid_write(a&31,v,cycles);
    }
    if (a==0xd019 || a==0xd01a) {
        // Poll with the old mask before the final write. The collision latch can still
        // change between the poll and the write to D019.
        if (cycles>2) vic::beforeAccess(cycles-2,4);
        vic::finishLines(cycles-1);
        if (vic::irqSampled(cycles)) cpu.polledIRQ=true;
        if (a==0xd01a) {
            // D01A changes the visible IRQ line immediately. The next
            // CPU boundary uses only the sample saved above.
            cpu.deferVicIRQ=true;
            memory[a]=v;
            return;
        }
        if (memory[0xd015] && cycles>1) vic::beforeAccess(cycles-1,4);
        memory[a]&=~(v&15);
        return;
    }
    if (a==0xd012 && memory[a]!=v)
        vic::writeTarget(cycles,v+2*(memory[0xd011]&128));
    if (a==0xd011 && ((memory[a]^v)&128))
        vic::writeTarget(cycles,memory[0xd012]+2*(v&128));
    if ((memory[a]!=v || (vic::mos8565 && a>=0xd020 && a<=0xd02e)) &&
        (a<=0xd02e || (a>=0xd800 && a<0xdc00) || a==0xdd00 || a==0xdd02))
        vic::beforeWrite(cycles,a,v);
    if (a==0xd017) vic::dma.expansionWrite(v,cycles);
    if (a==0xd011) {
        if ((v&16) && vic::line(cycles-1)==48) vic::displayLatched=true;
        if ((memory[a]^v)&7) {
            auto next=uint16_t(cpu.pc+ins_6502[banking::peek(cpu.pc)].length);
            vic::pipe.scrollWrite(cycles,v,banking::peek(next));
        }
    }

    memory[a]=v;
    if (drive::enabled() && (a==0xdd00 || a==0xdd02)) {
        drive::catchUp();
        drive::setHost(memory[0xdd00]|~memory[0xdd02]);
    }
    if (a>=0xdc00 && a<=0xdc03) vic::pen.pin(!(readPort(1)&16));
}
static void push(uint8_t x) {
    if (drive::running) drive::ram[256+drive::processor.sp--]=x;
    else memory[256+cpu.sp--]=x;
}
static uint8_t pop() {
    return drive::running ? drive::ram[256+(++drive::processor.sp)] : memory[256+(++cpu.sp)];
}

const char * MOS_6502::render_operation( uint16_t address )
{
    static char ac[ 60 ] = {0};
    char actemp[ 60 ];
    strcpy( ac, ins_6502[ banking::peek(address) ].assembly );
    char * pnum = 0;
    if ( ( pnum = strstr( ac, "8" ) ) )
    {
        uint8_t num = banking::peek(address+1);
        strcpy( actemp, ac );
        size_t offset = ( pnum - ac - 1 );
        snprintf( actemp + offset, _countof( actemp ) - offset, "$%02x", (uint32_t) num );
        strcat( actemp, pnum + 1 );
        strcpy( ac, actemp );
    }
    else if ( ( pnum = strstr( ac, "16" ) ) )
    {
        uint16_t num = banking::peek(address+1) | (banking::peek(address+2)<<8);
        strcpy( actemp, ac );
        size_t offset = ( pnum - ac - 1 );
        snprintf( actemp + offset, _countof( actemp ) - offset, "$%04x", (uint32_t) num );
        strcat( actemp, pnum + 2 );
        strcpy( ac, actemp );
    }

    return ac;
} //render_operation

void MOS_6502::trace_state()
{
    //tracer.TraceBinaryData( & memory[ 0x3f ], 16, 2 );
    tracer.Trace( "pc %04x, op %02x, op2 %02x, op3 %02x, a %02x, x %02x, y %02x, sp %02x, %s, %s\n",
                  pc, banking::peek(pc), banking::peek(pc+1), banking::peek(pc+2),
                  a, x, y, sp, render_flags(), render_operation( pc ) );
} //trace_state

uint8_t MOS_6502::op_rotate( uint8_t op, uint8_t val )
{
    uint8_t rotate = op >> 5;
    assert( rotate < 4 );
    if ( 0 == rotate )         // asl
    {
        fCarry = ( 0 != ( 0x80 & val ) );
        val <<= 1;
    }
    else if ( 1 == rotate )    // rol
    {
        bool oldCarry = fCarry;
        fCarry = ( 0 != ( 0x80 & val ) );
        val <<= 1;
        if ( oldCarry )
            val |= 1;
    }
    else if ( 2 == rotate )    // lsr
    {
        fCarry = ( 0 != ( 1 & val ) );
        val >>= 1;
    }
    else                       // ror
    {
        bool oldCarry = fCarry;
        fCarry = ( 0 != ( 1 & val ) );
        val >>= 1;
        if ( oldCarry )
            val |= 0x80;
    }

    set_nz( val );
    return val;
} //op_rotate

void MOS_6502::op_cmp( uint8_t lhs, uint8_t rhs )
{
    set_nz( (uint8_t) ( (uint16_t) lhs - (uint16_t) rhs ) );
    fCarry = ( lhs >= rhs );
} //op_cmp

void MOS_6502::op_bit( uint8_t val )
{
    uint8_t result = a & val;
    fNegative = ( 0 != ( val & 0x80 ) ); // val, not result
    fOverflow = ( 0 != ( val & 0x40 ) ); // val, not result
    fZero = ( 0 == result );             // result, not val
} //op_bit

// NMOS decimal correction operates on nibbles even for non-BCD operands.
// SBC takes flags from the binary subtraction. ADC samples N and V after
// the low nibble correction and before correcting the high nibble.
void MOS_6502::op_bcd_math(uint8_t math,uint8_t rhs) {
    if (math==7) {
        int diff=a-rhs-!fCarry;
        int lo=(a&15)-(rhs&15)-!fCarry;
        if (lo<0) lo=((lo-6)&15)-16;
        int result=(a&240)-(rhs&240)+lo;
        fCarry=diff>=0;
        fOverflow=(a^rhs)&(a^diff)&128;
        set_nz(uint8_t(diff));
        a=result-(result<0 ? 0x60 : 0);
    } else {
        fZero=uint8_t(a+rhs+fCarry)==0;
        int lo=(a&15)+(rhs&15)+fCarry;
        if (lo>9) lo=((lo+6)&15)+16;
        int sum=(a&240)+(rhs&240)+lo;
        fNegative=sum&128;
        fOverflow=~(a^rhs)&(a^sum)&128;
        if (sum>=0xa0) sum+=0x60;
        fCarry=sum>255;
        a=sum;
    }
}

void MOS_6502::op_math( uint8_t op, uint8_t rhs )
{
    uint8_t math = op >> 5;
    if ( 6 == math ) // cmp
    {
        op_cmp( a, rhs );
        return;  // no need to fall through to set_nz below since it's already done
    }

    if ( fDecimal && ( 7 == math || 3 == math ) )
    {
        op_bcd_math( math, rhs );
        return;
    }

    if ( 7 == math ) // sbc -- invert and use adc
    {
        rhs = 255 - rhs;
        math = 3; // adc
    }

    if ( 3 == math ) // adc
    {
        uint16_t result16 = (uint16_t) a + (uint16_t) rhs + (uint16_t) ( fCarry ? 1 : 0 );
        uint8_t result = result16 & 0xff;
        fCarry = ( 0 != ( result16 & 0xff00 ) );
        fOverflow = ( ! ( ( a ^ rhs ) & 0x80 ) ) && ( ( a ^ result ) & 0x80 );
        a = result;
    }
    else if ( 0 == math ) // or
        a |= rhs;
    else if ( 1 == math ) // and
        a &= rhs;
    else if ( 2 == math ) // eor
        a ^= rhs;
    else
        assert( !"unexpected math" );

    set_nz( a );
} //op_math

void MOS_6502::op_pop_pf()
{
    pf = pop();
    fNegative = ( 0 != ( pf & 0x80 ) );
    fOverflow = ( 0 != ( pf & 0x40 ) );
    fDecimal = ( 0 != ( pf & 0x08 ) );
    fInterruptDisable = ( 0 != ( pf & 0x04 ) );
    fZero = ( 0 != ( pf & 0x02 ) );
    fCarry = ( 0 != ( pf & 0x01 ) );
} // op_pop_pf

void MOS_6502::op_php(bool software)
{
    pf = 0x20; // unused bit always set
    if ( fNegative ) pf |= 0x80;
    if ( fOverflow ) pf |= 0x40;
    if (software) pf |= 0x10; // Break is always set for software int BRK or PHP to distinguish from a hardware int
    if ( fDecimal ) pf |= 0x08;
    if ( fInterruptDisable ) pf |= 0x04;
    if ( fZero ) pf |= 0x02;
    if ( fCarry ) pf |= 0x01;
    push( pf );
} //op_php

// Write cycles can finish while the VIC is requesting the bus. Include
// both writes of memory RMW opcodes, even where the data path combines them.
static constexpr unsigned writeMask(unsigned op) {
    switch (op) {
    case 0x20: return 0x18; // JSR
    case 0x08: case 0x48: return 4; // PHP, PHA
    case 0x81: case 0x83: case 0x84: case 0x85: case 0x86: case 0x87:
    case 0x8c: case 0x8d: case 0x8e: case 0x8f: case 0x91: case 0x93:
    case 0x94: case 0x95: case 0x96: case 0x97: case 0x99: case 0x9b:
    case 0x9c: case 0x9d: case 0x9e: case 0x9f:
        return 1u<<(ins_6502[op].cycles-1);
    }
    if ((op&0xc0)!=0x80 && ins_6502[op].cycles>=5 &&
        ((op&7)==6 || (op&3)==3))
        return 3u<<(ins_6502[op].cycles-2);
    return 0;
}
static constexpr auto writes=[] {
    std::array<unsigned char,256> table{};
    for (unsigned i=0;i<table.size();++i) table[i]=writeMask(i);
    return table;
}();

static inline void tick(unsigned& elapsed,unsigned count,unsigned mask=0) {
#ifndef TEST_6502
    if (drive::running) {
        drive::advance(count);
        elapsed+=count;
        return;
    }
    count+=vic::busWait(elapsed,count,mask);
    if (drive::enabled()) drive::balance+=1000000LL*count;
#endif
    cia::advance(count);
    elapsed+=count;
}

// NMOS RESET uses the interrupt bus sequence with reads in place
// of the three stack writes. RDY can stretch any of the seven reads.
void MOS_6502::resetEntry(unsigned& cycles) {
    if (resetStep==1) {
        jammed=nmiPending=false;
        polledIRQ=useOldMask=deferTimerIRQ=deferVicIRQ=false;
#ifndef TEST_6502
        if (!drive::running) {
            // The 6510 releases the banking pins before reading the vector.
            banking::direction=0;
            cart::nmiPending=false;
            cia::chips[1].edge=cia::chips[1].deferNmi=false;
            drive::interrupts=0;
        }
#endif
    }
    // A short IEC time slice can end between any two drive reads.
    tick(cycles,1);
    switch (resetStep++) {
        case 1: case 2: readByte(pc,cycles,7); break;
        case 3: case 4: case 5: readByte(0x100|sp--,cycles,7); break;
        case 6: fInterruptDisable=true; resetLow=readByte(0xfffc,cycles,7); break;
        case 7:
            pc=resetLow|(readByte(0xfffd,cycles,7)<<8);
            resetStep=0;
            break;
    }
}

// BRK has already fetched its opcode. IRQ and NMI discard two
// reads at the interrupted PC. Each can acknowledge an I/O register.
void MOS_6502::interruptEntry(unsigned& cycles,bool software,bool nmi) {
    if (!software) {
        tick(cycles,1);
        (void)readByte(pc,cycles,6);
    }
    tick(cycles,1);
    (void)readByte(uint16_t(pc+software),cycles,5);
    uint16_t saved=pc+(software ? 2 : 0);
    tick(cycles,1,1);
    push(saved>>8);
    tick(cycles,1,1);
    push(saved&255);
    tick(cycles,1,1);
    op_php(software);
    fInterruptDisable=true;

    // An NMI can redirect BRK or IRQ up to vector selection without
    // changing the stacked B bit. Later edges wait one instruction.
    if (!drive::running && !nmi && cia::chips[1].nmiReady()) {
        cia::chips[1].edge=false;
        nmi=true;
    }
    uint16_t vector=nmi ? 0xfffa : 0xfffe;
    tick(cycles,1);
    uint8_t low=get_byte(vector);
    tick(cycles,1);
    pc=low|(get_byte(vector+1)<<8);
    if (!drive::running && cia::chips[1].nmiReady()) cia::chips[1].deferNmi=true;
}

// NMOS indexed STA reads the provisional address even without a carry.
// On I/O pages this can acknowledge an interrupt before the final write.
static uint16_t indexed_store(uint16_t base,uint8_t index,unsigned& cycles) {
    uint16_t target=base+index;
    (void)readByte((base&0xff00)|(target&255),cycles,1);
    tick(cycles,1,1);
    return target;
}

// On a page crossing the CPU reads once before correcting the high byte.
static uint16_t indexed_read(uint16_t base, uint8_t index, unsigned &cycles)
{
    uint16_t target = base + index;
    if ((base ^ target) & 0xff00)
    {
        // A provisional ICR read can clear IRQ. If DMA stretches the
        // final read, the CPU polls after the request has gone away.
        bool prior=cpu.polledIRQ;
        (void)readByte((base&0xff00)|(target&255),cycles,1);
        unsigned before=cycles;
        tick(cycles,1);
        if (cycles-before>1) cpu.polledIRQ=prior;
    }
    return target;
}

// NMOS instructions which share decode lines with more than one operation.
// Read-modify-write forms put both the old and new data on the bus.
#ifdef TEST_SCROLL
unsigned sortLoads=0,sortSubtracts=0;
#endif
void MOS_6502::undocumented(uint8_t op,unsigned& cycles) {
#ifdef TEST_SCROLL
    if (pc==0x0fbc && op==0xaf) ++sortLoads;
    if (pc==0x0fc1 && op==0xcb) ++sortSubtracts;
#endif
    uint8_t operand=readByte(pc+1,cycles,ins_6502[op].cycles-2);
    uint16_t addr=operand;
    if (ins_6502[op].length==3) addr|=get_byte(pc+2)<<8;
    switch (op) {
    case 0x02: case 0x12: case 0x22: case 0x32: case 0x42: case 0x52:
    case 0x62: case 0x72: case 0x92: case 0xb2: case 0xd2: case 0xf2:
        jammed=true;
        return;
    case 0x1a: case 0x3a: case 0x5a: case 0x7a: case 0xda: case 0xfa:
    case 0x80: case 0x82: case 0x89: case 0xc2: case 0xe2:
        return;
    case 0x04: case 0x44: case 0x64: case 0x0c:
        (void)get_byte(addr); return;
    case 0x14: case 0x34: case 0x54: case 0x74: case 0xd4: case 0xf4:
        (void)get_byte(uint8_t(addr+x)); return;
    case 0x1c: case 0x3c: case 0x5c: case 0x7c: case 0xdc: case 0xfc:
        addr=indexed_read(addr,x,cycles);
        (void)get_byte(addr); return;
    case 0x0b: case 0x2b: // ANC
        a&=operand; set_nz(a); fCarry=fNegative; return;
    case 0x4b: // ALR
        a=op_rotate(0x4a,a&operand); return;
    case 0x6b: { // ARR: flags are derived before decimal correction
        uint8_t bits=a&operand;
        a=op_rotate(0x6a,bits);
        fOverflow=((a>>6)^(a>>5))&1;
        fCarry=a&64;
        if (fDecimal) {
            if ((bits&15)+(bits&1)>5) a=(a&0xf0)|((a+6)&15);
            fCarry=(bits&0xf0)+(bits&16)>0x50;
            if (fCarry) a+=0x60;
        }
        return;
    }
    // The unstable immediate forms depend on the chip and bus state.
    // Use the common $EE model for deterministic results.
    case 0x8b: a=(a|0xee)&x&operand; set_nz(a); return;
    case 0xab: a=x=(a|0xee)&operand; set_nz(a); return;
    case 0xcb: // AXS
        fCarry=(a&x)>=operand;
        x=(a&x)-operand; set_nz(x); return;
    case 0xeb: op_math(op,operand); return;
    case 0xbb: // LAS
        addr=indexed_read(addr,y,cycles);
        a=x=sp=sp&get_byte(addr); set_nz(a); return;
    case 0x93: case 0x9b: case 0x9c: case 0x9e: case 0x9f: {
        if (op==0x93) addr=get_word_pagewrap(operand,cycles);
        if (op==0x9b) sp=a&x;
        uint8_t data=op==0x9c ? y : op==0x9e ? x : a&x;
        uint8_t masked=data&((addr>>8)+1);
        uint16_t target=addr+(op==0x9c ? x : y);
        unsigned before=cycles;
        tick(cycles,1);
        bool stalled=cycles-before>1;
        (void)readByte((addr&0xff00)|(target&255),cycles,1);
        // x64sc 3.9: a stalled provisional read drops the high-byte
        // mask on the data bus. Page crossing still uses the masked address.
        if ((target^addr)&0xff00) target=(masked<<8)|(target&255);
        tick(cycles,1,1);
        set_byte(target,stalled ? data : masked,cycles);
        return;
    }
    }

    // Remaining families use the same addressing pattern as the ALU.
    unsigned family=op>>5;
    // Absolute indexed and (zp),Y RMW always read the provisional
    // address, even without a carry. This can clear a CIA interrupt.
    auto rmwAddress=[&](uint16_t base,uint8_t index) {
        uint16_t target=base+index;
        (void)readByte((base&0xff00)|(target&255),cycles,3);
        tick(cycles,1);
        return target;
    };
    switch (op&31) {
    case 3: addr=get_word_pagewrap(uint8_t(operand+x),cycles); break;
    case 7: case 15: break;
    case 19:
        addr=get_word_pagewrap(operand,cycles);
        addr=family==5 ? indexed_read(addr,y,cycles) : rmwAddress(addr,y);
        break;
    case 23: addr=uint8_t(operand+((family==4 || family==5) ? y : x)); break;
    case 27: addr=rmwAddress(addr,y); break;
    case 31: addr=family==5 ? indexed_read(addr,y,cycles) : rmwAddress(addr,x); break;
    default: mos6502_hard_exit("unknown opcode %02x",op); return;
    }
    if (family==4) { set_byte(addr,a&x,cycles); return; } // SAX
    if (family==5) { a=x=get_byte(addr); set_nz(a); return; } // LAX
    uint8_t data=readByte(addr,cycles,2);
    tick(cycles,1,1);
    set_byte(addr,data,cycles);
    tick(cycles,1,1);
    if (family<4) data=op_rotate(op,data); // SLO, RLA, SRE, RRA
    else data+=family==6 ? -1 : 1;         // DCP, ISC
    set_byte(addr,data,cycles);
    op_math(op,data);
}

uint64_t MOS_6502::emulate( uint16_t maxcycles )
{
    uint8_t val;
    uint16_t address;
    unsigned cycles = 0;
    auto& cpu=*this; // Instruction operands belong to the active 6502.
#ifndef TEST_6502
    if (!drive::running) {
        // Finish collision sampling before a program polling the bottom border
        // can consume the latches, even when the host skips a video frame.
        if (memory[0xd015] && maxcycles>vic::untilSample()) maxcycles=vic::untilSample();

        vic::pen.pin(!(readPort(1)&16));
        vic::nextLine=vic::lineCycles-vic::phase%vic::lineCycles;
    }
#endif
    while ( cycles < maxcycles )
    {
        if (resetStep && (drive::running || !reu::active)) {
            do { resetEntry(cycles); } while (resetStep && !drive::running);
            continue;
        }
        if (jammed && !resetStep) {
            if (drive::running) break;
            if (drive::enabled()) drive::balance+=1000000LL*(maxcycles-cycles);
            cia::advance(maxcycles-cycles);
            cycles=maxcycles;
            break;
        }
#ifndef TEST_6502
        if (drive::running) {
            if (!fInterruptDisable && (drive::serial.irq() || drive::mechanism.irq())) {
                interruptEntry(cycles,false,false);
                continue;
            }
        } else {
            vic::finishLines(cycles);
            if (reu::active) {
                // DMA owns the CPU bus, but VIC fetches, CIA timers and the
                // drive keep running. Respect the current ROM/I/O mapping.
                unsigned op=reu::reg[1]&3;
                uint16_t addr=reu::host;
                auto& external=reu::ram[reu::address];
                uint8_t value=0;
                if (op!=1) value=addr<2 ? memory[addr] : readByte(addr,cycles);
                tick(cycles,1);
                if (op==2) tick(cycles,1);
                if (op==1 || op==2) {
                    set_byte(addr,external,cycles);
                }
                if (op==0 || op==2) std::swap(value,external);
                reu::advance(op==3 && value!=external);
                continue;
            }
            if ((memory[0xd01a]&6) && memory[0xd015] && cycles>1)
                vic::beforeAccess(cycles-1,4);
            bool nmi=nmiPending || cart::nmiPending || (cia::chips[1].nmiReady() && !cia::chips[1].deferNmi);
            nmiPending=cart::nmiPending=false;
            cia::chips[1].deferNmi=false;
            bool masked=useOldMask ? oldMask : fInterruptDisable;
            useOldMask=false;
            bool request=polledIRQ || (reu::enabled && (reu::reg[0]&128)) || (!deferTimerIRQ && cia::chips[0].irqSampled()) || (!deferVicIRQ && vic::irqSampled(cycles));
            // PB4 can change the opcode fetched from VIC I/O after the IRQ poll.
            if (vic::pen.pulse) vic::pen.clock(vic::line(cycles),(vic::phase+cycles)%vic::lineCycles);
            polledIRQ=deferVicIRQ=deferTimerIRQ=false;
            if (nmi || (request && !masked)) {
                if (nmi) cia::chips[1].edge=false;
                if (drive::enabled()) {
                    drive::catchUp();
                    ++drive::interrupts;
                }
                interruptEntry(cycles,false,nmi);
                continue;
            }
            if ( 0 != g_State )   // grouped into one check rather than 3 every loop
            {
                if ( g_State & stateEndEmulation )
                {
                    g_State &= ~stateEndEmulation;
                    break;
                }
                else if ( g_State & stateTraceInstructions )
                    trace_state();
            }

            bool channel=!drive::enabled() && (pc==0xf34a || pc==0xf291 || pc==0xf20e || pc==0xf250 ||
                          pc==0xf1ca || pc==0xf333 || pc==0xf32f || pc==0xf157 || pc==0xf13e) &&
                         banking::kernal() && diskChannel(pc);
            if (!channel && (pc==0xe12a || pc==0xe5cd || pc==0xf1ca || pc==0xf13e || pc==0xf6ef ||
                 (pc==0xa871 && cart::mode!=cart::Both && (banking::port()&3)==3)) && banking::kernal() && c64_service(pc)) break;
            // Intercept the ROM routines after the indirect LOAD/SAVE vectors
            // so programs can install their own handlers at $0330/$0332.
            // Rev 3 LOAD prints SEARCHING before $F4C4. Skip only the
            // serial negotiation, preserving LOADING/VERIFYING and the
            // screen editor cursor position used by multi-stage loaders.
            bool transfer=!drive::enabled() && (pc==0xf4c4 || pc==0xf4f3 || pc==0xf5ed) &&
                        banking::kernal() && memory[0xba]>=8;
            if (channel || transfer) {
                if (pc==0xf4c4) {
                    int error=prepareDiskLoad();
                    if (!error) { pc=0xf4f0; continue; }
                    a=error;
                    fCarry=true;
                    memory[0x90]=error==5 ? 0x80 : 0;
                } else if (transfer) {
                    if (pc==0xf4f3) {
                        a=memory[0x93]; // LOAD or VERIFY
                        x=memory[0xc3];
                        y=memory[0xc4];
                    }
                    diskTransfer(pc==0xf5ed);
                }
                tick(cycles,6);
                uint16_t lo=pop();
                pc=1+lo+(uint16_t(pop())<<8);
                continue;
            }
        }
#endif
        // A CIA timer can stop on the very clock its control register
        // supplies the opcode. Sample it after clocking that cycle.
        unsigned fetched=((pc&0xfe00)==0xdc00 && !drive::running && banking::io());
        if (fetched) tick(cycles,1);
        uint8_t op = get_byte(pc);
        // Stop before a drive bus access whose last cycle is still
        // in the future. Carry unused clocks to the next IEC boundary.
        if (drive::running && cycles+ins_6502[op].cycles>maxcycles) break;
        if (!drive::running && (op==0x28 || op==0x58 || op==0x78)) {
            oldMask=fInterruptDisable;
            useOldMask=true;
        }
        // When executing loads or ALU reads from CIA registers, fetch
        // each operand on its bus clock. ICR reads have side effects.
        // Split indexed stores and absolute RMW before the data read.
        unsigned mode=op&31;
        bool fetch=fetched &&
                   (op<0x80 || op>=0xa0) && (mode==5 || mode==13 || mode==25 ||
                   (op>=0xa0 && op<0xc0 && (mode==4 || mode==6 || mode==12 || mode==14)));
        uint16_t operand=0;
        if (fetch) {
            tick(cycles,2-fetched);
            operand=readByte(pc+1,cycles,ins_6502[op].cycles-2);
            if (ins_6502[op].length==3) {
                tick(cycles,1);
                bool carry=mode==25 && operand+y>255;
                operand|=readByte(pc+2,cycles,ins_6502[op].cycles-3+carry)<<8;
            }
            tick(cycles,ins_6502[op].cycles-ins_6502[op].length);
        } else if (!op) tick(cycles,1-fetched);
        else if ((op&0x9f)==0x08 || op==0x20 || op==0x40 || op==0x60) {
            // All stack instructions read PC+1 on the second bus clock.
            // JSR keeps the byte. The others discard it, even on I/O.
            tick(cycles,2-fetched);
            operand=readByte(pc+1,cycles,ins_6502[op].cycles-2);
            if (op==0x08 || op==0x48) {
                // PHP samples V before a drive SO edge on the push clock.
                if (op!=0x08 || !drive::running) tick(cycles,1,1);
            }
            else {
                // JSR and pulls read the current stack slot before moving S.
                tick(cycles,1);
                (void)get_byte(0x100|sp);
                if (op!=0x20) tick(cycles,ins_6502[op].cycles-3);
            }
        }
        else if (op==0x58 || op==0x78) {
            // If RDY stretches the final read, CLI can admit a late
            // request. SEI blocks it, but an earlier sample survives.
            tick(cycles,1-fetched);
            unsigned before=cycles;
            bool sampled=false;
            if (op==0x78 && !drive::running && !oldMask) {
                if ((memory[0xd01a]&6) && memory[0xd015]) vic::beforeAccess(before,4);
                vic::finishLines(before);
                const auto& cia1=cia::chips[0];
                sampled=(cia1.asserted && cia1.delay<=1) || vic::irqSampled(before+1);
            }
            tick(cycles,1);
            if (cycles-before>1 && !sampled) useOldMask=false;
        }
        else if ((op&0xcf)==0xce || (op<0x80 && (op&15)==14)) tick(cycles,4-fetched);
        else if ((op&3)==3 && (op&0xc0)!=0x80 && writes[op]) {
            // SLO, RLA, SRE, RRA, DCP and ISC finish their bus cycles
            // in undocumented(), including any indexed dummy read.
            bool indexed=mode==19 || mode==27 || mode==31;
            tick(cycles,ins_6502[op].cycles-2-indexed-fetched);
        }
        else if (op==0x93 || op==0x9b || op==0x9c || op==0x9e || op==0x9f)
            tick(cycles,ins_6502[op].cycles-2-fetched);
        else if (op==0x91 || op==0x99 || op==0x9d) tick(cycles,ins_6502[op].cycles-1-fetched);
        else if (drive::running && (op==0x50 || op==0x70)) tick(cycles,1);
        else tick(cycles,ins_6502[op].cycles-fetched,writes[op]>>fetched);

        switch( op )  // switch on fixed opcodes to use a jump table
        {
            case 0x00: // BRK
                interruptEntry(cycles,true,false);
                continue;
            case 0x01: case 0x21: case 0x41: case 0x61: case 0xc1: case 0xe1: /* ora/and/eor/adc/cmp/sbc (a8, x) */
            {
                val = get_byte( cpu.pc + 1 ) + cpu.x; /* reduce expression complexity for hisoft C */
                op_math( op, get_byte( get_word_pagewrap(val,cycles) ) );
                break;
            }
            case 0x11: case 0x31: case 0x51: case 0x71: case 0xd1: case 0xf1: /* ora/and/eor/adc/cmp/sbc (a8), y */
            {
                val = get_byte( cpu.pc + 1 ); /* reduce expression complexity for hisoft C */
                address = indexed_read( get_word_pagewrap(val,cycles), cpu.y, cycles );
                op_math( op, get_byte( address ) );
                break;
            }
            case 0x05: case 0x25: case 0x45: case 0x65: case 0xc5: case 0xe5: /* ora/and/eor/adc/cmp/sbc a8 */
            {
                op_math( op, get_byte( (fetch ? operand : get_byte(pc+1)) ) );
                break;
            }
            case 0x15: case 0x35: case 0x55: case 0x75: case 0xd5: case 0xf5: /* ora/and/eor/adc/cmp/sbc a8, x */
            {
                op_math( op, get_byte( (uint8_t) ( cpu.x + get_byte( cpu.pc + 1 ) ) ) );
                break;
            }
            case 0x09: case 0x29: case 0x49: case 0x69: case 0xc9: case 0xe9:  /* ora/and/eor/adc/cmp/sbc #d8 */
            {
                op_math( op, get_byte( cpu.pc + 1 ) );
                break;
            }
            case 0x19: case 0x39: case 0x59: case 0x79: case 0xd9: case 0xf9: /* ora/and/eor/adc/cmp/sbc a16, y */
            {
                address = indexed_read( (fetch ? operand : get_word(pc+1,cycles)), cpu.y, cycles );
                op_math( op, get_byte( address ) );
                break;
            }
            case 0x0d: case 0x2d: case 0x4d: case 0x6d: case 0xcd: case 0xed:  /* ora/and/eor/adc/cmp/sbc a16 */
            {
                op_math( op, get_byte( (fetch ? operand : get_word(pc+1,cycles)) ) );
                break;
            }
            case 0x1d: case 0x3d: case 0x5d: case 0x7d: case 0xdd: case 0xfd: /* ora/and/eor/adc/cmp/sbc a16, x */
            {
                address = indexed_read( get_word(cpu.pc + 1,cycles), cpu.x, cycles );
                op_math( op, get_byte( address ) );
                break;
            }
            case 0x06: case 0x26: case 0x46: case 0x66: { address = get_byte( cpu.pc + 1 ); goto _rot_complete; }             /* asl/rol/lsr/ror a8 */
            case 0x16: case 0x36: case 0x56: case 0x76: { address = (uint8_t) ( cpu.x + get_byte( cpu.pc + 1 ) ); goto _rot_complete; } /* asl/rol/lsr/ror a8, x*/
            case 0x0e: case 0x2e: case 0x4e: case 0x6e: { address = get_word(cpu.pc + 1,cycles); goto _rot_complete; }             /* asl/rol/lsr/ror a16 */
            case 0x1e: case 0x3e: case 0x5e: case 0x7e:                                                                       /* asl/rol/lsr/ror a16, x */
            {
                address=get_word(pc+1,cycles);
                (void)readByte((address&0xff00)|uint8_t(address+x),cycles,3);
                address+=x;
                tick(cycles,1);
_rot_complete:
                // NMOS read-modify-write first writes the old value (IRQ acknowledge).
                val=readByte(address,cycles,2);
                if (op&8) {
                    tick(cycles,1,1);
                    set_byte(address,val,cycles);
                    tick(cycles,1,1);
                }
                set_byte(address,op_rotate(op,val),cycles);
                break;
            }
            case 0x08: { op_php(); if (drive::running) tick(cycles,1,1); break; } // php
            case 0x10: val=!fNegative; goto _branch; // BPL
            case 0x30: val=fNegative;  goto _branch; // BMI
            case 0x50: val=!fOverflow; goto _branch; // BVC
            case 0x70: val=fOverflow;  goto _branch; // BVS
            case 0x90: val=!fCarry;    goto _branch; // BCC
            case 0xb0: val=fCarry;     goto _branch; // BCS
            case 0xd0: val=!fZero;     goto _branch; // BNE
            case 0xf0: val=fZero;                    // BEQ
            {
_branch:
                // A byte-ready edge during the offset fetch affects the
                // next overflow test, after this branch has sampled V.
                if (drive::running && (op==0x50 || op==0x70)) tick(cycles,1);
                // The offset is fetched even when the branch falls through.
                int8_t offset=int8_t(get_byte(pc+1));
                if (!val) break;
                uint16_t next=pc+2;
                pc=next+offset;
                unsigned extra=1+((next^pc)>>8!=0);
                // A taken branch polls before its last clock unless it
                // crosses a page. Preserve a late edge across emulate calls.
                auto& chip=cia::chips[1];
                bool sampled=chip.nmiReady();
                bool timer=cia::chips[0].irqSampled();
                if (!drive::running && extra==1 && (memory[0xd01a]&15)) {
                    // Sample the VIC alongside the CIAs, before DMA can
                    // stretch the final read and expose a later request.
                    if ((memory[0xd01a]&6) && memory[0xd015])
                        vic::beforeAccess(cycles-1,4);
                    vic::finishLines(cycles);
                    deferVicIRQ=!vic::irqSampled(cycles);
                }
                // Both discarded reads use the fall-through page.
                // Only I/O and the drive bus need individual read clocks.
                if (drive::running || (next&0xf000)==0xd000) {
                    tick(cycles,1);
                    if (extra==1) {
                        // The IRQ poll already happened before this read.
                        bool prior=polledIRQ;
                        (void)get_byte(next);
                        if (!drive::running) polledIRQ=prior || timer;
                    } else {
                        (void)readByte(next,cycles,1);
                        tick(cycles,1);
                        (void)get_byte((next&0xff00)|(pc&255));
                    }
                } else tick(cycles,extra);
                if (!drive::running && extra==1 && !timer && cia::chips[0].irqSampled())
                    deferTimerIRQ=true;
                if (!drive::running && extra==1 && !sampled && chip.nmiReady())
                    chip.deferNmi=true;
                continue;
            }
            case 0x18: { fCarry = false; break; } // clc
            case 0x20: // jsr a16
            {
                // JSR fetches the low byte before the stack writes and
                // the high byte afterwards, even if the operands overlap S.
                address=pc+2;
                tick(cycles,1,1);
                push(address>>8);
                tick(cycles,1,1);
                push(address&255);
                tick(cycles,1);
                pc=operand|(get_byte(address)<<8);
                continue;
            }
            case 0x24: { op_bit( get_byte(get_byte(pc+1)) ); break; } // bit a8   NZV
            case 0x28: { op_pop_pf(); break; } // plp NZCIDV
            case 0x2c: { op_bit( get_byte(get_word(pc+1,cycles)) ); break; } // bit a16   NZV
            case 0x38: { fCarry = true; break; } // sec
            case 0x40: // rti
            {
                if (!drive::running && drive::interrupts) {
                    drive::catchUp();
                    --drive::interrupts;
                }
                op_pop_pf();
                pc = pop();
                pc |= ( ( (uint16_t) pop() ) << 8 );
                continue;
            }
            case 0x48: { push( a ); break; } // pha
            case 0x4c: { pc = get_word(pc + 1,cycles); continue; } // jmp a16
            case 0x58: { fInterruptDisable = false; break; } // cli
            case 0x60: // rts
            {
                uint16_t lo = pop();
                address=lo|(uint16_t(pop())<<8);
                (void)get_byte(address); // RTS reads the saved PC before incrementing it
                pc=address+1;
                continue;
            }
            case 0x68: { a = pop(); set_nz( a ); break; } // pla    NZ
            case 0x6a: case 0x4a: case 0x2a: case 0x0a: { a = op_rotate( op, a ); break; } // asl, rol, lsr, ror
            case 0x6c: { pc = get_word_pagewrap(get_word(pc + 1,cycles),cycles); continue; } // jmp (a16)
            case 0x78: { fInterruptDisable = true; break; } // sei
            case 0x81: { address = get_word_pagewrap(uint8_t(get_byte(cpu.pc+1)+cpu.x),cycles); goto _st_complete; } /* sta (a8, x) */
            case 0x84: case 0x85: case 0x86: { address = get_byte( cpu.pc + 1 ); goto _st_complete; }             /* sty/sta/stx a8 */
            case 0x8c: case 0x8d: case 0x8e: { address = get_word(cpu.pc + 1,cycles); goto _st_complete; }             /* sty/sta/stx a16 */
            case 0x91: { address = indexed_store(get_word_pagewrap(get_byte(cpu.pc+1),cycles),cpu.y,cycles); goto _st_complete; }               /* sta (a8), y */
            case 0x94: case 0x95: { address = (uint8_t) ( get_byte( cpu.pc + 1 ) + cpu.x ); goto _st_complete; }  /* sta/sty a8, x */
            case 0x96: { address = (uint8_t) ( get_byte( cpu.pc + 1 ) + cpu.y ); goto _st_complete; }             /* stx a8, y */
            case 0x99: { address = indexed_store(get_word(cpu.pc + 1,cycles),cpu.y,cycles); goto _st_complete; }                           /* sta a16, y */
            case 0x9d:                                                                                            /* sta a16, x */
            {
                address = indexed_store(get_word(cpu.pc + 1,cycles),cpu.x,cycles);
_st_complete:
                set_byte( address, ( op & 1 ) ? cpu.a : ( op & 2 ) ? cpu.x : cpu.y, cycles );
                break;
            }
            case 0x88: { y--; set_nz( y ); break; } // dey
            case 0x8a: { a = x; set_nz( a ); break; } // txa
            case 0x98: { a = y; set_nz( a ); break; } // tya
            case 0x9a: { sp = x; break; } // txs no flags set
            case 0xa0: case 0xa2: case 0xa9: { address = cpu.pc + 1; goto _ld_complete; }                         /* ldy/ldx/lda #d8 */
            case 0xa1: { address = get_word_pagewrap(uint8_t(get_byte(cpu.pc+1)+cpu.x),cycles); goto _ld_complete; } /* lda (a8, x ) */
            case 0xa4 : case 0xa5: case  0xa6: { address = (fetch ? operand : get_byte(pc+1)); goto _ld0_complete; }          /* ldy/lda/ldx a8 */
            case 0xac: case 0xad: case 0xae:{ address = (fetch ? operand : get_word(pc+1,cycles)); goto _ld_complete; }              /* ldy/lda/ldx a16 */
            case 0xb1: { address = indexed_read( get_word_pagewrap(get_byte(cpu.pc+1),cycles), cpu.y, cycles ); goto _ld_complete; }    /* lda (a8), y */
            case 0xb4: case 0xb5: { address = (uint8_t) ( get_byte( cpu.pc + 1 ) + cpu.x ); goto _ld0_complete; } /* ldy/lda a8, x */
            case 0xb6: { address = (uint8_t) ( get_byte( cpu.pc + 1 ) + cpu.y ); goto _ld0_complete; }            /* ldx a8, y */
            case 0xb9 : case 0xbe: { address = indexed_read( (fetch ? operand : get_word(pc+1,cycles)), cpu.y, cycles ); goto _ld_complete; }               /* lda/ldx a16, y */
            case 0xbc: case 0xbd:                                                                                 /* ldy/lda a16, x */
            {
                address = indexed_read( get_word(cpu.pc + 1,cycles), cpu.x, cycles );
_ld_complete:   /* load */
_ld0_complete:  /* load from page 0 */
                val = get_byte( address );
                set_nz( val );

                if ( op & 1 )
                    cpu.a = val;
                else if ( op & 2 )
                    cpu.x = val;
                else
                    cpu.y = val;
                break;
            }
            case 0xa8: { y = a; set_nz( y ); break; } // tay
            case 0xaa: { x = a; set_nz( x ); break; } // tax
            case 0xb8: { fOverflow = false; break; } // clv
            case 0xba: { x = sp; set_nz( x ); break; } // tsx
            case 0xc0: { op_cmp( y, get_byte(pc+1) ); break; } // cpy #d8
            case 0xc4: { op_cmp( y, get_byte(get_byte(pc+1)) ); break; } // cpy a8
            case 0xc6 : case 0xe6: { address = get_byte( cpu.pc + 1 ); goto _crement_complete; }         /* inc/dec a8 */
            case 0xd6 : case 0xf6: { address = uint8_t(cpu.x+get_byte(pc+1)); goto _crement_complete; }
            case 0xce : case 0xee: // INC/DEC absolute
            case 0xde : case 0xfe: // INC/DEC absolute,X
            {
                address=get_word(pc+1,cycles);
                if (op&16) {
                    uint16_t base=address;
                    address+=cpu.x;
                    (void)readByte((base&0xff00)|(address&255),cycles,3);
                    tick(cycles,1);
                }
_crement_complete:
                val=readByte(address,cycles,2);
                if (op&8) {
                    tick(cycles,1,1);
                    set_byte(address,val,cycles);
                    tick(cycles,1,1);
                }
                val=val+(op>=0xe6 ? 1 : -1);
                set_byte(address,val,cycles);
                set_nz(val);
                break;
            }
            case 0xc8: { y++; set_nz( y ); break; } // iny
            case 0xca: { x--; set_nz( x ); break; } // dex
            case 0xcc: { op_cmp( y, get_byte(get_word(pc+1,cycles)) ); break; } // cpy a16
            case 0xd8: { fDecimal = false; break; } // cld
            case 0xe0: { op_cmp( x, get_byte(pc+1) ); break; } // cpx #d8
            case 0xe4: { op_cmp( x, get_byte(get_byte(pc+1)) ); break; } // cpx a8
            case 0xe8: { x++; set_nz( x ); break; } // inx
            case 0xea: { break; } // nop
            case 0xec: { op_cmp( x, get_byte(get_word(pc+1,cycles)) ); break; } // cpx a16
            case 0xf8: { fDecimal = true; break; } // sed
            default: undocumented(op,cycles); break;
        } //switch

        if (!jammed) pc += ins_6502[ op ].length;
    } //while

#ifndef TEST_6502
    if (drive::running) return cycles;
    if (drive::enabled()) drive::catchUp();
    // The next instruction may start in another slice with cycles=0.
    // Render the collision sample now, while its beam position is known.
    if ((memory[0xd01a]&6) && memory[0xd015] && cycles>1)
        vic::beforeAccess(cycles-1,4);
    vic::finishLines(cycles);
    vic::advance(cycles);
#endif
    return cycles;
} //emulate
