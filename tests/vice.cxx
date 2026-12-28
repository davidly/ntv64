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

// Run a PC64 drive PRG as a subroutine on the actual device 8 CPU.
// A JAM immediately after JSR is the return trap. Reject jams elsewhere,
// a damaged stack, or a missing result even if execution stops.
static int driveCpu(const char *path,unsigned budget) {
    drive::powerOn(dos1541Rom);
    drive::balance=7LL*machine::clockHz;
    drive::catchUp(); // Finish reset before installing the test program.
    std::ifstream in(path,std::ios::binary);
    if (in.get()!=0 || in.get()!=3) return 2;
    auto ram=drive::ram;
    in.read(reinterpret_cast<char*>(ram+0x300),sizeof(drive::ram)-0x300);
    if (!in.gcount() || in.peek()!=EOF) return 2;
    auto& chip=drive::processor;
    chip.pc=0x200;
    // Leave room above the caller. SHS uses $05ff for both its operand
    // and the last byte of its saved stack page.
    chip.sp=0xef;
    ram[0x200]=0x20; ram[0x201]=0; ram[0x202]=3; ram[0x203]=2;
    ram[0x14]=0x80;
    drive::running=true;
    unsigned cycles=0;
    while (!chip.jammed && cycles<budget) {
        auto ran=chip.emulate(50000);
        if (!ran) break;
        cycles+=unsigned(ran);
    }
    drive::running=false;
    if (chip.jammed && chip.pc==0x203 && chip.sp==0xef && ram[0x14]<128) return 0;
    fprintf(stderr,"Drive PC $%04x SP $%02x result $%02x detail $%02x after %u clocks\n",
            chip.pc,chip.sp,ram[0x14],ram[0x15],cycles);
    return chip.jammed ? 1 : 2;
}

int main(int argc,char **argv) {
    if (argc==4 && !strcmp(argv[3],"--drive-cpu"))
        return driveCpu(argv[1],unsigned(std::strtoul(argv[2],nullptr,10)));
    if (argc!=3 && argc!=4) return 2;
    vic::capture=true;
    reset();
    auto fileName=std::filesystem::path(argv[1]).filename().string();
    bool standalone=argc==4 && std::filesystem::path(argv[1]).extension()==".prg";
    if (standalone && !loadProgram(argv[3])) return 2;
    if (!loadProgram(argv[1])) return 2;
    bool writer=fileName=="writer.prg";
    std::vector<uint8_t> originalTrack;
    unsigned writeCycles=0;
    if (writer) {
        if (!standalone || !drive::enabled()) return 2;
        drive::insert(disk.rawImage(),nullptr);
        originalTrack=drive::tracks[18];
    }
    bool watchdog=fileName=="watchdog.prg";
    bool stream=fileName=="bitnax.d64";
    bool delay=fileName=="iec-bus-delay-auto.prg";
    unsigned changes=0;
    uint8_t previous=0;
    bool plot=false,poll=false,changed=false;
    if (drive::enabled() && !standalone) {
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
        if (writer && drive::writing() && drive::halftrack==36 &&
            (drive::mechanism.r[0]&4) && drive::mechanism.r[1]==0xd7)
            writeCycles+=n;
        if (watchdog && cycles>5000000 && memory[0x500]!=previous) {
            previous=memory[0x500];
            ++changes;
        }
    }
    if (model) {
        printf("EasyFlash bank mask %llx, %u cycles\n",(unsigned long long)banks,cycles);
        puts(screen(8,120).c_str());
        return screen(12,5)=="DONE." && (banks&~uint64_t(1)) ? 0:1;
    }
    // The uploaded writer bypasses DOS and emits $3000 bytes of $D7
    // followed by a marker. It loops forever on the C64 after upload.
    if (writer)
        return writeCycles>300000 && !drive::writing() && !drive::sensorOpen() &&
               !originalTrack.empty() && drive::tracks[18]==originalTrack ? 0 : 1;
    if (watchdog)
        return changes>100 && memory[0x400]==0x23 && (memory[0xd020]&15)==5 ? 0 : 1;
    if (stream) {
        // Bitnax increments $0798/9 per pass and records checksum errors
        // per file at $0770. A file currently loading is not green yet.
        unsigned passes=memory[0x798]+256*memory[0x799];
        if (passes<3 || passes>=0x2000) return 1;
        for (unsigned i=0;i<29;++i)
            if (memory[0x748+i]!=128+i || memory[0x770+i]) return 1;
        return 0;
    }
    if (delay && (testResult!=0 || (memory[0xd020]&15)!=5 ||
                  screen(10,40).find("OK       OK       OK       OK")==std::string::npos)) {
        fprintf(stderr,"IEC measurements: %s %s\n",screen(9,40).c_str(),screen(10,40).c_str());
        return 1;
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
