#pragma once
#include <array>
#include <cstdint>

namespace cia {
// The PAL machine supplies 50 mains pulses per emulated second.
// Register order is tenths, seconds, minutes and hours, all packed BCD.
struct TimeOfDay {
    std::array<uint8_t,4> time{0,0,0,1}, alarm{}, snapshot{};
    bool running=false,latched=false;
    unsigned divider=0;

    uint8_t read(unsigned n) {
        if (n==3 && !latched) {
            snapshot=time;
            latched=true;
        }
        uint8_t value=latched ? snapshot[n] : time[n];
        if (!n) latched=false;
        return value;
    }
    bool write(unsigned n,uint8_t v,bool setAlarm) {
        static constexpr uint8_t masks[]={15,127,127,159};
        v&=masks[n];
        if (!setAlarm) {
            if (n==3) {
                running=false;
                if ((v&31)==0x12) v^=128;
            } else if (!n && !running) {
                divider=0;
                running=true;
            }
        }
        auto& dest=setAlarm ? alarm[n] : time[n];
        if (dest==v) return false;
        dest=v;
        return time==alarm;
    }
    bool pulse(bool hz50) {
        if (!running) return false;
        // Switching to 50 Hz at count five misses the comparison.
        // The six-state divider must wrap before it can match again.
        ++divider;
        if (divider!=(hz50 ? 5u : 6u)) {
            if (divider==6) divider=0;
            return false;
        }
        divider=0;
        // Each digit is a separate counter. Even invalid BCD digits
        // wrap at their physical width without generating a carry.
        time[0]=(time[0]+1)&15;
        if (time[0]==10) {
            time[0]=0;
            for (unsigned n=1;n<=2;++n) {
                unsigned units=(time[n]+1)&15;
                if (units!=10) {
                    time[n]=(time[n]&0x70)|units;
                    return time==alarm;
                }
                time[n]=(time[n]+0x10)&0x70;
                if (time[n]!=0x60) return time==alarm;
                time[n]=0;
            }
            auto& hour=time[3];
            if ((hour&31)==0x12) hour=(hour&128)|1;
            else if ((hour&31)==9) hour+=7;
            else {
                hour=(hour&0x90)|((hour+1)&15);
                if ((hour&31)==0x12) hour^=128;
            }
        }
        return time==alarm;
    }
};
}
