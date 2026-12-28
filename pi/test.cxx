#include "gpio.hxx"
#include "../keyboard.hxx"
#include <cassert>
#include <set>

uint8_t memory[65536]{};

int main() {
    using namespace panel;
    std::set<unsigned> used;
    for (auto pin:inputs) assert(used.insert(pin).second);
    for (auto pin:outputs) assert(used.insert(pin).second);
    Controls controls;
    for (bool swap:{false,true}) for (unsigned mask=0;mask<1024;++mask) {
        controls.update(mask,0,swap,false,physicalJoystick);
        for (int i=0;i<2;++i) {
            unsigned pressed=(mask>>(5*(i^swap)))&31;
            joystick[i]=0;
            assert(readPort(i)==uint8_t(~pressed));
            joystick[i]=0x11;
            assert(readPort(i)==uint8_t(~(pressed|0x11)));
            joystick[i]=0;
        }
    }
    auto poll=[&](uint32_t now,unsigned bits,bool busy=false) {
        return controls.update(bits,now,false,busy,physicalJoystick);
    };
    assert(poll(100,shutdownBit)==Action::none);
    assert(poll(4100,shutdownBit)==Action::none); // held on startup
    poll(4200,0);
    poll(4250,0);
    poll(4300,resetBit);
    assert(poll(4320,0)==Action::none);
    poll(4330,resetBit);
    assert(poll(4370,resetBit)==Action::reset);
    assert(poll(5000,resetBit)==Action::none);
    poll(5100,0);
    poll(5200,0);
    poll(5300,shutdownBit);
    assert(poll(8299,shutdownBit)==Action::none);
    assert(poll(8300,shutdownBit,true)==Action::none);
    assert(poll(8400,shutdownBit)==Action::none);
    poll(8500,0);
    poll(8600,0);
    poll(0xffffff00u,shutdownBit);
    assert(poll(2744,shutdownBit)==Action::shutdown);
    assert(poll(3000,shutdownBit)==Action::none);
    puts("Pi controls passed both port orders, keyboard overlay, debounce, hold, write guard and tick wrap");
}
