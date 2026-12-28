// Optional Krill v194 and Bitfire tests. The installer runs with KERNAL
// enabled. All subsequent requests must work without KERNAL fallback.
#define main console_main
#include "../ntv64.cxx"
#undef main
#include <cassert>

using Program=std::vector<uint8_t>;
static Program program(const char *path) {
    std::ifstream file(path,std::ios::binary);
    assert(file);
    Program b(std::istreambuf_iterator<char>(file),{});
    assert(b.size()>2);
    return b;
}

static void inject(const char *path,unsigned base) {
    auto b=program(path);
    assert(b[0]+256u*b[1]==base && b.size()-2<=65536-base);
    std::copy(b.begin()+2,b.end(),memory+base);
}

static void invoke(unsigned entry,const char *name,bool bitfire) {
    // X/Y point to a zero-terminated name. Park after JSR and SEI.
    strcpy(reinterpret_cast<char*>(memory+0x780),name);
    const uint8_t stub[]={0xa2,0x80,0xa0,7,0x20,uint8_t(entry),uint8_t(entry>>8),
                          0x78,0x4c,8,7};
    std::copy_n(stub,sizeof stub,memory+0x700);
    if (bitfire && *name) cpu.a=*name-'A'; // Bitfire uses a file index.
    cpu.pc=0x700;
    unsigned clocks=0;
    bool uploaded=false;
    while (cpu.pc!=0x708 && clocks<30000000) {
        auto n=cpu.emulate(1000);
        if (!n) break;
        clocks+=n;
        uploaded|=drive::processor.pc<2048;
    }
    if (cpu.pc!=0x708 || (!bitfire && cpu.fCarry) || !uploaded || drive::processor.jammed) {
        fprintf(stderr,"Loader %s failed at $%04x, A=$%02x, drive $%04x after %u clocks\n",
                *name?name:"installation",cpu.pc,cpu.a,drive::processor.pc,clocks);
        exit(1);
    }
}

int main(int argc,char **argv) {
    if (argc!=8) return 2;
    reset();
    if (!strcmp(argv[1],"make")) {
        std::ifstream f(argv[2],std::ios::binary);
        if (!disk.mountFile(f,argv[2])) return 2;
        for (int i=0;i<3;++i)
            if (disk.save(std::string(1,'A'+i),program(argv[5+i]))) return 2;
        return 0;
    }
    if (!loadProgram(argv[2]) || !drive::enabled()) return 2;
    bool bitfire=!strcmp(argv[1],"bitfire");
    for (int i=0;i<5000 && !waiting;++i) runSlice();
    if (!waiting) return 1;
    memory[0xba]=8;
    unsigned install=bitfire ? 0x1000 : 0x09c0;
    inject(argv[3],install);
    invoke(install,"",bitfire);
    if (!bitfire) inject(argv[4],0x0400);
    banking::latch=0x35;
    for (int i:{0,1,2,0}) {
        auto b=program(argv[5+i]);
        unsigned base=b[0]+256u*b[1];
        if (base<0x800 || base>=0xd000 || b.size()-2>0xd000-base) return 2;
        for (size_t j=2;j<b.size();++j) banking::ram(base+j-2)=uint8_t(~b[j]);
        invoke(bitfire ? 0xf022 : 0x0400,std::string(1,'A'+i).c_str(),bitfire);
        for (size_t j=2;j<b.size();++j) {
            if (banking::ram(base+j-2)==b[j]) continue;
            fprintf(stderr,"Loader file %c mismatch at $%04x\n",'A'+i,unsigned(base+j-2));
            return 1;
        }
    }
    printf("%s %s %s passed A, B, C and repeat A\n",
           bitfire?"Bitfire":"Krill v194",vic::ntsc?"NTSC":"PAL",drive::rawDisk?"G64":"D64");
}
