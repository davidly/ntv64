#include <cassert>
#include "timers.hxx"

int main() {
    cia::Chip c;
    c.write(4,9);
    c.write(5,0);
    c.write(14,17);
    assert(c.read(14)==1);
    c.advance(9);
    assert(c.read(4)==0 && c.read(13)==0);
    c.advance(1);
    assert(c.read(4)==9 && !c.asserted);
    c.write(13,129);
    assert(c.asserted && c.read(13)==129 && !c.asserted && c.read(13)==0);
    c.write(13,1);
    c.write(4,2);
    c.write(5,0);
    assert(c.read(4)==9); // writing the latch while running
    c.advance(10);
    assert(c.read(4)==2 && c.read(13)==1);
    c.write(14,0);
    c.advance(20);
    assert(c.read(4)==2);
    c.write(4,7);
    c.write(14,16);
    assert(c.read(4)==7 && c.read(14)==0);
    c.write(14,9);
    c.advance(100);
    assert(c.read(4)==7 && c.read(14)==8 && c.read(13)==1);
    c.advance(100);
    assert(!c.read(13));
    c.write(14,33); // no external CNT
    c.advance(100);
    assert(c.read(4)==7);
    c.write(14,1);
    c.write(6,2);
    c.write(7,0);
    c.write(15,65);
    c.write(13,130);
    c.advance(23);
    assert(c.read(6)==0 && !c.asserted);
    c.advance(1);
    assert(c.read(6)==2 && c.read(13)==131);
    c.write(14,0);
    c.write(15,0);
    c.write(15,23); // PB7 toggle
    c.advance(3);
    assert(c.portB(255)==127);
    c.advance(3);
    assert(c.portB(0)==128);
    c.write(15,0);
    c.write(14,19); // PB6 pulse
    c.advance(8);
    assert(c.portB(0)==64);
    c.advance(1);
    assert(c.portB(0)==0);
    c={};
    c.write(14,1);
    c.advance(65535);
    assert(!c.read(4) && !c.read(5) && !c.read(13));
    c.advance(1);
    assert(c.read(13)==1 && c.read(5)==255);
}
