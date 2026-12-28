#include <cstdio>
#include <initializer_list>
#ifdef _WIN32
#include <fcntl.h>
#include <io.h>
#endif
#include <cstdlib>
#include <cstdint>
#include "djltrace.hxx"
#include "mos6502.hxx"

CDJLTrace tracer;
const uint8_t *characterROM=memory;
void mos6502_hard_exit(const char *message,uint8_t op) {
    fprintf(stderr,message,op);
    exit(1);
}

static unsigned word(const uint8_t *b) { return b[0]+256*b[1]; }
int main() {
#ifdef _WIN32
    // The packed input can contain CR/LF pairs and Ctrl-Z.
    if (_setmode(_fileno(stdin),_O_BINARY)==-1) return 2;
#endif
    // Each record consists of two register sets, a cycle count, and two
    // variable-length lists of (16-bit address, byte) pairs.
    unsigned total=0,errors=0;
    uint8_t h[17],b[3];
    while (fread(h,1,sizeof h,stdin)==sizeof h) {
        cpu={};
        cpu.pc=word(h);
        cpu.sp=h[2]; cpu.a=h[3]; cpu.x=h[4]; cpu.y=h[5];
        unsigned p=h[6];
        cpu.fNegative=p&128; cpu.fOverflow=p&64; cpu.fDecimal=p&8;
        cpu.fInterruptDisable=p&4; cpu.fZero=p&2; cpu.fCarry=p&1;
        for (int i=0;i<h[15];++i) {
            if (fread(b,1,3,stdin)!=3) return 2;
            memory[word(b)]=b[2];
        }
        unsigned op=memory[cpu.pc];
        unsigned cycles=cpu.emulate(1);
        unsigned flags=128*cpu.fNegative+64*cpu.fOverflow+8*cpu.fDecimal+
            4*cpu.fInterruptDisable+2*cpu.fZero+cpu.fCarry;
        bool ok=cpu.pc==word(h+7) && cpu.sp==h[9] && cpu.a==h[10] &&
            cpu.x==h[11] && cpu.y==h[12] && flags==(h[13]&0xcf) && cycles==h[14];
        for (int i=0;i<h[16];++i) {
            if (fread(b,1,3,stdin)!=3) return 2;
            if (memory[word(b)]!=b[2]) ok=false;
        }
        static unsigned failures[256]{};
        if (!ok) {
            ++errors;
            if (!failures[op]++) fprintf(stderr,"$%02x vector %u: A %02x/%02x X %02x/%02x P %02x/%02x cycles %u/%u\n",
                op,total,cpu.a,h[10],cpu.x,h[11],flags,h[13]&0xcf,cycles,h[14]);
        }
        ++total;
    }
    printf("%u CPU vectors, %u failures\n",total,errors);
    if (total!=2440000 || errors) return 1;
    for (unsigned op:{2,18,34,50,66,82,98,114,146,178,210,242}) {
        cpu={};
        cpu.pc=0x200;
        memory[0x200]=op;
        cpu.emulate(20);
        if (!cpu.jammed || cpu.pc!=0x200) return 1;
        cpu.power_on();
        if (cpu.jammed) return 1;
    }
    puts("12 JAM opcodes stopped until reset");
}
