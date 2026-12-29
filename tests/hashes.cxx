// Play one game headlessly with scripted input. Hash every video frame,
// the RAM and I/O registers after it, and the sound filter's output.
#include <cstdio>
#define main monitor_main
#include "../ntv64.cxx"
#undef main
#include <ctime>

struct AudioProbe {
    // Sampling a copy leaves the game's own filter state alone.
    static int16_t level(const Audio& a) {
        Mos6581 chip=a.sid;
        return chip.output();
    }
};

struct Hash {
    uint64_t value=1469598103934665603ull;
    void word(uint64_t n) {
        value=(value^n)*1099511628211ull;
        value^=value>>29;
    }
    void bytes(const uint8_t *p,size_t n) {
        for (size_t i=0;i+8<=n;i+=8) {
            uint64_t part=0;
            for (int j=7;j>=0;--j) part=part<<8|p[i+j];
            word(part);
        }
    }
};

int main(int argc,char **argv) {
    if (argc!=3 && argc!=4) return 2;
    unsigned wanted=unsigned(std::strtoul(argv[1],nullptr,10));
    vic::capture=true;
    reset();
    audio.outputEnabled=false; // reset() restores the default
    if (!loadProgram(argv[2],argc==4 ? argv[3] : nullptr)) return 1;
    audio.paceProgram=false;
    Hash video,ram,sound;
    uint64_t clocks=0;
    double seconds=0;
    unsigned frames=0;
    auto last=vic::frames;
    const char *state="ok";
    while (frames<wanted) {
        // Fire, right and left on both ports, four seconds per round.
        unsigned step=frames%200;
        joystick[0]=joystick[1]=step>=60 && step<70 ? 16 :
            step>=100 && step<130 ? 8 : step>=140 && step<170 ? 4 : 0;
        checkInput=true;
        auto start=std::clock();
        unsigned cycles=cpu.emulate(4000);
        waiting=cpu.pc==0xe5cd && pauseEditor() && banking::kernal() && !memory[0xc6] && keys.empty();
        audio.finish(cycles,false,false);
        seconds+=double(std::clock()-start)/CLOCKS_PER_SEC;
        clocks+=cycles;
        if (cpu.jammed) { state="jam"; break; }
        if (!cycles) {
            // The clock stops at READY. There is nothing more to observe.
            if (waiting && keys.empty()) { state="ready"; break; }
            continue;
        }
        if (vic::frames==last) continue;
        last=vic::frames;
        ++frames;
        // Collisions up to the beam may not have been drawn yet.
        vic::nextLine=vic::lineCycles-vic::phase%vic::lineCycles;
        vic::beforeAccess(0);
        video.bytes(vic::picture().data(),vic::picture().size());
        video.bytes(vic::completed().data(),vic::completed().size());
        ram.bytes(memory,65536);
        ram.bytes(vic::hiddenRAM.data(),vic::hiddenRAM.size());
        sound.word(uint16_t(AudioProbe::level(audio)));
    }
    printf("%016llx %016llx %016llx %s %u %llu %.1f\n",(unsigned long long)video.value,
           (unsigned long long)ram.value,(unsigned long long)sound.value,state,frames,
           (unsigned long long)clocks,seconds>0 ? clocks/seconds/1e6 : 0.);
}
