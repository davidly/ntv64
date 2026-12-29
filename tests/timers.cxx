#include <cstdio>
#include <cassert>
#include <initializer_list>
#include "timers.hxx"

static void clockTests() {
    cia::TimeOfDay clock;
    clock.write(0,0,false);
    for (int i=0;i<5;++i) clock.pulse(false);
    for (int i=0;i<5;++i) clock.pulse(true);
    assert(clock.read(0)==0);
    clock.pulse(true);
    assert(clock.read(0)==1);
    for (bool pal : {false,true}) {
        cia::Chip c;
        c.write(13,0x84);
        c.write(15,128);
        c.write(11,0x92); // noon alarm, no AM/PM inversion
        c.write(15,0);
        c.write(11,0x11);
        c.write(10,0x59);
        c.write(9,0x59);
        c.write(8,9);
        assert(c.read(11)==0x11);
        for (int i=0;i<(pal?4:5);++i) assert(!c.tod.pulse(pal));
        assert(c.tod.pulse(pal));
        c.alarmMatch();
        assert(c.read(13)==0x84);
        assert(c.read(10)==0x59 && c.read(8)==9); // snapshot
        assert(c.read(11)==0x92 && !c.read(8));
        c.write(11,0x92);
        assert(!c.tod.running && c.read(11)==0x12);
        c.write(9,0x1f);
        c.write(8,0x0f);
        for (int i=0;i<(pal?5:6);++i) c.tod.pulse(pal);
        assert(c.read(8)==0 && c.read(9)==0x1f);
        c.write(8,9);
        for (int i=0;i<(pal?5:6);++i) c.tod.pulse(pal);
        assert(c.read(9)==0x10 && c.read(10)==0);
    }
}

// Skipping quiet clocks must match stepping one at a time, including
// both timers running, cascades, one-shot stops and pending interrupts.
static void batchTests() {
    bool saved=cia::original;
    unsigned seed=1;
    auto random=[&](unsigned n) { seed=seed*1664525u+1013904223u; return (seed>>16)%n; };
    for (bool original:{false,true}) {
        cia::original=original;
        cia::Chip fast,slow;
        for (int i=0;i<200000;++i) {
            static constexpr uint8_t regs[]={4,5,6,7,13,14,15};
            if (!random(3)) {
                unsigned reg=regs[random(7)];
                uint8_t value=uint8_t(random(256));
                if (reg==14) value&=0x19;
                if (reg==15) value&=0x79;
                if (reg==5 || reg==7) value&=1;
                fast.write(reg,value);
                slow.write(reg,value);
            }
            unsigned n=random(random(8) ? 9 : 400);
            fast.advance(n);
            for (unsigned j=0;j<n;++j) slow.advance(1);
            for (int t=0;t<2;++t) {
                assert(fast.timers[t].count==slow.timers[t].count);
                assert(fast.timers[t].stages==slow.timers[t].stages);
                assert(fast.timers[t].toggle==slow.timers[t].toggle);
                if (n) assert(fast.timers[t].pulse==slow.timers[t].pulse);
            }
            assert(fast.flags==slow.flags && fast.asserted==slow.asserted);
            assert(fast.irqSampled()==slow.irqSampled());
            if (!random(20)) assert(fast.read(13)==slow.read(13));
        }
    }
    cia::original=saved;
}

static void serialTests() {
    bool saved=cia::original;
    for (bool original : {false,true}) {
        cia::original=original;
        cia::Chip c;
        c.write(12,0x55);
        c.write(13,0x88);
        for (unsigned bit=0x80;bit;bit>>=1) {
            c.serialInput(false,false);
            c.serialInput(false,0x96&bit);
            c.serialInput(true,0x96&bit);
            c.serialInput(true,!(0x96&bit)); // held high, no second edge
            if (bit!=1) assert(c.read(12)==0x55 && !c.read(13));
        }
        assert(c.read(12)==0x96 && !c.irqSampled());
        c.advance(1);
        assert(c.irqSampled()!=original);
        c.advance(1);
        assert(c.irqSampled() && c.read(13)==0x88 && !c.read(13));
        assert(c.read(12)==0x96);
    }

    // Clock timer A and timer B from the same external CNT pin.
    // The eighth rising edge completes SDR and advances both counters.
    for (bool original : {false,true}) {
        cia::original=original;
        cia::Chip c;
        for (int low:{4,6}) {
            c.write(low,20);
            c.write(low+1,0);
        }
        c.write(14,33);
        c.write(15,33);
        c.write(13,0x8c);
        for (int i=0;i<8;++i) {
            c.serialInput(false,false);
            c.advance(4);
            c.serialInput(true,i&1);
            c.advance(4);
        }
        c.alarmMatch();
        assert(c.read(4)==12 && c.read(6)==12);
        assert(c.read(12)==0x55 && c.irqSampled());
        assert(c.read(13)==0x8c && !c.read(13));
    }

    for (int tx : {0,1}) for (bool linked : {false,true}) {
        cia::serialCable=linked;
        auto& out=cia::chips[tx];
        auto& in=cia::chips[1-tx];
        out={};
        in={};
        out.write(4,5);
        out.write(5,0);
        out.write(14,0x51);
        out.write(12,0x93);
        cia::advance(15);
        out.write(12,0x2d);
        cia::advance(90);
        assert(in.read(12)==(linked ? 0x93 : 0));
        assert(in.read(13)==(linked ? 8 : 0));
        cia::advance(96);
        assert(in.read(12)==(linked ? 0x2d : 0));
        assert(in.read(13)==(linked ? 8 : 0));
    }
    cia::serialCable=false;
    cia::original=saved;
    std::puts("CIA serial input, interrupt timing and bidirectional cable passed");
}

int main() {
    batchTests();
    serialTests();
    clockTests();
    // Count serial completions over three byte periods with one
    // buffered byte. An active transfer signals once on abort.
    for (bool cancel:{false,true}) {
        cia::Chip chip;
        chip.write(4,5);
        chip.write(5,0);
        chip.write(14,0x51);
        chip.write(12,0xa5);
        chip.advance(12);
        chip.write(12,0xa5);
        if (cancel) chip.write(14,1);
        int completed=0;
        for (int i=0;i<288;++i) {
            chip.advance(1);
            if (chip.read(13)&8) ++completed;
        }
        assert(completed==(cancel ? 1 : 2));
    }
    // Read ICR one clock before underflow. Only timer B on the
    // original chip loses the source bit. The interrupt still arrives.
    for (bool original:{false,true}) for (int timer:{0,1}) {
        cia::original=original;
        cia::Chip c;
        c.write(4+2*timer,12);
        c.write(5+2*timer,0);
        c.write(13,128|(1<<timer));
        c.write(14+timer,9);
        c.advance(13);
        assert(c.read(13)==0);
        c.advance(1);
        assert(!c.nmiReady());
        c.advance(1);
        assert(c.nmiReady()==!original);
        c.advance(1);
        assert(c.nmiReady());
        int source=original && timer ? 0 : 1<<timer;
        assert(c.read(13)==(128|source));
    }
    // PAL register sweeps for both interrupt delays. Sample each offset in a separate run
    // because reading the interrupt control register clears the flags.
    for (bool original : {false,true}) for (int timer=0;timer<2;++timer) for (int force : {0,16})
        for (int once : {0,8}) for (int clock=4;clock<=31;++clock) {
            cia::original=original;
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
            assert(probe.irqSampled()==(clock>first+original));
            int source=clock>=first ? 1<<timer : 0;
            assert(probe.read(13)==(source|(clock>=first+original?128:0)));
            assert(!probe.irqSampled());
        }
    cia::original=false;
    // x64sc PAL, start A from zero with a new low latch. At clock
    // six the first pulse has reached B, even for a 12-cycle latch.
    for (int latch:{1,2,3,12}) {
        cia::Chip t;
        t.write(4,0); t.write(5,0);
        t.write(6,200); t.write(7,0);
        t.write(15,0x51);
        t.write(4,latch);
        t.write(14,0x17);
        t.advance(3);
        assert(t.read(6)==200);
        t.advance(1);
        assert(t.read(6)==199);
        t.advance(2);
        assert(t.read(6)==(latch==1 ? 198:199));
        assert(t.portB(255)==(latch==1 || latch==12 ? 191:255));
    }
    // A low-byte write during a zero underflow changes that reload.
    for (int reg : {4,6}) {
        cia::Chip t;
        t.write(reg,0);
        t.write(reg+1,0);
        t.write(14+(reg-4)/2,17);
        t.advance(2);
        assert(t.read(13)==(reg==4 ? 1 : 2));
        t.write(reg,12);
        assert(t.read(reg)==12);
        t.advance(2);
        assert(t.read(reg)==11);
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
    c.advance(1); // leave the underflow reload cycle
    c.write(4,2);
    assert(c.read(4)==9);
    c.write(5,0);
    assert(c.read(4)==9); // writing the latch while running
    c.advance(9);
    assert(c.read(4)==2 && c.read(13)==1);
    c.write(14,0);
    c.advance(20);
    assert(c.read(4)==1);
    c.write(4,7);
    c.write(14,16);
    c.advance(1);
    assert(c.read(4)==1);
    c.advance(1);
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
    c.advance(1); // third A underflow at 25, still in transit to B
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
