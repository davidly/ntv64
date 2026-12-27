#include <cassert>
#include <initializer_list>
#include "timers.hxx"

int main() {
    // PAL x64sc register sweeps. Sample each offset in a separate run
    // because reading the interrupt control register clears the flags.
    for (int timer=0;timer<2;++timer) for (int force : {0,16})
        for (int once : {0,8}) for (int clock=4;clock<=31;++clock) {
            cia::Chip probe;
            probe.write(4+timer*2,12);
            probe.write(5+timer*2,0);
            probe.write(13,128|(1<<timer));
            probe.write(14+timer,1|force|once);
            probe.advance(clock);
            int first=force ? 15 : 14;
            int expected=first-clock;
            if (clock>=first) {
                int phase=(clock-first)%13;
                expected=once || !phase ? 12 : 13-phase;
            }
            assert(probe.read(4+timer*2)==expected);
            assert(probe.irqSampled()==(clock>first));
            assert(probe.read(13)==(clock>=first ? (128|(1<<timer)) : 0));
            assert(!probe.irqSampled());
        }
    cia::Chip c;
    c.write(4,9);
    c.write(5,0);
    c.write(14,17);
    assert(c.read(14)==1);
    c.advance(11);
    assert(c.read(4)==1 && c.read(13)==0);
    c.advance(1);
    assert(c.read(4)==9 && !c.asserted);
    c.write(13,129);
    assert(c.asserted && c.read(13)==129 && !c.asserted && c.read(13)==0);
    c.write(13,1);
    c.write(4,2);
    c.write(5,0);
    assert(c.read(4)==9); // writing the latch while running
    c.advance(10);
    assert(c.read(4)==2 && c.read(13)==1);
    c.write(14,0);
    c.advance(20);
    assert(c.read(4)==2);
    c.write(4,7);
    c.write(14,16);
    assert(c.read(4)==7 && c.read(14)==0);
    c.write(14,9);
    c.advance(100);
    assert(c.read(4)==7 && c.read(14)==8 && c.read(13)==1);
    c.advance(100);
    assert(!c.read(13));
    c.write(14,33); // no external CNT
    c.advance(100);
    assert(c.read(4)==7);
    c.write(14,1);
    c.write(6,2);
    c.write(7,0);
    c.write(15,65);
    c.write(13,130);
    c.advance(24);
    assert(c.read(6)==0 && !c.asserted);
    c.advance(1);
    assert(c.read(6)==2 && c.read(13)==131);
    c.write(14,0);
    c.write(15,0);
    c.write(15,23); // PB7 toggle
    c.advance(5);
    assert(c.portB(255)==127);
    c.advance(3);
    assert(c.portB(0)==128);
    c.write(15,0);
    c.write(14,19); // PB6 pulse
    c.advance(10);
    assert(c.portB(0)==64);
    c.advance(1);
    assert(c.portB(0)==0);
    c={};
    c.write(14,1);
    c.advance(65536);
    assert(c.read(4)==1 && !c.read(5) && !c.read(13));
    c.advance(1);
    assert(c.read(13)==1 && c.read(5)==255);
}
