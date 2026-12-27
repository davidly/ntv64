#pragma once
#include "timers.hxx"

// CIA1 time-of-day clock. Hour writes stop it and tenths writes restart
// it. Time is stored in BCD. The read latch and alarm are not modeled.
struct TimeOfDay {
    using Clock=std::chrono::steady_clock;
    Clock::time_point last;
    bool running=false;

    static int decimal(int v) { return 10*(v>>4)+(v&15); }
    static uint8_t bcd(int v) { return 16*(v/10)+v%10; }

    void write(uint16_t address) {
        if (cia::chips[0].timers[1].control&128) return;
        if (address==0xdc0b) running=false;
        if (address==0xdc08) {
            running=true;
            last=Clock::now();
        }
    }
    void update(Clock::time_point now) {
        if (!running) return;
        using Tenths=std::chrono::duration<int64_t,std::deci>;
        auto elapsed=std::chrono::duration_cast<Tenths>(now-last);
        if (!elapsed.count()) return;
        last+=std::chrono::duration_cast<Clock::duration>(elapsed);
        auto r=memory+0xdc08;
        int64_t t=elapsed.count()+(r[0]&15);
        r[0]=t%10;
        t=t/10+decimal(r[1]);
        r[1]=bcd(t%60);
        t=t/60+decimal(r[2]);
        r[2]=bcd(t%60);
        if (t>=60) {
            int hour=(decimal(r[3]&31)%12+((r[3]&128)?12:0)+t/60)%24;
            r[3]=bcd(hour%12 ? hour%12 : 12)|(hour>=12 ? 128 : 0);
        }
    }
};
