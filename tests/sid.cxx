#include "../sid.hxx"
#include <cassert>
#include <cstdio>
#include <random>

static void advance(Mos6581& sid,int n) {
    while (n--) sid.sample();
}

// Compare low and high pass response with the same pulse train, well
// above and below its fundamental. Measure energy after filter settling.
static double energy(int mode,int cutoff,int resonance=0,int route=4,bool fundamental=false) {
    Mos6581 sid;
    sid.write(15,32);
    sid.write(17,8);
    sid.write(20,0xf0);
    sid.write(18,0x41);
    sid.write(22,cutoff);
    sid.write(23,(resonance<<4)|route);
    sid.write(24,mode|15);
    advance(sid,9600); // the volume step itself is audible and must decay
    double sum=0, real=0, imag=0;
    const double step=2*3.141592653589793*Mos6581::clockHz/(2048.*Mos6581::sampleHz);
    for (int i=0;i<4800;++i) {
        double sample=sid.sample();
        sum+=sample*sample;
        if (fundamental) {
            real+=sample*std::cos(i*step);
            imag+=sample*std::sin(i*step);
        }
    }
    return fundamental ? std::hypot(real,imag) : sum;
}

// FNV-1a of OSC3 or ENV3 reads from standalone reSID (libsidplayfp
// 2.16.0, MOS6581, single-clock stepping). No audio files are needed.
static void referenceTraces() {
    struct Trace { unsigned control, expected; };
    const Trace traces[]={
        {0x10,0x92ce7428}, {0x14,0x4cfdf923}, {0x20,0x2a6fa969},
        {0x22,0xde08542c}, {0x40,0xa543b535}, {0x41,0xae4e5523},
        {0x80,0x95abb913}, {0x90,0x29919373}, {0xa0,0x08d05247},
        {0x30,0x428db0ee}, {0x50,0x655cf229}, {0x60,0x0cbedb85},
        {0x70,0x8d68c97a}, {0xc0,0x75a104c5}, {0xf0,0x75a104c5}
    };
    for (auto trace:traces) {
        Mos6581 chip;
        auto store=[&](int r,int v) { chip.advance(6); chip.write(r,v); };
        store(11,8);
        store(18,8);
        store(8,201);
        store(14,220);
        store(15,254);
        store(16,211);
        store(17,6);
        store(19,0);
        store(20,144);
        chip.advance(41121); // settle TEST and release before starting both oscillators
        store(11,32);
        store(18,trace.control);
        uint32_t hash=2166136261u;
        for (int i=0;i<192;++i) {
            bool envelope=trace.control==0x41;
            if (envelope && (i==64 || i==128)) store(18,i==64 ? 64 : 65);
            chip.advance(i ? 8 : 4);
            int value=envelope ? chip.envelope3() : chip.oscillator3();
            hash=(hash^value)*16777619u;
        }
        assert(hash==trace.expected);
    }

    // Reach each phase in saw mode before combining the waves.
    // This isolates the transfer curve from saw MSB feedback.
    const Trace curves[]={
        {0x30,0x46ca5671}, {0x50,0x256cb2c9},
        {0x60,0xf09a7bac}, {0x70,0x1095e781}
    };
    for (auto curve:curves) {
        Mos6581 chip;
        uint32_t hash=2166136261u;
        for (int x=0;x<4096;++x) {
            chip.write(18,8);
            chip.advance(1);
            chip.write(18,32);
            chip.write(14,uint8_t(x<<4));
            chip.write(15,uint8_t(x>>4));
            chip.advance(256);
            chip.write(14,0);
            chip.write(15,0);
            chip.write(18,curve.control);
            chip.advance(1);
            hash=(hash^chip.oscillator3())*16777619u;
        }
        assert(hash==curve.expected);
    }

    // Read every cycle, including the first clock after pulse width
    // changes. Exercise ring modulation and hard sync independently.
    const Trace sweeps[]={
        {0x30,0xc710e67e}, {0x50,0xdd853048}, {0x60,0xb302175d},
        {0x70,0x18a6ead5}, {0x54,0xf141b0ee}, {0x32,0x5f1ffce3},
        {0x52,0x34446c9b}, {0x62,0xa45a2604}, {0x72,0x57c8d1f7},
        {0x40,0xa5c7855d}
    };
    for (auto trace:sweeps) {
        Mos6581 chip;
        chip.write(11,8);
        chip.write(18,8);
        chip.write(8,0x67);
        chip.write(7,0x43);
        chip.advance(64);
        chip.write(11,32);
        chip.write(18,trace.control);
        uint32_t hash=2166136261u;
        for (unsigned j=0;j<256;++j) {
            for (unsigned i=0;i<256;++i) {
                switch (i) {
                    case 0:chip.write(14,uint8_t(j*73+17)); break;
                    case 6:chip.write(15,uint8_t(j*29+51)); break;
                    case 12:chip.write(16,uint8_t(j*101)); break;
                    case 18:chip.write(17,uint8_t(j*7)); break;
                }
                chip.advance(1);
                hash=(hash^chip.oscillator3())*16777619u;
            }
        }
        assert(hash==trace.expected);
    }

    // Retrigger during divided release at every phase of rate zero.
    Mos6581 settled;
    settled.advance(45004);
    uint32_t hash=2166136261u;
    for (int level=10;level<=110;level+=10) {
        auto attack=settled;
        attack.write(18,1);
        attack.advance(9*level);
        attack.write(18,0);
        for (int delay=54;delay<144;++delay) {
            auto chip=attack;
            chip.advance(delay);
            chip.write(18,1);
            for (int i=0;i<80;++i) {
                chip.advance(1);
                hash=(hash^chip.envelope3())*16777619u;
            }
        }
    }
    assert(hash==0x76895158);
    puts("SID matched 15 reSID traces, 4 phase curves, 10 waveform sweeps and 990 ADSR retriggers");
}

// A single clock always takes the full synchronization and feedback path.
static void compareBatches() {
    Mos6581 batched,single;
    std::mt19937 random(123);
    for (int i=0;i<200000;++i) {
        int address=random()%25;
        uint8_t value=uint8_t(random());
        if (i%100<70 && address<21 && address%7==4)
            value=uint8_t((16<<(random()%4))|(value&13));
        batched.write(address,value);
        single.write(address,value);
        unsigned clocks=random()%48;
        batched.advance(clocks);
        for (unsigned j=0;j<clocks;++j) single.advance(1);
        assert(batched.oscillator3()==single.oscillator3());
        assert(batched.envelope3()==single.envelope3());
        assert(batched.output()==single.output());
    }
    // Cross many noise shifts, the TEST reset and rate counter wrap,
    // then expose the delayed edges one clock at a time.
    for (int base:{0,7,14}) {
        batched.write(base+4,0);
        single.write(base+4,0);
    }
    for (int i=0;i<100;++i) {
        for (int address=14;address<21;++address) {
            uint8_t value=address==18 ? (i%5==0 ? 0x89 : 0x80|(i&1)) : random();
            batched.write(address,value);
            single.write(address,value);
        }
        unsigned clocks=32766+i%5;
        batched.advance(clocks);
        for (unsigned j=0;j<clocks;++j) single.advance(1);
        for (int j=0;j<32;++j) {
            assert(batched.oscillator3()==single.oscillator3());
            assert(batched.envelope3()==single.envelope3());
            assert(batched.output()==single.output());
            batched.advance(1);
            single.advance(1);
        }
    }
    // A sustain change can expose a step left in any of the four
    // pipeline stages by a rate-zero batch. Check every timer phase.
    for (int phase=0;phase<9;++phase) {
        Mos6581 fast,ref;
        auto writeBoth=[&](int address,uint8_t value) {
            fast.write(address,value);
            ref.write(address,value);
        };
        auto compare=[&](int n) {
            fast.advance(n);
            while (n--) ref.advance(1);
            assert(fast.envelope3()==ref.envelope3());
        };
        compare(100+phase);
        writeBoth(20,0xf0);
        writeBoth(18,0x21);
        compare(2500);
        assert(fast.envelope3()==255);
        compare(43);
        writeBoth(20,0xe0);
        for (int i=0;i<24;++i) compare(1);
        writeBoth(18,0x20);
        for (int i=0;i<24;++i) compare(1);
    }
    puts("SID batches matched single clocks across 200000 register writes");
}

int main() {
    compareBatches();
    referenceTraces();
    // Gate rises one clock before the rate-0 comparison. A slower
    // decay setting on that clock makes attack miss the comparison.
    for (unsigned decay:{0u,1u}) {
        Mos6581 chip;
        chip.advance(8);
        chip.write(19,decay);
        chip.write(18,1);
        chip.advance(4);
        assert(!chip.envelope3());
        chip.advance(1);
        assert(chip.envelope3()==(decay ? 0 : 1));
        if (decay) {
            chip.advance(32766);
            assert(!chip.envelope3());
            chip.advance(1);
            assert(chip.envelope3()==1);
        }
    }
    // Changing gate one clock after the rate match leaves the
    // increment in flight. Changing it on the match reverses it.
    for (unsigned extra:{0u,1u}) {
        Mos6581 pulse;
        pulse.write(18,1);
        pulse.advance(9*20+extra);
        assert(pulse.envelope3()==20);
        pulse.write(18,0);
        pulse.advance(4-extra);
        assert(pulse.envelope3()==(extra ? 21 : 19));
    }
    Mos6581 sid;
    sid.write(20,0x80);
    sid.write(18,0x11);
    advance(sid,40);
    assert(sid.envelope3()>0 && sid.envelope3()<128);
    advance(sid,72);
    assert(sid.envelope3()>=253);
    advance(sid,300);
    assert(sid.envelope3()==136);
    sid.write(18,0x10);
    advance(sid,1500);
    assert(!sid.envelope3());

    // Voice 2 reaches its MSB on clock 256. At that point voice 3
    // should restart its saw, or stop inverting its ring-modulated triangle.
    Mos6581 sync,freeRun,ring,triangle;
    for (auto chip:{&sync,&freeRun,&ring,&triangle}) {
        chip->write(11,8);
        chip->write(11,0);
        chip->write(18,8);
        chip->write(8,128);
        chip->write(15,64);
    }
    sync.write(18,0x22);
    freeRun.write(18,0x20);
    ring.write(18,0x14);
    triangle.write(18,0x10);
    for (int i=1;i<=20;++i) {
        for (auto chip:{&sync,&freeRun,&ring,&triangle}) chip->sample();
        if (i<=12) {
            assert(sync.oscillator3()==freeRun.oscillator3());
            assert(ring.oscillator3()==255-triangle.oscillator3());
        } else {
            assert(sync.oscillator3()+64==freeRun.oscillator3());
            assert(ring.oscillator3()==triangle.oscillator3());
        }
    }
    // VICE 3.9 reSID 6581. Start the voices six clocks apart.
    // Voice 2 crosses on its clock 250 ($8313) or 251 ($8311).
    for (int frequency:{0x8313,0x8311}) for (bool linked:{false,true}) {
        Mos6581 chain;
        chain.write(4,8);
        chain.write(1,128);
        chain.write(7,frequency&255);
        chain.write(8,frequency>>8);
        chain.write(15,32);
        chain.write(11,8);
        chain.write(18,8);
        chain.write(4,0x20);
        chain.advance(6);
        chain.write(11,linked ? 0x22 : 0x20);
        chain.advance(6);
        chain.write(18,0x22);
        chain.advance(278);
        assert(chain.oscillator3()==(linked ? 0x22 : 4));
    }
    // Release before the first attack step. Zero is unlocked and
    // wraps to FF, then continues to count down.
    Mos6581 flip;
    flip.write(19,0x77);
    flip.write(20,0x77);
    flip.advance(10);
    flip.write(18,1);
    flip.advance(6);
    flip.write(18,0);
    flip.advance(300);
    assert(flip.envelope3()==0);
    flip.advance(1);
    assert(flip.envelope3()==255);
    flip.advance(313);
    assert(flip.envelope3()==254);

    // A short TEST pulse preserves noise lockup. A long one restores it.
    Mos6581 noise;
    noise.write(18,8);
    noise.write(18,0xa0);
    noise.advance(8);
    noise.write(18,8);
    noise.advance(6);
    noise.write(18,0x80);
    assert(noise.oscillator3()!=255);
    noise.write(18,8);
    noise.advance(65536);
    noise.write(18,0x80);
    assert(noise.oscillator3()==254);
    // After a long TEST, each falling edge shifts in the complement
    // of bit 17. The first eight zeros reach output taps 0, 2 and 5.
    for (int expected:{254,252,252,252,248,248,248}) {
        noise.write(18,0x88);
        noise.advance(6);
        noise.write(18,0x80);
        assert(noise.oscillator3()==expected);
    }

    // Voice 3 off suppresses only the dry signal.
    assert(energy(0,64,0,0)>0);
    assert(energy(128,64,0,0)==0);
    assert(energy(128|16,64)==energy(16,64));
    // Pulse fundamental near 481 Hz, cutoff near 488 Hz.
    assert(energy(32,50,15)>10*energy(32,50));
    assert(energy(0,64)==0);
    assert(energy(16,200)>10*energy(16,8));
    assert(energy(64,8)>10*energy(64,200));
    assert(energy(32,50)>energy(32,8));
    // Measure only the pulse fundamental. In the state-variable
    // filter the HP/LP amplitude ratio approaches (f/fc)^2.
    for (int cutoff:{35,50,70}) {
        double hz=30+12000*std::pow(8.*cutoff/2047,2);
        double ratio=energy(64,cutoff,0,4,true)/energy(16,cutoff,0,4,true);
        assert(std::abs(ratio*std::pow(hz*2048/Mos6581::clockHz,2)-1)<0.03);
    }
    // Band-pass gain near cutoff should rise with resonance.
    double prior=0;
    for (int resonance=0;resonance<16;++resonance) {
        double gain=energy(32,50,resonance,4,true);
        assert(std::isfinite(gain) && gain>prior);
        prior=gain;
    }
    // Volume writes alone play samples, with no voice or filter active.
    // Each level must be distinct and evenly spaced once DC is blocked.
    double prior4=0;
    for (int level=1;level<16;++level) {
        Mos6581 digi;
        digi.write(24,level);
        double step=digi.sample();
        assert(step>prior4 && std::abs(step/level-digi.sample()/double(level))<5);
        if (level>1) assert(std::abs(step/level-prior4/(level-1))<2);
        prior4=step;
    }
    // A 1 kHz square played through the register keeps its pitch and
    // stays centered. Holding the volume returns the output to silence.
    Mos6581 square;
    int crossings=0,low=0,high=0,previous=0;
    for (int i=0;i<19200;++i) {
        if (i%24==0) square.write(24,i/24&1 ? 15 : 0);
        int value=square.sample();
        if (i<9600) continue;
        crossings+=previous<0 && value>=0;
        previous=value;
        low=std::min(low,value);
        high=std::max(high,value);
    }
    assert(std::abs(crossings-200)<=1 && high>8000 && low<-8000);
    assert(std::abs(high+low)<high/10);
    for (int i=0;i<9600;++i) square.sample();
    assert(square.sample()==0);
    puts("SID passed: ADSR, sync, ring modulation, filter routing and volume samples");
}
