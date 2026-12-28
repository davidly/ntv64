#pragma once
#include <cstdint>
#include "mos6502.hxx"

inline uint8_t joystick[2]{}; // pressed bits on A (joy 2) and B (joy 1)
#ifdef NTV64_PI
inline uint8_t physicalJoystick[2]{}; // independent of F9 and SDL key releases
#endif
inline uint8_t matrix[8]{};   // closed switches indexed by PA, bits PB

// Inputs float high. A closed key joins two pins, so a low signal can
// travel in either direction, including through a chain of held keys.
inline uint8_t readPort(unsigned port) {
    auto cia=memory+0xdc00;
    uint8_t a=joystick[0]|(~cia[0]&cia[2]);
    uint8_t b=joystick[1]|(~cia[1]&cia[3]);
#ifdef NTV64_PI
    a|=physicalJoystick[0];
    b|=physicalJoystick[1];
#endif
    uint8_t previous;
    do {
        previous=a;
        for (int i=0;i<8;++i) if (a&(1<<i)) b|=matrix[i];
        for (int i=0;i<8;++i) if (b&matrix[i]) a|=1<<i;
    } while (a!=previous);
    return port ? uint8_t(~b) : uint8_t(~a);
}
