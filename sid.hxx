#pragma once
#include "machine.hxx"
#include <algorithm>
#include <cmath>
#include <cstdint>

// Digital SID model. Oscillators and envelopes advance in machine clock cycles.
// The analog filter and chip-to-chip variation remain approximate.
class Mos6581 {
public:
    static inline const unsigned& clockHz=machine::clockHz;
    static constexpr int sampleHz=48000;
private:
    uint8_t reg[25]={};
    // 6581 combined waveforms. Calibrated from OSC3 phase sweeps of
    // standalone reSID (libsidplayfp 2.16.0), pulse held high.
    struct Combined {
        uint8_t level[4][4096]{};
        Combined() {
            // Triangle+saw outputs respond to clusters of high phase bits.
            struct Cluster { unsigned mask, output; };
            static constexpr Cluster ts[]={
                {0x07e,0x03}, {0x0bf,0x01}, {0x0fc,0x07}, {0x13f,0x01},
                {0x1f8,0x0e}, {0x3f0,0x1c}, {0x3fe,0x3f}, {0x5ff,0x1f},
                {0x7e0,0x38}, {0x7fa,0x3f}, {0x7fc,0x7f},
            };
            static constexpr Cluster tsp[]={
                {0x3ff,0x3f}, {0x7ef,0x20}, {0x7f7,0x30}, {0x7fb,0x78},
                {0x7fc,0x78}, {0x7fd,0x7e}, {0x7fe,0x7f},
            };
            // Each output bit has a threshold on the twelve input
            // lines (+1 high, -1 low), eleven adjacent pair products
            // and a bias. Rows go from low to high, triangle+pulse
            // followed by saw+pulse. Precompute once for all voices.
            static constexpr int weights[16][24]={
                {9,11,5,17,5,11,11,9,9,9,11,1,-1,-1,5,5,-1,1,-1,1,1,-1,-1,-71},
                {17,21,21,9,49,9,21,23,23,25,27,-1,5,1,1,13,17,5,7,5,3,-1,1,-167},
                {25,35,47,57,29,95,29,57,61,59,61,5,9,-1,-3,3,33,37,11,11,5,5,-1,-349},
                {31,39,45,53,63,31,103,41,79,75,71,7,-7,7,-3,-9,9,41,47,3,1,5,-3,-367},
                {60,76,90,104,118,130,68,246,82,164,160,8,-6,0,0,0,-6,12,80,94,8,10,-2,-682},
                {76,78,96,104,120,138,168,98,316,98,204,2,10,2,0,4,10,-6,-6,98,114,14,2,-716},
                {63,83,85,101,121,133,157,189,115,357,131,3,5,11,9,-3,9,13,5,-5,111,131,-3,-647},
                {71,75,93,99,113,131,163,189,223,121,541,-1,9,3,11,-1,11,5,3,11,23,145,3,-675},
                {23,19,21,9,55,11,19,23,17,17,17,21,1,3,1,11,13,1,-3,3,5,1,1,-139},
                {18,18,16,20,12,56,10,18,16,18,18,22,2,4,2,-2,10,12,2,4,4,2,2,-134},
                {34,34,36,36,38,20,116,26,46,48,44,52,4,2,4,-2,6,24,26,0,2,0,4,-276},
                {61,63,71,71,75,79,41,233,49,93,83,113,5,3,-1,3,-5,1,47,51,3,5,9,-513},
                {77,79,79,89,95,99,107,59,307,65,119,157,1,7,1,1,7,-5,3,63,65,1,13,-633},
                {67,67,75,75,83,87,95,101,55,287,53,159,1,1,1,-3,1,5,-1,3,61,63,11,-543},
                {83,87,83,97,105,111,119,127,143,75,359,125,1,5,7,5,-1,-7,13,-3,13,89,127,-639},
                {39,39,41,47,49,53,61,71,79,93,51,351,1,-1,3,3,1,1,-1,-3,7,7,61,-255},
            };
            for (unsigned x=0;x<4096;++x) {
                for (auto c:ts) if ((x&c.mask)==c.mask) level[0][x]|=c.output;
                for (auto c:tsp) if ((x&c.mask)==c.mask) level[3][x]|=c.output;
                for (int row=0;row<16;++row) {
                    unsigned bits=row<8 && x>=2048 ? x^2047 : x;
                    auto w=weights[row];
                    int sum=w[23];
                    for (int i=0;i<12;++i) {
                        sum+=(bits>>i&1) ? w[i] : -w[i];
                        if (i<11) sum+=((bits^(bits>>1))>>i&1) ? -w[12+i] : w[12+i];
                    }
                    if (sum>=0) level[1+row/8][x]|=1<<(row%8);
                }
            }
            // Measured transition points outside the fitted thresholds.
            level[1][0x2fb]=0x40; level[1][0x3f1]=0x40; level[1][0x576]=0x00;
            level[1][0x59e]=0x00; level[1][0x667]=0x00; level[1][0x6cd]=0x80;
            level[1][0x71f]=0xe0; level[1][0x7b0]=0xe0; level[1][0x7c0]=0xc0;
            level[1][0x7c4]=0xe0; level[1][0x83f]=0xc0; level[1][0x84f]=0xe0;
            level[1][0x932]=0x80; level[1][0x998]=0x00; level[1][0xa0d]=0xa0;
            level[1][0xc1c]=0x00;
            level[2][0x57f]=0x57; level[2][0x7cd]=0x00; level[2][0x83f]=0x80;
            level[2][0x85f]=0x80; level[2][0x86f]=0x80; level[2][0x877]=0x80;
            level[2][0x9b8]=0x00; level[2][0xa74]=0x80; level[2][0xa9a]=0x00;
            level[2][0xa9c]=0x00; level[2][0xaa9]=0x80; level[2][0xb07]=0x80;
            level[2][0xc4b]=0x00; level[2][0xc5a]=0x00; level[2][0xd76]=0xc0;
            level[2][0xe28]=0x00; level[2][0xfa0]=0xc0;
        }
    };
    struct Voice {
        uint32_t phase=0x555555, noise=0x7ffffe;
        unsigned noiseDelay=0, pulse=4095, nextPulse=4095;
        unsigned timer=0, divider=0, divisor=1, pending=0;
        unsigned hold=0, held=0, resetNoise=0;
        static constexpr int taps[]={20,18,14,11,9,5,2,0};
        bool frozen=true, rising=false, gateRise=false;
        uint8_t env=0;
        enum {attack, decay, release} state=release;

        unsigned period(const uint8_t *r) const {
            static constexpr unsigned periods[]={
                9,32,63,95,149,220,267,313,392,977,1954,3126,3907,11720,19532,31251
            };
            // A rising gate selects decay for one clock before attack.
            int rate=gateRise ? r[5]&15 : state==attack ? r[5]>>4 : (state==decay ? r[5]&15 : r[6]&15);
            return periods[rate];
        }

        void envelope(const uint8_t *r) {
            unsigned target=period(r);
            // A rate match starts a four-clock pipeline. The direction
            // latches one clock later, so a falling gate can still reverse
            // the step. Divided decay/release adds a clock before this.
            gateRise=false;
            if (pending==4) rising=state==attack;
            if (pending && !--pending && !frozen) {
                if (rising) {
                    if (++env==255 && state==attack) state=decay;
                } else if (state==release || env!=(r[6]>>4)*17) --env;
                frozen=!env;
                // The exponential divider changes only at threshold
                // crossings, including crossings during attack.
                switch (env) {
                    case 0: case 255: divisor=1; break;
                    case 93: divisor=2; break;
                    case 54: divisor=4; break;
                    case 26: divisor=8; break;
                    case 14: divisor=16; break;
                    case 6: divisor=30; break;
                }
            }
            // Missing a comparison delays the next step until the
            // 15-bit rate counter wraps through its 32767 states.
            if (++timer!=target) {
                if (timer==32767) timer=0;
                return;
            }
            timer=0;
            if (state==attack) {
                pending=4;
                divider=0;
            } else if (++divider>=divisor) {
                divider=0;
                if (!frozen) pending=divisor==1?4:5;
            }
        }

        void shiftNoise() {
            noise=((noise<<1)|(((noise>>22)^(noise>>17))&1))&0x7fffff;
        }

        // Skip only clocks on which the rate counter is the sole change.
        // Run gate transitions, comparisons and pending steps in clock order.
        void advanceEnvelope(const uint8_t *r,unsigned clocks) {
            // At rate zero a sample spans multiple nine-clock periods.
            // With a steady sustain or a frozen release, only the last
            // comparison can leave a step in the four-clock pipeline.
            if (clocks>=9 && timer<9 && !gateRise && divisor==1 && !divider &&
                !rising && period(r)==9 && state!=attack &&
                ((frozen && !pending) ||
                 (!frozen && state==decay && env && env==(r[6]>>4)*17))) {
                timer=(timer+clocks%9)%9;
                pending=!frozen && timer<4 ? 4-timer : 0;
                return;
            }
            while (clocks) {
                if (!pending && !gateRise) {
                    unsigned target=period(r);
                    unsigned distance=target+(target<=timer ? 32767 : 0)-timer;
                    if (clocks<distance) {
                        timer+=clocks;
                        if (timer>=32767) timer-=32767;
                        return;
                    }
                    timer=target-1;
                    clocks-=distance-1;
                }
                envelope(r);
                --clocks;
            }
        }

        // At least two clocks, with no sync or waveform feedback.
        void independentClocks(const uint8_t *r,unsigned clocks) {
            advanceEnvelope(r,clocks);
            hold=hold>clocks ? hold-clocks : 0;
            if (r[4]&8) {
                if (resetNoise && resetNoise<=clocks) noise=0x7fffff;
                resetNoise=resetNoise>clocks ? resetNoise-clocks : 0;
                pulse=nextPulse=4095;
                return;
            }
            unsigned freq=r[0]+(r[1]<<8);
            // Offset bit 19 so each rising edge wraps a 20-bit counter.
            // Only edges through clock N-2 have reached the LFSR by N.
            unsigned start=(phase+0x80000)&0xfffff;
            if (noiseDelay && start+freq*noiseDelay<0x100000) shiftNoise();
            uint64_t shifts=(start+uint64_t(freq)*(clocks-2))>>20;
            while (shifts--) shiftNoise();

            // Pulse output trails its comparator by one clock.
            phase=(phase+freq*(clocks-1))&0xffffff;
            comparePulse(r);
            pulse=nextPulse;
            phase=(phase+freq)&0xffffff;
            comparePulse(r);
            unsigned end=(phase+0x80000)&0xfffff;
            noiseDelay=end<freq ? 2 : end<2*freq ? 1 : 0;
        }

        bool step(const uint8_t *r) {
            envelope(r);
            if (hold) --hold;
            if (r[4]&8) {
                if (resetNoise && !--resetNoise) noise=0x7fffff;
                return false;
            }
            uint32_t old=phase;
            phase=(phase+r[0]+(r[1]<<8))&0xffffff;
            uint32_t rising=phase&~old;
            // A rising accumulator bit 19 clocks the noise LFSR two cycles later.
            if (rising&0x080000) noiseDelay=2;
            else if (noiseDelay && !--noiseDelay)
                shiftNoise();
            return rising&0x800000;
        }

        void comparePulse(const uint8_t *r) {
            unsigned width=r[2]+((r[3]&15)<<8);
            nextPulse=(r[4]&8) || (phase>>12)>=width ? 4095 : 0;
        }

        int wave(const uint8_t *r,uint32_t source) const {
            int control=r[4], bits=4095;
            if (!(control&0xf0)) return hold ? held : 0;
            int mode=(control>>4)&7;
            // Combinations of triangle, saw and pulse use the eight
            // measured DAC bits. Pulse and noise still gate the result.
            if (mode==3 || mode>=5) {
                static const Combined combined;
                unsigned x=phase>>12;
                if (mode==5 && (control&4) && !(source&0x800000)) x^=2048;
                bits=combined.level[mode==3 ? 0 : mode-4][x]<<4;
            } else if (control&16) {
                // Ring uses the complemented MSB of the preceding oscillator.
                bool invert=(phase^((control&4)?~source:0))&0x800000;
                bits&=((invert?~phase:phase)>>11)&4094;
            }
            if (mode==2) bits=phase>>12;
            if (control&64) bits&=pulse;
            if (control&128) {
                int value=0;
                for (int bit:taps) value=2*value+((noise>>bit)&1);
                bits&=value<<4;
            }
            return bits;
        }
    } voice[3];
    unsigned fraction=0;
    float low=0,band=0,g=0,k=1,dc=0;
    // The 6581 mixer idles away from ground, so writes to the volume
    // register alone make sound. Programs play 4-bit samples this way.
    // Three voice offsets less the mixer's own, from reSID's 6581 model,
    // in the units of a 12-bit wave times an 8-bit envelope.
    static constexpr float idle=3*0x800*0xff-0xfff*0xff/18;

public:
    void write(int address,uint8_t value) {
        if (address>=25) return;
        if (address<21 && address%7==4) {
            Voice& v=voice[address/7];
            if ((reg[address]&0xf0) && !(value&0xf0)) {
                // Floating waveform DAC, approximate 6581 retention time.
                v.held=v.wave(reg+address-4,voice[(address/7+2)%3].phase);
                v.hold=0x14000;
            }
            if ((value^reg[address])&1) {
                v.gateRise=value&1;
                // Even a gate shorter than one attack step unlocks zero.
                if (value&1) v.frozen=false;
                v.state=(value&1)?Voice::attack:Voice::release;
                // A rising gate can turn a release rate match into
                // attack even if the exponential divider skipped it.
                if ((value&1) && !v.timer) v.pending=v.divisor==1 ? 4 : 5;
                // One clock later a divided step already in flight
                // takes the shorter attack pipeline instead.
                if ((value&1) && v.timer==1 && v.pending==4) {
                    v.pending=3;
                    v.rising=true;
                }
            }
            // Short TEST pulses reset phase but preserve the shift
            // register. A falling edge completes a shift with bit 22 high.
            if ((value^reg[address])&8) {
                if (value&8) {
                    v.phase=0;
                    v.noiseDelay=0;
                    v.pulse=v.nextPulse=4095;
                    v.resetNoise=0x8000;
                } else {
                    v.noise=((v.noise<<1)|((~v.noise>>17)&1))&0x7fffff;
                }
            }
        }
        reg[address]=value;
        // Width writes and TEST release affect the very next clock,
        // using the accumulator before its next increment.
        if (address<21 && address%7>=2 && address%7<=4) {
            int i=address/7;
            voice[i].comparePulse(reg+7*i);
        }
        if (address>=21 && address<=23) {
            float cutoff=((reg[21]&7)+8*reg[22])/2047.f;
            g=std::tan(3.14159265f*(30+12000*cutoff*cutoff)/sampleHz);
            k=1.5f-0.085f*(reg[23]>>4);
        }
    }

    uint8_t oscillator3() const {return voice[2].wave(reg+14,voice[1].phase)>>4;}
    uint8_t envelope3() const {return voice[2].env;}

    int16_t sample() {
        fraction+=clockHz;
        advance(fraction/sampleHz);
        fraction%=sampleHz;
        return output();
    }

    // Only combined saw or noise waveforms feed back into oscillator state.
    static bool feedback(int control) {
        return ((control&128) && (control&0x70)) || ((control&32) && (control&0x50));
    }

    // Clocks until this accumulator's MSB next rises, the only event
    // that can synchronize the following voice.
    unsigned untilRise(int i) const {
        auto r=reg+7*i;
        unsigned freq=r[0]+(r[1]<<8);
        if (!freq || (r[4]&8)) return ~0u;
        unsigned distance=(0x800000-voice[i].phase)&0xffffff;
        if (!distance) distance=0x1000000;
        return (distance+freq-1)/freq;
    }

    void advance(unsigned cycles) {
        bool coupled=false;
        unsigned synced=0;
        for (int i=0;i<3;++i) {
            int c=reg[i*7+4];
            if (c&2) synced|=1<<i;
            if (feedback(c)) coupled=true;
        }
        while (cycles) {
            // No intermediate output is observed between samples or writes.
            // Run the voices separately up to the clock before a sync.
            unsigned quiet=coupled ? 0 : cycles;
            if (!coupled)
                for (int i=0;i<3;++i)
                    if (synced&(1<<i)) quiet=std::min(quiet,untilRise((i+2)%3)-1);
            if (quiet>=2) {
                for (int i=0;i<3;++i) voice[i].independentClocks(reg+7*i,quiet);
                cycles-=quiet;
                continue;
            }
            --cycles;
            bool rise[3];
            for (int i=0;i<3;++i) rise[i]=voice[i].step(reg+i*7);
            // An oscillator being synchronized cannot propagate its own
            // MSB transition to the following voice on the same clock.
            bool sync[3];
            for (int i=0;i<3;++i) sync[i]=(reg[i*7+4]&2) && rise[(i+2)%3];
            for (int i=0;i<3;++i)
                if (sync[i] && !sync[(i+2)%3]) voice[i].phase=0;
            // On the 6581 the saw MSB feeds back into the accumulator.
            // A combined waveform can pull that bit low.
            for (int i=0;i<3;++i) {
                auto r=reg+i*7;
                auto& v=voice[i];
                int control=r[4];
                // The pulse comparator output reaches the waveform one clock later.
                v.pulse=v.nextPulse;
                v.comparePulse(r);
                if (!feedback(control)) continue;
                int bits=v.wave(r,voice[(i+2)%3].phase);
                if ((control&32) && !(bits&0x800)) v.phase&=0x7fffff;
                // Low waveform lines also discharge the connected noise taps.
                if (control&128)
                    for (int j=0;j<8;++j)
                        if (!(bits&(0x800>>j))) v.noise&=~(1u<<Voice::taps[j]);
            }
        }
    }

    int16_t output() {
        float dry=idle,input=0;
        for (int i=0;i<3;++i) {
            auto r=reg+i*7;
            if (!(r[4]&0xf0)) continue;
            float value=(voice[i].wave(r,voice[(i+2)%3].phase)-2048)*voice[i].env;
            if (reg[23]&(1<<i)) input+=value;
            else if (i!=2 || !(reg[24]&128)) dry+=value;
        }
        // Two-integrator state-variable filter with selectable outputs.
        float hp=(input-(k+g)*band-low)/(1+g*(g+k));
        float bp=band+g*hp,lp=low+g*bp;
        band=2*bp-band;
        low=2*lp-low;
        // A silent filter decays into subnormal floats, which many FPUs
        // handle far more slowly. These levels are inaudible.
        if (std::fabs(band)<1e-9f) band=0;
        if (std::fabs(low)<1e-9f) low=0;
        if (reg[24]&16) dry+=lp;
        if (reg[24]&32) dry+=bp;
        if (reg[24]&64) dry+=hp;
        float out=dry*(reg[24]&15)/1200.f;
        dc+=.002f*(out-dc);
        if (std::fabs(dc)<1e-9f) dc=0;
        return int16_t(std::clamp(out-dc,-32767.f,32767.f));
    }
};
