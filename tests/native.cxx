// Exercise the native compilers, KERNAL and 1541 ROM in ntv64.
#define main ntv64_main
#include "../ntv64.cxx"
#undef main

static void fail(const char *why) {
    fprintf(stderr,"%s at $%04X\n",why,cpu.pc);
    exit(1);
}

static std::string screen() {
    std::string text;
    for (int i=0;i<1000;++i) {
        int c=memory[0x400+i]&127;
        text+=char(c<32 ? c+64 : c);
        if (i%40==39) text+='\n';
    }
    return text;
}

static void add(const std::string& name,const std::filesystem::path& path,int type) {
    std::ifstream input(path,std::ios::binary);
    std::vector<uint8_t> data((std::istreambuf_iterator<char>(input)),{});
    if (data.empty() || disk.save(name,data,type)) fail(name.c_str());
}

static void compile(const char *files,const std::string& name) {
    std::ifstream blank("work.d64",std::ios::binary);
    if (!disk.mountFile(blank,"work.d64")) fail("blank disk");
    std::filesystem::path dir(files);
    add("CC64",dir/"cc64",2);
    for (char ext : std::string("hio"))
        add(std::string("RT-C64-08-9F.")+char(toupper(ext)),dir/("rt-c64-08-9f."+std::string(1,ext)),ext=='h'?1:2);
    add(name+".C","source.seq",1);
    if (!loadProgram("work.d64","CC64") || !drive::enabled()) fail("cc64 boot");
    audio.paceProgram=false;
    for (int i=0;i<1000;++i) runSlice();
    // VolksForth consumes the keyboard buffer directly, bypassing GETIN.
    typeText("CC "+name+".C\n");
    unsigned long long cycles=0;
    for (int i=0;i<40000;++i) {
        if (!memory[0xc6] && !keys.empty()) {
            memory[0x277]=keys.front();
            keys.pop_front();
            memory[0xc6]=1;
        }
        cycles+=cpu.emulate(16000);
        if (i%4==0 && keys.empty()) {
            auto s=screen();
            if (s.find("DONE")!=s.npos && s.find(" OK ")!=s.npos) {
                fprintf(stderr,"cycles %llu\n",cycles);
                return;
            }
            if (s.find("FATAL ERROR")!=s.npos) break;
        }
    }
    fprintf(stderr,"%s",screen().c_str());
    fail("compile");
}

static unsigned long long untilReady() {
    unsigned long long cycles=0;
    do {
        cycles+=cpu.emulate(16000);
        if (cycles>4000000000ULL || cpu.jammed) fail("timeout");
    } while (cpu.pc!=0xe5cd || !banking::kernal() || memory[0xc6] || !keys.empty());
    return cycles;
}

// First build the packed Forth system from the ACME kernel and its
// modules. Subsequent invocations add one source file to a private copy.
static void forth(const std::string& name) {
    std::ifstream image("work.d64",std::ios::binary);
    if (!disk.mountFile(image,"work.d64")) fail("work disk");
    bool bootstrap=name.empty();
    if (bootstrap) {
        add("KERNEL","kernel.prg",2);
        for (std::string module : {"accept","asm","base","debug","doloop","labels",
                                  "ls","open","require","sys","turnkey","v","wordlist"}) {
            auto path=module+".prg";
            for (char& c:module) c=char(toupper(c));
            add(module,path,2);
        }
    } else add("SRC","src.prg",2);
    if (!loadProgram("work.d64",bootstrap ? "KERNEL" : "DUREXFORTH") ||
        !drive::enabled()) fail("Forth boot");
    auto cycles=untilReady();
    if (!bootstrap) {
        typeText("include src\n' main start !\ninclude turnkey\nsave-pack "+name+"\n");
        cycles=untilReady();
    }
    fprintf(stderr,"cycles %llu\n",cycles);
}

// TMP uses its own line editor. Send PETSCII through the keyboard
// buffer, including the back-arrow prefix ($5f) for editor commands.
static void turbo(const std::string& action,const std::string& name) {
    if (!loadProgram("work.d64") || !drive::enabled()) fail("TMP disk");
    typeText("load\"tmp *\",8,1\nsys32768\n");
    unsigned long long cycles=0;
    auto tick=[&]() {
        cycles+=cpu.emulate(16000);
        if (cpu.jammed) fail("TMP halted");
    };
    auto waitFor=[&](const char *message) {
        for (int i=0;i<16000;++i) {
            tick();
            if (i%8==0 && screen().find(message)!=std::string::npos) return;
        }
        fprintf(stderr,"%s",screen().c_str());
        fail(message);
    };
    auto enter=[&](const std::string& text) {
        for (unsigned char c:text) {
            for (int i=0;memory[0xc6];++i) {
                if (i==200) fail("TMP keyboard");
                tick();
            }
            memory[0x277]=c=='\n' ? 13 : toupper(c);
            memory[0xc6]=1;
            tick();
            tick();
        }
    };
    waitFor("TURBO MACRO PRO V1.2");
    if (action=="edit") {
        std::ifstream input("source.asm");
        std::string line;
        while (std::getline(input,line)) enter(line+"\n");
        enter("_s");
        waitFor("SAVE FILE:");
        enter("src\n");
        waitFor("00, OK,00,00");
    } else {
        enter("_lsrc\n");
        waitFor("00, OK,00,00");
        // DOS status appears before the editor finishes redrawing.
        // Keys sent during redraw can be discarded by the editor.
        for (int i=0;i<32;++i) tick();
        cycles=0;
        enter("_5");
        waitFor("OBJECT FILE:");
        enter(name+"\n");
        waitFor("PRESS ANY KEY");
        auto s=screen();
        if (s.find("ERRORS: 0")==s.npos || s.find("END OF PASS 2: $0801")==s.npos) {
            fprintf(stderr,"%s",s.c_str());
            fail("TMP assembly");
        }
    }
    fprintf(stderr,"cycles %llu\n",cycles);
}

int main(int argc,char **argv) {
    reset();
    if (argc==4 && std::string(argv[1])=="turbo") turbo(argv[2],argv[3]);
    else if (argc==4 && std::string(argv[1])=="compile") compile(argv[2],argv[3]);
    else if ((argc==2 || argc==3) && std::string(argv[1])=="forth")
        forth(argc==2 ? "" : argv[2]);
    else {
        if (argc<2 || argc>3 || !loadProgram(argv[1],argc==3 ? argv[2] : nullptr)) fail("load");
        if (keys.size()<4 || std::string(keys.end()-4,keys.end())!="RUN\r") fail("missing RUN");
        // Finish entering the listing before timing RUN through READY.
        keys.resize(keys.size()-4);
        untilReady();
        typeText("RUN\n");
        auto cycles=untilReady();
        fprintf(stderr,"cycles %llu\n",cycles);
    }
}
