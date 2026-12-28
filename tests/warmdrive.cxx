// Exercise the monitor reset path during real KERNAL and DOS transfers.
#define main console_main
#include "../ntv64.cxx"
#undef main
#include <cassert>

static void ready(const char *text="") {
    typeText(text);
    for (int i=0;i<5000;++i) {
        runSlice();
        if (waiting) return;
    }
    assert(false && "BASIC did not return to READY");
}

static void interruptTransfer(bool save) {
    typeText(save ? "save \"partial\",8\n" : "load \"probe\",8\n");
    for (int i=0;i<100000;++i) {
        cpu.emulate(256);
        if (save ? drive::writing() && drive::writeHead && drive::output.size()>80
                 : memory[0x820]=='X' && memory[0x910]!='X') {
            auto head=drive::halftrack, pos=drive::position;
            auto sp=drive::processor.sp;
            auto marker=drive::ram[0x500];
            reset(true);
            assert(drive::halftrack==head && drive::position==pos);
            assert(drive::ram[0x500]==marker && drive::medium==&disk);
            assert(!drive::writing() && !drive::writeHead && drive::output.empty());
            assert(drive::processor.sp==uint8_t(sp-3));
            ready();
            return;
        }
    }
    assert(false && "missed transfer");
}

int main(int argc,char **argv) {
    assert(argc==2);
    reset();
    assert(loadProgram(argv[1],nullptr) && drive::enabled());
    ready();
    interruptTransfer(false);
    ready("load \"probe\",8\n");
    assert(memory[0x820]=='X' && memory[0x910]=='X');
    interruptTransfer(true);
    ready("load \"probe\",8\n");
    assert(memory[0x820]=='X' && memory[0x910]=='X');
    ready("save \"recovered\",8\n");
    ready("new\n");
    memory[0x820]=memory[0x910]=0;
    ready("load \"recovered\",8\n");
    assert(memory[0x820]=='X' && memory[0x910]=='X');
    puts("1541 interrupted LOAD and SAVE, warm reset and recovery passed");
}
