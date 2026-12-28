// Optional VICE testbench. Only this build intercepts writes to $D7FF.
#define MONITOR
#define main monitor_main
#include "../ntv64.cxx"
#undef main

int testResult=-1;

static std::string screen(int row,int length) {
    std::string text;
    for (int i=0;i<length;++i) {
        auto ch=memory[1024+40*row+i]&127;
        text+=char(ch<32 ? ch+64 : ch);
    }
    return text;
}

int main(int argc,char **argv) {
    if (argc!=3) return 2;
    vic::capture=true;
    reset();
    if (!loadProgram(argv[1])) return 2;
    if (drive::rawDisk) typeText("LOAD\"*\",8,1\nRUN\n");
    audio.paceProgram=false;
    bool model=!strcmp(argv[2],"model");
    unsigned budget=model ? 1800000000u : unsigned(std::strtoul(argv[2],nullptr,10));
    unsigned cycles=0;
    bool pressed=false;
    uint64_t banks=0;
    while (cycles<budget && (model || testResult<0)) {
        if (model) {
            bool down=cycles>=1000000 && cycles<1250000;
            if (down!=pressed) {
                SDL_Event e{};
                e.type=down?SDL_KEYDOWN:SDL_KEYUP;
                e.key.keysym.sym=SDLK_RETURN;
                handle(e,nullptr);
                pressed=down;
            }
            banks|=uint64_t(1)<<cart::bank;
            if (cycles>1250000 && screen(12,5)=="DONE.") break;
        }
        unsigned n=cpu.emulate(2000);
        if (!n) break;
        cycles+=n;
        audio.finish(n,false,false);
    }
    if (model) {
        printf("EasyFlash bank mask %llx, %u cycles\n",(unsigned long long)banks,cycles);
        puts(screen(8,120).c_str());
        return screen(12,5)=="DONE." && (banks&~uint64_t(1)) ? 0:1;
    }
    if (testResult!=0)
        fprintf(stderr,"Result %d at PC $%04x after %u cycles\n",testResult,cpu.pc,cycles);
    return testResult<0 ? 2 : testResult!=0;
}
