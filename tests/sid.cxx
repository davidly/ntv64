#include "../sid.hxx"
#include <cassert>
#include <cstdio>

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
    advance(sid,2400);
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

int main() {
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
    puts("SID passed: ADSR, sync, ring modulation and filter routing");
}
