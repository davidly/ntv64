#define main monitor_main
#include "../ntv64.cxx"
#undef main
#include <cassert>
// Exercise the SDL callback deterministically, without a live device.
struct AudioProbe {
    static void run() {
        Audio a;
        uint64_t cycles=0,us=0;
        for (unsigned i=0;i<5000000;++i) {
            unsigned n=4000+i%7;
            cycles+=n;
            us+=a.duration(n).count();
        }
        assert(us==cycles*1000000/Mos6581::clockHz);
        int16_t samples[256];
        a.sid.write(15,32);
        a.sid.write(18,32);
        auto phase=a.sid.oscillator3();
        for (unsigned i=0;i<20000;++i) {
            unsigned fill=i%2 ? 256 : 193;
            for (unsigned j=0;j<fill;++j)
                a.buffer[(a.head+j)%a.capacity]=int16_t(j+1);
            a.count=fill;
            Audio::play(&a,reinterpret_cast<Uint8*>(samples),sizeof samples);
            for (unsigned j=0;j<fill;++j) assert(samples[j]==int(j+1));
            assert(a.count==0 && a.head<a.capacity && a.sid.oscillator3()==phase);
        }
        a.warp(true);
        Audio::play(&a,reinterpret_cast<Uint8*>(samples),sizeof samples);
        for (auto sample:samples) assert(sample==0);
        puts("Audio pacing, queue wrap, underrun isolation and warp silence passed");
    }
    static unsigned fraction() {return audio.remainder;}
};

int main(int argc,char **argv) {
    // CI runs a short probe. The opt-in runner passes a larger limit.
    if (argc>2) return 2;
    auto limit=argc==2 ? std::strtoull(argv[1],nullptr,10) : 1000000ULL;
    SDL_setenv("NTV64_MUTE","1",1);
    if (!limit || limit>1000000000000ULL) return 2;
    AudioProbe::run();
    reset();
    const uint64_t hz=vic::ntsc ? 1022727 : 985248;
    // Both CPUs execute an uninterrupted three-clock JMP $0200.
    static uint8_t firmware[16384]{};
    firmware[0x3ffd]=2; // Reset vector $0200.
    drive::powerOn(firmware);
    cpu.pc=0x200;
    cpu.fInterruptDisable=true;
    for (auto ram:{&memory[0],&drive::ram[0]}) {
        ram[0x200]=0x4c;
        ram[0x201]=0;
        ram[0x202]=2;
    }
    auto& timer=cia::chips[0].timers[0];
    timer.control=1;
    timer.count=timer.latch=65535;
    timer.stages=3;
    audio.write(18,8,0);
    audio.write(14,0x35,0);
    audio.write(15,0x17,0);
    audio.write(18,32,0);
    uint64_t clocks=0;
    for (unsigned i=0;clocks<limit;++i) {
        unsigned n=unsigned(cpu.emulate(uint16_t(1000+(i*137)%14000)));
        assert(n>0);
        audio.finish(n,false,false);
        clocks+=n;
        assert(cpu.pc==0x200 && drive::processor.pc==0x200 && !cpu.jammed && !drive::processor.jammed);
        assert(vic::phase==(clocks+7)%(vic::ntsc ? 17095 : 19656));
        assert(cia::mainsPhase==(clocks+7)*(vic::ntsc ? 60 : 50)%hz);
        // Timer A reloads immediately on zero and holds for one clock.
        unsigned phase=unsigned(clocks%65536);
        assert(timer.count==(phase==65535 ? 65535 : 65535-phase));
        assert(AudioProbe::fraction()==clocks*Mos6581::sampleHz%hz);
        assert(memory[0xd41b]==uint8_t((clocks*0x1735)>>16));
        // The drive only begins a JMP when all three cycles are due.
        uint64_t driveClocks=7+((clocks*1000000/hz-7)/3)*3;
        assert(drive::balance==int64_t(clocks*1000000)-int64_t(driveClocks*hz));
        assert(drive::serial.timer[1]==uint16_t(0-driveClocks));
        if (i && i%50000==0) {
            printf("%llu clocks\n", (unsigned long long)clocks);
            fflush(stdout);
        }
    }
    printf("%s CPU, CIA, SID, VIC-II and drive clocks passed at %llu cycles\n",vic::ntsc ? "NTSC" : "PAL", (unsigned long long)clocks);
}
