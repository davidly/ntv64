#include <stddef.h>
#include <cassert>
#include "vic.hxx"

uint8_t memory[65536]{};
const uint8_t *characterROM=memory;

int main() {
    auto v=memory+0xd000;
    v[0]=v[2]=24;
    v[1]=v[3]=50;
    v[0x11]=0x1b;
    v[0x16]=8;
    v[0x18]=0x10;
    v[0x15]=v[0x1c]=1;
    v[0x25]=0xf1;
    v[0x27]=0xf2;
    v[0x26]=0xf3;
    memory[0x7f8]=0x80;
    memory[0x2000]=0x1b; // transparent, shared 1, individual, shared 2
    for (int scale : {1,2}) {
        v[0x1d]=v[0x17]=scale-1;
        int dots=0;
        vic::sprites([&](int x,int y,int,bool,int color){
            assert(y<scale && x>=2*scale && x<8*scale);
            assert(color==x/(2*scale));
            ++dots;
        });
        assert(dots==6*scale*scale);
    }
    v[0x1d]=v[0x17]=0;
    v[0x15]=3;
    memory[0x7f9]=0x81;
    // A monochrome sprite and a glyph occupy only the transparent pair.
    memory[0x2040]=memory[0]=0xc0;
    vic::advance(vic::untilSample());
    assert(v[0x1e]==0 && v[0x1f]==2);
    v[0x1f]=0;
    memory[0x2040]=memory[0]=0x20;
    vic::advance(vic::untilSample());
    assert(v[0x1e]==3 && v[0x1f]==3);

    // The high bit of each two-bit character pixel controls priority,
    // independently of its displayed color.
    v[0x16]=0x18;
    v[0x21]=2;
    v[0x22]=9;
    v[0x23]=14;
    memory[0xd800]=13;
    memory[0]=0x1b;
    const int expected[]={2,9,14|vic::foreground,5|vic::foreground};
    for (int x=0;x<8;++x) assert(vic::background(x,0)==expected[x/2]);
    v[0x1e]=v[0x1f]=0;
    vic::advance(vic::untilSample());
    assert(v[0x1f]==1); // sprite 1 overlaps pair 01 only
    memory[0xd800]=5;
    assert(vic::background(3,0)==(5|vic::foreground));
    assert(vic::background(2,0)==2);
    memory[0xd800]=13;
    for (int offset=0;offset<8;++offset) {
        v[0x16]=0x18+offset;
        assert(vic::background(offset+4,0)==expected[2]);
    }
    v[0x16]=0x10;
    v[0x11]=0x14;
    memory[0xd829]=13;
    assert(vic::background(12,9)==expected[2]);
    assert(vic::background(6,9)&vic::border);
    assert(vic::background(12,3)&vic::border);

    // Bitmap cell 41, row 3. The screen byte supplies two colors.
    v[0x11]=0x3b;
    v[0x16]=0x18;
    v[0x18]=0x18;
    memory[0x400+41]=0x8c;
    memory[0xd800+41]=0xff;
    memory[0x2000+41*8+3]=0x1b;
    const int bitmap[]={2,8,12|vic::foreground,15|vic::foreground};
    for (int x=0;x<8;++x) assert(vic::background(8+x,11)==bitmap[x/2]);
    v[0x16]=8;
    assert(vic::background(10,11)==12);
    assert(vic::background(11,11)==(8|vic::foreground));
    v[0x18]=0x10;
    memory[41*8+3]=0x80;
    assert(vic::background(8,11)==(8|vic::foreground));
    assert(vic::source(0x1000)==characterROM);
    memory[0xdd02]=3;
    memory[0xdd00]=2;
    assert(vic::source(0x1000)==memory+0x5000);
    memory[0xdd00]=1;
    assert(vic::source(0x1000)==characterROM);
    assert(vic::source(0x2000)==vic::hiddenRAM.data()+0xa000);
    memory[0xdd00]=0;
    assert(vic::source(0x1000)==vic::hiddenRAM.data()+0xd000);
}
