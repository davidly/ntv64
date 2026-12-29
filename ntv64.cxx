#include <algorithm>
// Commodore 64 BASIC host for David Lee's ntvao MOS 6502.
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <deque>
#include <vector>
#include <string>
#include <fstream>
#include <csignal>
#include <cctype>
#ifndef _WIN32
#include <poll.h>
#include <unistd.h>
#endif
#include <chrono>
#include <djl_os.hxx>
#include <djltrace.hxx>
#include "banking.hxx"
#include "roms.hxx"
#include "audio.hxx"

#include "timers.hxx"
#include "d64.hxx"
#include "drive.hxx"
#include "video-choice.hxx"
static D64 disk;
#ifdef MONITOR
// Motor activity alone cannot distinguish boot from streaming during play.
// Recognize the GEOS 64 stack loader and accelerate only its first motor run.
struct Warp {
    bool held=false,boot=false,spinning=false;
    void arm(const std::vector<uint8_t>& bytes) {
        const char *setting=std::getenv("NTV64_AUTOWARP");
        boot=drive::enabled() && (!setting || strcmp(setting,"0")) &&
             bytes.size()==248 && bytes[0]==0x10 && bytes[1]==1 &&
             !memcmp(bytes.data()+9,"GEOS",4);
        spinning=false;
    }
    void update() {
        if (boot) {
            bool motor=drive::mechanism.r[0]&4;
            if ((spinning && !motor) || drive::writing() || vic::frames>=6000)
                boot=false;
            spinning=motor;
        }
        audio.warp(held || boot);
    }
};
static Warp warp;
#endif
// One-shot input for stack autostart PRGs loaded through the ROM.
static std::vector<uint8_t> pendingLoad;
const uint8_t *characterROM=chargenRom;
#include "keyboard.hxx"
static void clearControls() {
    joystick[0]=joystick[1]=0;
    memset(matrix,0,sizeof matrix);
}
static bool joystickMode=false;
static bool diskProgram=false,diskJoystick=false;

CDJLTrace tracer;
static std::deque<uint8_t> keys;
static bool waiting;
static bool stopRequested;
static volatile std::sig_atomic_t interrupt;
static bool checkInput;

static void typeText(const std::string& text);

#ifndef MONITOR
// Terminal input stays line-buffered. GETIN can consume a pending line
// without blocking a program that polls GET in a loop.
static bool readLine() {
    std::string line;
    char c=0;
#ifdef _WIN32
    while (_read(0,&c,1)==1) {
#else
    while (read(STDIN_FILENO,&c,1)==1) {
#endif
        if (c=='\n') break;
        if (c!='\r') line+=c;
    }
    if (line.empty() && c!='\n') return false;
    typeText(line+"\n");
    return true;
}
#endif

void mos6502_hard_exit(const char *message,uint8_t op) {
    fprintf(stderr,"PC $%04X: ",cpu.pc);
    fprintf(stderr,message,op);
    exit(1);
}

static std::string diskName() {
    unsigned ptr=memory[0xbb]+256*memory[0xbc];
    std::string filename;
    for (unsigned i=0;i<memory[0xb7];++i) {
        uint8_t c=banking::peek(uint16_t(ptr+i));
        filename+=char(c>=0xc1 && c<=0xda ? c-128 : c);
    }
    return filename;
}

struct DiskFile {
    int number=-1;
    std::string outputName;
    unsigned type=0;
    bool failed=false;
    std::vector<uint8_t> bytes;
    size_t position=0;
};
static DiskFile channels[10];
static std::string driveStatus="00, OK,00,00\r";
static void writeStatus(int result) {
    driveStatus=!result ? "00, OK,00,00\r" : result==2 ? "63, FILE EXISTS,00,00\r" :
                result==8 ? "33, SYNTAX ERROR,00,00\r" : "25, WRITE ERROR,00,00\r";
}

// Secondary address 15: read drive status or scratch one named file.
// Never expand patterns into a set of files to delete.
static void commandChannel(DiskFile& file,const std::string& command) {
    if (!command.empty()) {
        auto colon=command.find(':');
        auto op=command.substr(0,colon);
        if (colon!=std::string::npos && (op=="S" || op=="S0")) {
            int status=disk.scratch(command.substr(colon+1));
            if (!status || status==4)
                driveStatus=status ? "01, FILES SCRATCHED,00,00\r" : "01, FILES SCRATCHED,01,00\r";
            else writeStatus(status);
        } else driveStatus="30, SYNTAX ERROR,00,00\r";
    }
    file.type=15;
}
static DiskFile *selected=nullptr,*output=nullptr;

static void clearFiles() {
    selected=output=nullptr;
    for (auto& file:channels) file={};
}

// Use the revision 3 KERNAL logical file tables so non-disk channels can
// still use the ROM. Channel reads include the PRG's two address bytes.
bool diskChannel(uint16_t pc) {
    if (!disk.mounted()) return false;
    auto done=[](uint8_t value,bool error=false) {
        cpu.a=value;
        cpu.fZero=!value;
        cpu.fNegative=value&128;
        cpu.fCarry=error;
        return true;
    };
    auto& count=memory[0x98];
    if (pc==0xf1ca) {
        if (!output || memory[0x9a]!=8) return false;
        if (output->bytes.size()>=664*254) {
            output->failed=true;
            memory[0x90]=0x80;
            return done(5,true);
        }
        output->bytes.push_back(cpu.a);
        return done(cpu.a);
    }
    if (pc==0xf32f || pc==0xf333) {
        if (output) memory[0x9a]=3;
        if (selected) memory[0x99]=0;
        selected=output=nullptr;
        if (pc==0xf32f) clearFiles();
        return false;
    }
    if (pc==0xf157 || pc==0xf13e) {
        if (!selected || memory[0x99]!=8) return false;
        if (selected->type==15 && !selected->position)
            selected->bytes.assign(driveStatus.begin(),driveStatus.end());
        if (selected->position>=selected->bytes.size()) {
            memory[0x90]=0x40;
            return done(0);
        }
        auto c=selected->bytes[selected->position++];
        if (selected->type==15 && c==13) {
            writeStatus(0);
            selected->position=0;
            memory[0x90]=0x40;
            return done(c);
        }
        memory[0x90]=selected->position==selected->bytes.size() ? 0x40 : 0;
        return done(c);
    }
    bool open=pc==0xf34a;
    int number=open ? memory[0xb8] : pc==0xf291 ? cpu.a : cpu.x;
    if (count>10) return done(1,true);
    int slot=0;
    while (slot<count && memory[0x259+slot]!=number) ++slot;
    if (open) {
        if (memory[0xba]!=8) return false;
        memory[0x90]=0;
        if (slot<count) return done(2,true);
        if (count==10) return done(1,true);
        auto name=diskName();
        unsigned type=0;
        bool writing=memory[0xb9]==1;
        bool command=memory[0xb9]==15;
        while (!command && name.size()>=2 && name[name.size()-2]==',') {
            switch (name.back()) {
            case 'P': type=2; break;
            case 'S': type=1; break;
            case 'W': writing=true; break;
            case 'R': writing=false; break;
            default: return done(7,true);
            }
            name.resize(name.size()-2);
        }
        if (!command && (name.empty() || name.find(',')!=std::string::npos)) return done(8,true);
        for (auto& file:channels) if (file.number<0) {
            if (command) commandChannel(file,name);
            else if (writing) {
                file.outputName=name;
                file.type=type ? type : memory[0xb9]==1 ? 2 : 1;
                file.bytes.clear();
            } else {
                int error=disk.load(name,file.bytes,type);
                if (error) return done(error,true);
            }
            file.number=number;
            file.position=0;
            memory[0x259+slot]=number;
            memory[0x263+slot]=8;
            memory[0x26d+slot]=memory[0xb9]|0x60;
            ++count;
            return done(0);
        }
        return done(1,true);
    }
    if (slot==count || memory[0x263+slot]!=8) return false;
    for (auto& file:channels) if (file.number==number) {
        if (pc==0xf250 || pc==0xf20e) {
            bool writing=pc==0xf250;
            if (writing!=!file.outputName.empty()) return done(writing ? 7 : 6,true);
            if (writing) output=&file;
            else selected=&file;
            memory[writing ? 0x9a : 0x99]=memory[0xba]=8;
            memory[0xb8]=number;
            memory[0xb9]=memory[0x26d+slot];
            memory[0x90]=0;
            return done(8);
        }
        if (pc==0xf291) {
            if (selected==&file) { selected=nullptr; memory[0x99]=0; }
            if (output==&file) { output=nullptr; memory[0x9a]=3; }
            int status=file.failed ? 5 : 0;
            if (!status && !file.outputName.empty())
                status=disk.save(file.outputName,file.bytes,file.type);
            if (!file.outputName.empty()) writeStatus(status);
            file={};
            --count;
            for (int base:{0x259,0x263,0x26d}) memory[base+slot]=memory[base+count];
            if (status) memory[0x90]=0x80;
            return done(status,status!=0);
        }
    }
    return false;
}

// Resolve the file after the KERNAL SEARCHING message, before LOADING.
int prepareDiskLoad() {
    if (memory[0xba]!=8) return 5;
    auto filename=diskName();
    if (!pendingLoad.empty() && filename=="*") return 0;
    if (!disk.mounted()) return 5;
    int status=disk.load(filename,pendingLoad);
    if (status) pendingLoad.clear();
    if (status==4) driveStatus="62, FILE NOT FOUND,00,00\r";
    else if (!status) writeStatus(0);
    return status;
}

// Emulate the KERNAL LOAD/VERIFY result without emulating the IEC bus.
void diskTransfer(bool save) {
    auto error=[](int code) {
        cpu.fCarry=true;
        cpu.a=code;
        memory[0x90]=code==5 ? 0x80 : 0;
    };
    if (save && (memory[0xba]!=8 || !disk.mounted())) return error(5);
    if (save) {
        unsigned begin=memory[0xc1]+256*memory[0xc2];
        unsigned end=memory[0xae]+256*memory[0xaf];
        if (end<begin) return error(5);
        std::vector<uint8_t> data{memory[0xc1],memory[0xc2]};
        for (unsigned i=begin;i<end;++i) data.push_back(banking::ram(i));
        int result=disk.save(diskName(),data);
        writeStatus(result);
        if (result) {
            fprintf(stderr,"D64 SAVE failed (KERNAL error %d)\n",result);
            return error(result);
        }
        memory[0x90]=cpu.a=0;
        cpu.fCarry=false;
        return;
    }
    auto filename=diskName();
    std::vector<uint8_t> bytes;
    if (pendingLoad.size()<2) return error(4);
    bytes.swap(pendingLoad);
    unsigned base=memory[0xb9] ? bytes[0]+256*bytes[1] : cpu.x+256*cpu.y;
    if (bytes.size()-2>65536-base) return error(4);
    bool verify=cpu.a!=0;
    uint8_t st=0;
    unsigned end=base;
    for (size_t i=2;i<bytes.size();++i,++end) {
        auto& ram=banking::ram(end);
        // The ROM stores through the CPU, so color RAM loads take effect.
        // Keep the byte in RAM too for programs loaded beneath the I/O area.
        if (!verify && (end&0xfc00)==0xd800 && banking::io()) memory[end]=bytes[i]&15;
        if (!verify) ram=bytes[i];
        else if (ram!=bytes[i]) st=16;
    }
    // Revision 3 BASIC calls LOAD from $E175 and uses X/Y as its new
    // variable pointer. A SYS payload can extend beyond BASIC memory.
    // Keep the true transfer end for machine-code callers and $AE/$AF.
    bool basic=memory[0x100+uint8_t(cpu.sp+1)]==0x77 &&
               memory[0x100+uint8_t(cpu.sp+2)]==0xe1 && memory[0x7b]==2;
    memory[0x90]=st;
    memory[0xae]=cpu.x=end&255;
    memory[0xaf]=cpu.y=end>>8;
    if (basic && !verify) {
        diskProgram=filename[0]!='$';
        bool atBasic=base==0x801 || (base==0x800 && end>0x800 && !memory[0x800]);
        diskJoystick=base==0xc000 || (atBasic && end>0x805 && memory[0x805]==0x9e);
        if (end>0xa000) {
            unsigned top=memory[0x2b]+256*memory[0x2c];
            if (base==top || (atBasic && top==0x801)) {
                unsigned next=memory[top]+256*memory[top+1];
                if (next>top && next<0x9ffe) top=next;
            }
            cpu.x=(top+2)&255;
            cpu.y=(top+2)>>8;
        }
    }
    cpu.fCarry=false;
    cpu.a=0;
}

// Rev 3 KERNAL. Observe CHROUT and feed the editor/GETIN one key at
// a time. Let the ROM handle echo, cursor movement, quoting and scrolling.
static bool pauseEditor() {
#ifdef MONITOR
    // A SYS routine can install a raster handler and return to READY.
    return !vic::rasterEnabled();
#else
    return true;
#endif
}

bool c64_service(uint16_t pc) {
    if (pc==0xa871 || pc==0xe12a) {
#ifdef MONITOR
        if (diskProgram) {
            audio.paceProgram=true;
            joystickMode=diskJoystick;
        }
#endif
        return false;
    }
    if (pc==0xf6ef) {
        // STOP has loaded $91 and is about to compare it with $7F.
        if (stopRequested) { cpu.a=0x7f; stopRequested=false; }
    } else if (pc==0xf1ca) {
#ifndef MONITOR
        if (memory[0x9a]==3) {
            unsigned c=cpu.a;
            if (c==13) putchar('\n');
            else if (c==29) putchar(' ');
            else if (c>=32 && c<=126) putchar(c);
            else if (c>=193 && c<=218) putchar(c-128);
        }
#endif
    } else if (!memory[0xc6]) {
#ifndef MONITOR
        if (pc==0xf13e && keys.empty() && checkInput) {
            checkInput=false;
#ifdef _WIN32
            // _kbhit only observes the console, even with redirected stdin.
            if (_isatty(0)) {
                if (_kbhit()) keys.push_back(std::toupper(_getch()));
            } else {
                auto input=reinterpret_cast<HANDLE>(_get_osfhandle(0));
                DWORD available=0;
                if (GetFileType(input)==FILE_TYPE_DISK ||
                    (PeekNamedPipe(input,nullptr,0,nullptr,&available,nullptr) && available))
                    readLine();
            }
#else
            pollfd fd{STDIN_FILENO,POLLIN,0};
            if (poll(&fd,1,0)>0 && (fd.revents&POLLIN)) readLine();
#endif
        }
#endif
        if (!keys.empty()) {
            memory[0x277]=keys.front();
            keys.pop_front();
            memory[0xc6]=1;
        } else if (pc==0xe5cd) return pauseEditor();
    }
    return false;
}

static void reset(bool warmDrive=false) {
    audio.reset();
#ifdef MONITOR
    warp={};
#endif
    pendingLoad.clear();
    writeStatus(0);
    clearFiles();
    memset(memory,0,65536);
    memcpy(memory+0xa000,basicRom,sizeof basicRom);
    memcpy(memory+0xe000,kernalRom,sizeof kernalRom);
    memory[0x91]=255;
    memory[0xdc01]=255; // no physical keys held during ROM keyboard scan
    memory[0xd419]=memory[0xd41a]=255; // no paddles or second fire button
    cia::mainsPhase=0;
    const char *cable=std::getenv("NTV64_CIA_CABLE");
    cia::serialCable=cable && !strcmp(cable,"1");
    for (auto& chip:cia::chips) chip={};
    const char *ciaModel=std::getenv("NTV64_CIA");
    cia::original=ciaModel && !strcmp(ciaModel,"6526");
    const char *model=videoChoice::model();
    vic::setTiming(model && (!strcmp(model,"6567R8") || !strcmp(model,"6567")));
    vic::mos8565=model && !strcmp(model,"8565");
    vic::mos6569r1=model && !strcmp(model,"6569R1");
    vic::pen={};
    vic::phase=0;
    vic::rasterReady=0;
    vic::collisionReady[0]=vic::collisionReady[1]=0;
    vic::frameStartPending=false;
    vic::displayLatched=false;
    vic::dma={};
    vic::pipe={};
    vic::hiddenRAM.fill(0);
    vic::drawing=vic::column=0;
    vic::frames=0;
    for (auto& bg:vic::pictures) bg.fill(0);
    for (auto& layer:vic::layers) layer.fill(0);
    clearControls();
    joystickMode=diskProgram=diskJoystick=false;
    cpu={};
    banking::direction=banking::latch=0;
    banking::floating=banking::sidBus=0;
    cart::reset();
    const char *expansion=std::getenv("NTV64_REU");
    reu::reset(cart::mode==cart::Off && expansion && !strcmp(expansion,"512"));
    if (cart::mode!=cart::Off) {
        joystickMode=true;
#ifdef MONITOR
        audio.paceProgram=true;
#endif
    }
    if (warmDrive && drive::enabled()) drive::warmReset();
    else if (drive::rawDisk) drive::powerOn(dos1541Rom);
    else if (drive::enabled()) drive::mount(disk.rawImage(),dos1541Rom,&disk);
    cpu.power_on();
    keys.clear();
    waiting=stopRequested=false;
}

static void runSlice() {
#ifdef MONITOR
    warp.update();
#endif
    if (interrupt) {
        interrupt=0;
        keys.clear();
        stopRequested=!waiting;
    }
    checkInput=true;
    unsigned cycles=cpu.emulate(audio.slice());
    waiting=cpu.pc==0xe5cd && pauseEditor() && banking::kernal() && !memory[0xc6] && keys.empty();
    audio.finish(cycles,waiting);
}

static void typeText(const std::string& text) {
    bool cr=false;
    for (unsigned char c:text) {
        if (cr && c=='\n') {cr=false; continue;}
        cr=c=='\r';
        if (c=='\n' || c=='\r') keys.push_back(13);
        else if (c>=32 && c<=126) keys.push_back(c>='a' && c<='z' ? c-32 : c);
    }
}

// Standard tokenized C64 BASIC PRG, with absolute next-line pointers.
// Validate the entire chain before touching RAM. No disk drive is required.
static bool installBasic(const std::vector<uint8_t>& bytes) {
    constexpr size_t base=0x0801;
    // Some assemblers include BASIC's preceding zero at $0800.
    if (bytes.size()<4 || bytes[1]!=8) return false;
    bool padded=bytes[0]==0 && bytes[2]==0;
    if (!padded && bytes[0]!=1) return false;
    size_t start=padded ? 3 : 2;
    if (bytes.size()>start+0x10000-base) return false;
    size_t pos=start;
    bool relink=false;
    for (;;) {
        if (pos+2>bytes.size()) return false;
        size_t link=bytes[pos]+256*bytes[pos+1];
        if (!link) break;
        if (link<base || pos+5>bytes.size()) return false;
        size_t next=link-base+start;
        // Some SYS launchers point at the line terminator. BASIC
        // rebuilds this link from the terminating zero when loading.
        if (pos==start && bytes[pos+4]==0x9e && next>=pos+5 && next+2<bytes.size() &&
            !bytes[next] && !bytes[next+1] && !bytes[next+2] && bytes[next-1]) {
            ++next;
            relink=true;
        }
        if (next<pos+5 || next>bytes.size() || bytes[next-1]!=0) return false;
        pos=next;
    }
    // A SYS stub must fit in BASIC RAM. Its machine-code payload can
    // extend beneath BASIC, I/O and KERNAL, up to the last byte of RAM.
    const size_t limit=start+0xa000-base;
    bool launcher=pos>start+4 && bytes[start+4]==0x9e && bytes.size()>pos+2;
    if (bytes.size()>limit && (!launcher || pos+2>limit)) return false;
    // The cold start RAM test and NEW must finish before injecting the PRG.
    while (!waiting) runSlice();
    if (padded) memory[base-1]=0;
    for (size_t i=start;i<bytes.size();++i) banking::ram(base+i-start)=bytes[i];
    if (relink) {
        memory[base]=(base+pos-start)&255;
        memory[base+1]=(base+pos-start)>>8;
    }
    size_t end=base+(bytes.size()>limit ? pos : bytes.size()-start);
    joystickMode=launcher;
    for (int addr:{0x2d,0x2f,0x31}) {
        memory[addr]=end&255;
        memory[addr+1]=end>>8;
    }
    typeText("RUN\n");
    return true;
}

// Standalone machine code in the 4 KB RAM area above BASIC. Let the
// ROM perform SYS so an RTS returns through the normal interpreter stack.
static bool installMachineCode(const std::vector<uint8_t>& bytes) {
    if (bytes.size()<3) return false;
    unsigned base=bytes[0]+256*bytes[1];
    if (base<0xc000 || base+bytes.size()-2>0xd000) return false;
    while (!waiting) runSlice();
    std::copy(bytes.begin()+2,bytes.end(),memory+base);
    typeText("SYS "+std::to_string(base)+"\n");
    joystickMode=true;
    return true;
}

// Some programs replace the BASIC LOAD return address at $01f8.
// Let the ROM build the stack and the CPU execute RTS normally.
static bool installStackProgram(std::vector<uint8_t>& bytes) {
    if (bytes.size()<4 || bytes[1]!=1) return false;
    unsigned base=0x100+bytes[0],end=base+bytes.size()-2;
    if (base>0x1f8 || end<0x1fa || end>65536) return false;
    unsigned offset=2+0x1f8-base;
    unsigned target=1+bytes[offset]+256*bytes[offset+1];
    if (target<base || target>=end) return false;
    while (!waiting) runSlice();
    pendingLoad.swap(bytes);
    typeText("LOAD\"*\",8,1\n");
    joystickMode=true;
    return true;
}

// A bare D64 mounts device 8. With an entry, use the normal PRG startup path.
static bool loadProgram(const char *path,const char *entry=nullptr) {
    std::ifstream file(path,std::ios::binary);
    if (!file) { perror(path); return false; }
    std::string name(path);
    auto dot=name.rfind('.');
    std::string ext=dot==std::string::npos ? "" : name.substr(dot);
    for (auto& ch:ext) ch=std::tolower((unsigned char)ch);
    if (entry && ext!=".d64") {
        fprintf(stderr,"A disk entry requires a .d64 image.\n");
        return false;
    }
    if (ext==".g64") {
        if (!drive::insertG64(file)) {
            fprintf(stderr,"%s: invalid or unsupported G64 image\n",path);
            return false;
        }
        drive::powerOn(dos1541Rom);
        return true;
    }
    if (ext==".crt") {
        if (!cart::load(file)) {
            fprintf(stderr,"%s: invalid or unsupported C64 cartridge\n",path);
            return false;
        }
        videoChoice::cartridge(videoChoice::cartridges);
        reset();
        return true;
    }
    if (ext==".prg" || ext==".d64") {
        std::vector<uint8_t> bytes;
        if (ext==".d64") {
            if (!disk.mountFile(file,name)) {
                fprintf(stderr,"%s: invalid D64 size or directory\n",path);
                return false;
            }
            const char *mode=std::getenv("NTV64_1541");
            if (mode && !strcmp(mode,"1")) {
                drive::mount(disk.rawImage(),dos1541Rom,&disk);
            }
            if (!entry) return true;
            if (*entry=='$' || disk.load(entry,bytes)) {
                fprintf(stderr,"%s: cannot read PRG '%s'\n",path,entry);
                return false;
            }
        } else {
            bytes.resize(0x10000);
            file.read(reinterpret_cast<char*>(bytes.data()),bytes.size());
            bytes.resize(file.gcount());
        }
        if (!file.bad() && (installBasic(bytes) || installMachineCode(bytes) || installStackProgram(bytes))) {
            if (entry) memory[0xba]=8; // Last device used by LOAD, after the cold start.
#ifdef MONITOR
            if (entry) warp.arm(pendingLoad);
            // Silent games also depend on the KERNAL jiffy clock.
            audio.paceProgram=true;
#endif
            return true;
        }
        fprintf(stderr,"%s: expected a tokenized C64 BASIC PRG at $0801 (optional $0800 zero) or stack autostart or machine code in $C000-$CFFF\n",path);
        return false;
    }
    std::string line;
    int n=0;
    while (std::getline(file,line)) {
        ++n;
        if (!line.empty() && line.back()=='\r') line.pop_back();
        auto pos=line.find_first_not_of(' ');
        if (pos==std::string::npos) continue;
        if (line.size()>=80 || line[pos]<'0' || line[pos]>'9' ||
            std::any_of(line.begin(),line.end(),[](unsigned char c){return c<32 || c>126;})) {
            fprintf(stderr,"%s line %d: expected a numbered ASCII BASIC line under 80 characters\n",path,n);
            return false;
        }
        typeText(line+"\n");
    }
    typeText("RUN\n");
    return true;
}

#ifndef MONITOR
int main(int argc,char **argv) {
    if (argc>3 || (argc>=2 && argv[1][0]=='-')) {
        fprintf(stderr,"Usage: ntv64 [program.bas | program.prg | cartridge.crt | disk.d64 [name] | disk.g64]\n");
        return argc==2 && !strcmp(argv[1],"--help") ? 0 : 1;
    }
    SDL_SetMainReady();
    atexit([]{audio.reset();});
    videoChoice::start(argc>=2 ? argv[1] : nullptr);
    reset();
    if (argc>=2 && !loadProgram(argv[1],argc==3 ? argv[2] : nullptr)) return 1;
#ifdef _WIN32
    bool interactive=_isatty(0);
#else
    bool interactive=isatty(STDIN_FILENO);
#endif
    if (interactive) std::signal(SIGINT,[](int){interrupt=1;});
#ifdef _WIN32
    // The Microsoft CRT rejects a zero-sized line buffer.
    setvbuf(stdout,nullptr,_IONBF,0);
#else
    setvbuf(stdout,nullptr,_IOLBF,BUFSIZ);
#endif
    for (;;) {
        runSlice();
        if (!waiting) continue;
        fflush(stdout);
        if (!readLine()) { audio.drain(); return 0; }
    }
}
#else
#include "monitor/gui.hxx"
#endif
