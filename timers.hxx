#pragma once
#include "machine.hxx"
#include <cstdint>
#include "cia.hxx"

namespace cia {
// Select original 6526 timing independently of the VIC revision.
inline bool original=false;
struct Timer {
    uint16_t latch=0xffff, count=0xffff;
    uint8_t control=0;
    bool toggle=true,pulse=false;

    // Two PHI2 stages between a count request and the decrement. STOP
    // leaves pending requests in flight. Reload cancels the next decrement.
    unsigned stages=0,load=0;
    void configure(uint8_t value) {
        if ((value&1) && !(control&1)) toggle=true;
        if (value&16) load=2;
        control=value&~16;
    }
    bool clock(bool input) {
        if (stages&2) --count;
        stages=((stages&1)<<1)|((control&1) && input);
        pulse=!count && (stages&2);
        if (pulse) {
            toggle=!toggle;
            if (control&8) {
                stages=0;
                control&=~1;
            }
        }
        if ((load && !--load) || pulse) {
            count=latch;
            stages&=1;
        }
        return pulse;
    }
};
struct Chip {
    Timer timers[2];
    // Timer A supplies two half-clocks per output bit. One more
    // byte can wait in SDR while the current byte shifts out.
    unsigned cntLowHistory=0;
    bool restartFlag=false;
    unsigned serialClocks=0, serialDelay=0;
    bool serialQueued=false;
    uint8_t sdr=0,serialShift=0;
    unsigned received=0;
    bool cnt=true,sp=true,cntEdge=false;
    bool serialOutput() const { return timers[0].control&64; }

    // A peripheral drives CNT and SP in input mode. Only rising CNT
    // edges shift data. SDR holds the previous byte until bit eight.
    void serialInput(bool clock,bool data) {
        if (serialOutput()) return;
        bool rise=!cnt && clock;
        cnt=clock;
        sp=data;
        if (!rise) return;
        cntEdge=true;
        serialShift=uint8_t((serialShift<<1)|int(sp));
        if (++received==8) {
            received=0;
            sdr=serialShift;
            flags|=8;
            if (!asserted && (flags&mask)) {
                update();
                delay=original ? 2 : 1;
            }
        }
    }
    void writeSerial() {
        if (!(timers[0].control&64)) return;
        // A byte can be reloaded after its last data bit, even
        // before the final return to idle.
        if (serialClocks==1 && !serialQueued) {
            cnt=true;
            serialClocks=0;
        }
        if (serialClocks && serialClocks<16) serialQueued=true;
        else serialClocks=16;
    }
    TimeOfDay tod;
    void alarmMatch() {
        flags|=4;
        if (!asserted && (flags&mask)) {
            update();
            delay=original ? 2:1;
        }
    }
    uint8_t mask=0,flags=0;
    bool asserted=false,edge=false;
    unsigned delay=0;
    bool deferNmi=false;
    // Three on an ICR read, two on the next clock, one on the last
    // clock when masking can still cancel a new interrupt.
    unsigned ackClocks=0;
    unsigned icrBit7Clocks=0;
    bool nmiReady() const { return edge && !delay; }
    bool irqSampled() const { return asserted && !delay; }
    void update() {
        if (!asserted && (flags&mask)) asserted=edge=true;
    }
    void advance(unsigned cycles) {
        auto& a=timers[0];auto& b=timers[1];
        if (!cycles) return;
        deferNmi=false;
        icrBit7Clocks=icrBit7Clocks>cycles ? icrBit7Clocks-cycles : 0;
        // Skip quiet clocks when neither timer can reach zero. With A
        // quiet, a timer B that counts A's underflows is idle as well.
        auto quiet=[&](const Timer& t,bool idle,bool phi2) {
            return !t.load && ((!t.stages && idle) || (t.stages==3 && phi2 && t.count>cycles));
        };
        if (!serialOutput() && !cntEdge && !serialDelay &&
            quiet(a,!(a.control&1),(a.control&33)==1) &&
            quiet(b,!(b.control&1) || (b.control&64),(b.control&0x61)==1)) {
            if (a.stages) a.count-=cycles;
            if (b.stages) b.count-=cycles;
            delay=delay>cycles ? delay-cycles : 0;
            ackClocks=ackClocks>cycles ? ackClocks-cycles : 0;
            a.pulse=b.pulse=false;
            return;
        }
        for (unsigned i=0;i<cycles;++i) {
            if (delay) --delay;
            cntLowHistory=cntLowHistory*2+!cnt;
            unsigned mode=(b.control>>5)&3;
            if (serialDelay && !--serialDelay) flags|=8;
            if (a.clock((a.control&32) ? cntEdge : true)) {
                flags|=1;
                // The final data bit goes out on the falling edge.
                // The flag follows four clocks later. VICE SDR sweeps
                // show an extra half-period at latch 2. A zero latch
                // triggers timer IRQs but cannot clock out a byte.
                if (a.latch && serialClocks) {
                    if (serialClocks==2) serialDelay=a.latch==2 ? 7:4;
                    if (serialClocks==16) serialShift=sdr;
                    cnt=serialClocks&1;
                    if (!cnt) {
                        sp=serialShift&128;
                        serialShift<<=1;
                    }
                }

                if (a.latch && serialClocks && !--serialClocks) {
                    if (serialQueued) serialClocks=16;
                    serialQueued=false;
                }
            }
            bool bPulse=b.clock(!mode || (mode==1 && cntEdge) ||
                                (mode>=2 && a.pulse && (mode==2 || cnt)));
            cntEdge=false;
            if (bPulse && !(original && ackClocks==3)) flags|=2;
            if (ackClocks) --ackClocks;
            // The 6526 can lose timer B's flag after an ICR read
            // while still driving the masked interrupt output.
            if (!asserted && ((flags&mask) || (bPulse && (mask&2)))) {
                asserted=edge=true;
                delay=original?2:1;
            }
        }
    }
    uint8_t read(unsigned reg) {
        if (reg>=8 && reg<=11) return tod.read(reg-8);
        if (reg==12) return sdr;
        if (reg==13) {
            ackClocks=3;
            uint8_t status=flags|(asserted && delay<2 ? 128 : 0);
            // An original 6526 clears the sources before the delayed
            // interrupt bit. A second read one clock later can see $80.
            if (icrBit7Clocks==1) status|=128;
            icrBit7Clocks=(original && delay) ? 2:0;
            if (delay==1) deferNmi=true;
            if (delay==2) edge=false;
            asserted=false;
            delay=0;
            flags=0;
            return status;
        }
        if (reg>=14) return timers[reg-14].control;
        return timers[(reg-4)/2].count>>((reg&1)*8);
    }
    void write(unsigned reg,uint8_t value) {
        if (reg>=8 && reg<=11) {
            if (tod.write(reg-8,value,timers[1].control&128)) alarmMatch();
        } else if (reg==12) {
            sdr=value;
            writeSerial();
        } else if (reg==13) {
            if (value&128) mask|=value&31;
            else mask&=~value;
            // Two clocks after a read, masking can cancel a pending
            // interrupt. Once asserted, only an ICR read clears it.
            if (original && ackClocks==1 && delay==2 && !(mask&flags)) {
                edge=asserted=false;
                delay=0;
            }
            update();
        } else if (reg>=14) {
            if (reg==14 && serialOutput()!=bool(value&64)) {
                if (serialOutput()) {
                    // The two SDR/ICR measurements distinguish an IRQ
                    // on abort from one on switching back to output.
                    // Keep the recent active-low CNT samples, newest
                    // first, to resolve the two edges of each pulse.
                    auto latch=timers[0].latch;
                    unsigned h=(cntLowHistory*2+!cnt)>>(latch==2 ? 3:0);
                    bool shifting=serialClocks>1 || (latch==2 && !serialDelay);
                    restartFlag=(h&0x18) || ((h&7)==3 && shifting)
                                || (!latch && serialClocks);
                    bool started=serialClocks<15 || (cntLowHistory&8);
                    if (serialClocks && (!latch || (serialClocks>1 && started)))
                        serialDelay=4;
                } else {
                    serialDelay=restartFlag ? 4:0;
                    restartFlag=false;
                }
                cntLowHistory=0;
                cnt=sp=true;
                cntEdge=false;
                received=serialShift=0;
                serialClocks=0;
                serialQueued=false;
            }
            timers[reg-14].configure(value);
        }
        else {
            auto& t=timers[(reg-4)/2];
            if (reg&1) {
                t.latch=(t.latch&255)|(value<<8);
                if (!(t.control&1)) t.count=t.latch;
            } else t.latch=(t.latch&0xff00)|value;
            // Latch writes on the reload clock feed the counter too.
            if (t.pulse) t.count=t.latch;
        }
    }
    uint8_t portB(uint8_t pins) const {
        for (int i=0;i<2;++i) {
            auto& t=timers[i];
            if (!(t.control&2)) continue;
            int bit=64<<i;
            if ((t.control&4) ? t.toggle : t.pulse) pins|=bit;
            else pins&=~bit;
        }
        return pins;
    }
};
inline Chip chips[2];
inline bool timerRegister(unsigned reg) { return reg>=4; }
inline bool serialCable=false;
inline unsigned mainsPhase=0;
inline void advance(unsigned cycles) {
    // Optional user-port jumper between the two CIAs. Keep both
    // timers in lockstep so an instruction cannot hide a clock edge.
    if (serialCable && chips[0].serialOutput()!=chips[1].serialOutput()) {
        unsigned tx=chips[1].serialOutput();
        auto& sender=chips[tx];
        auto& receiver=chips[1-tx];
        for (unsigned i=0;i<cycles;++i) {
            sender.advance(1);
            receiver.advance(1);
            receiver.serialInput(sender.cnt,sender.sp);
        }
    } else {
        chips[0].advance(cycles);
        chips[1].advance(cycles);
    }
    mainsPhase+=cycles*machine::mainsHz;
    while (mainsPhase>=machine::clockHz) {
        mainsPhase-=machine::clockHz;
        for (auto& chip:chips)
            if (chip.tod.pulse(chip.timers[0].control&128)) chip.alarmMatch();
    }
}
}
