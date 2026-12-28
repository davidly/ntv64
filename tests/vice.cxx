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
    if (argc!=3 && argc!=4) return 2;
    vic::capture=true;
    reset();
    if (!loadProgram(argv[1])) return 2;
    bool plot=false,poll=false,changed=false;
    if (drive::enabled()) {
        std::string entry=argc==4 ? argv[3] : "*";
        // RPM3 writes a marker on unformatted track 36. Give the
        // read-only G64 fixture a disposable outer track for this test.
        if (drive::rawDisk && entry.find("RPM3")==0) drive::scratchEnabled=true;
        poll=entry=="POLLWP";
        plot=entry.find("PLOT")!=std::string::npos;
        typeText("LOAD\""+entry+"\",8,1\nRUN\n");
    }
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
        if (poll && !changed && cycles>=8000000) {
            // The uploaded polling loop leaves the motor on. Exercise
            // the drive directly without the GUI's motor-stop guard.
            std::ifstream file(std::filesystem::path(argv[1]).parent_path()/"disk2.d64",std::ios::binary);
            if (!disk.mount(file)) return 2;
            drive::insert(disk.rawImage(),&disk);
            drive::diskChanged();
            changed=true;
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
    if (poll) {
        std::string states;
        for (int row=0;row<25;++row) {
            auto line=screen(row,40);
            if (line.find("WRITE-PROTECT IS ON")!=std::string::npos) states+='1';
            if (line.find("WRITE-PROTECT IS OFF")!=std::string::npos) states+='0';
        }
        if (states=="01010") return 0;
        fprintf(stderr,"Write protect sensor states %s\n",states.c_str());
        return 1;
    }
    if (plot) {
        // Plotters run indefinitely. After calibration each revolution
        // draws one point near the center of the 320x200 bitmap.
        unsigned rows=0;
        for (int y=0;y<200;++y) {
            auto row=memory+0x2000+(y/8)*320+y%8;
            if (row[19*8] || row[20*8]) ++rows;
        }
        if (rows>=12 && (memory[0xd011]&32)) return 0;
        fprintf(stderr,"Only %u centered RPM samples\n",rows);
        return 1;
    }
    if (testResult!=0)
        fprintf(stderr,"Result %d at PC $%04x after %u cycles\n",testResult,cpu.pc,cycles);
    return testResult<0 ? 2 : testResult!=0;
}
