#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>

// Digital SID model. Oscillators and envelopes advance in PAL chip cycles.
// Waveform combinations and the analog filter are approximations.
class Mos6581 {
public:
    static constexpr int clockHz=985248, sampleHz=48000;
private:
    uint8_t reg[25]={};
    struct Voice {
        uint32_t phase=0, noise=0x7ffff8;
        unsigned timer=0, divider=0, divisor=1, pending=0;
        bool rising=false, gateRise=false;
        uint8_t env=0;
        enum {attack, decay, release} state=release;

        void envelope(const uint8_t *r) {
            static constexpr unsigned periods[]={
                9,32,63,95,149,220,267,313,392,977,1954,3126,3907,11720,19532,31251
            };
            // A rising gate selects decay for one clock before attack.
            int rate=gateRise ? r[5]&15 : state==attack ? r[5]>>4 : (state==decay ? r[5]&15 : r[6]&15);
            // A rate match starts a four-clock pipeline. The direction
            // latches one clock later, so a falling gate can still reverse
            // the step. Divided decay/release adds a clock before this.
            gateRise=false;
            if (pending==4) rising=state==attack;
            if (pending && !--pending) {
                if (rising) {
                    if (++env==255 && state==attack) state=decay;
                } else if (env && (state==release || env!=(r[6]>>4)*17)) --env;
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
            if (++timer!=periods[rate]) {
                if (timer==32767) timer=0;
                return;
            }
            timer=0;
            if (state==attack) {
                pending=4;
                divider=0;
            } else if (++divider>=divisor) {
                divider=0;
                if (env) pending=divisor==1?4:5;
            }
        }

        bool step(const uint8_t *r) {
            envelope(r);
            if (r[4]&8) return false;
            uint32_t old=phase;
            phase=(phase+r[0]+(r[1]<<8))&0xffffff;
            uint32_t rising=phase&~old;
            if (rising&0x080000)
                noise=((noise<<1)|(((noise>>22)^(noise>>17))&1))&0x7fffff;
            return rising&0x800000;
        }

        int wave(const uint8_t *r,uint32_t source) const {
            int control=r[4], bits=4095;
            if (!(control&0xf0)) return 0;
            if (control&16) {
                bool invert=(phase^((control&4)?source:0))&0x800000;
                bits&=((invert?~phase:phase)>>11)&4094;
            }
            if (control&32) bits&=phase>>12;
            if (control&64) {
                unsigned width=r[2]+((r[3]&15)<<8);
                if (!(control&8) && (phase>>12)<width) bits=0;
            }
            if (control&128) {
                int value=0;
                for (int bit:{22,20,16,13,11,7,4,2}) value=2*value+((noise>>bit)&1);
                bits&=value<<4;
            }
            return bits;
        }
    } voice[3];
    unsigned fraction=0;
    float low=0,band=0,g=0,k=1,dc=0;

public:
    void write(int address,uint8_t value) {
        if (address>=25) return;
        if (address<21 && address%7==4) {
            Voice& v=voice[address/7];
            if ((value^reg[address])&1) {
                v.gateRise=value&1;
                v.state=(value&1)?Voice::attack:Voice::release;
                // A rising gate at a rate match can unfreeze zero.
                if ((value&1) && !v.timer && !v.env) v.pending=4;
            }
            if (value&8) {v.phase=0; v.noise=0x7ffff8;}
        }
        reg[address]=value;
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

    void advance(unsigned cycles) {
        while (cycles--) {
            bool rise[3];
            for (int i=0;i<3;++i) rise[i]=voice[i].step(reg+i*7);
            // An oscillator being synchronized cannot propagate its own
            // MSB transition to the following voice on the same clock.
            bool sync[3];
            for (int i=0;i<3;++i) sync[i]=(reg[i*7+4]&2) && rise[(i+2)%3];
            for (int i=0;i<3;++i)
                if (sync[i] && !sync[(i+2)%3]) voice[i].phase=0;
        }
    }

    int16_t output() {
        float dry=0,input=0;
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
        if (reg[24]&16) dry+=lp;
        if (reg[24]&32) dry+=bp;
        if (reg[24]&64) dry+=hp;
        float out=dry*(reg[24]&15)/1200.f;
        dc+=.002f*(out-dc);
        return int16_t(std::clamp(out-dc,-32767.f,32767.f));
    }
};
