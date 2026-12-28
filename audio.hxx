#pragma once
#define SDL_MAIN_HANDLED
#include <SDL.h>
#include <chrono>
#include <thread>
#include "sid.hxx"

// The CPU produces samples up to each register change. SDL consumes this
// short queue, continuing from a snapshot when BASIC blocks on input.
// SDL serializes the callback with the device lock held by the producer.
class Audio {
    // Host underruns must never advance guest-visible OSC3 or ENV3.
    Mos6581 sid,tail;
    bool continuing=false;
    SDL_AudioDeviceID device=0;
    static constexpr unsigned capacity=4096;
    int16_t buffer[capacity]{};
    unsigned head=0,count=0;
    unsigned lastCycle=0,remainder=0;
    bool fast=false;
    bool started=false,initialized=false;
    using Clock=std::chrono::steady_clock;
    Clock::time_point deadline;
    unsigned paceRemainder=0;
    // Carry sub-microsecond time across slices. Repeated truncation
    // otherwise gains several seconds in a long silent session.
    std::chrono::microseconds duration(unsigned cycles) {
        uint64_t scaled=uint64_t(cycles)*1000000+paceRemainder;
        paceRemainder=unsigned(scaled%Mos6581::clockHz);
        return std::chrono::microseconds(scaled/Mos6581::clockHz);
    }
#ifdef TEST_ENDURANCE
    friend struct AudioProbe;
#endif

    static void SDLCALL play(void *user,Uint8 *bytes,int len) {
        Audio& a=*static_cast<Audio*>(user);
        if (a.fast) {
            SDL_memset(bytes,0,len);
            return;
        }
        auto out=reinterpret_cast<int16_t*>(bytes);
        for (int i=0;i<len/2;++i) {
            if (!a.count) {
                if (!a.continuing) a.tail=a.sid;
                a.continuing=true;
                out[i]=a.tail.sample();
            }
            else {
                a.continuing=false;
                out[i]=a.buffer[a.head];
                a.head=(a.head+1)%capacity;
                --a.count;
            }
        }
    }
    void start(unsigned cycle) {
        started=true;
        lastCycle=cycle;
        SDL_AudioSpec format{};
        format.freq=Mos6581::sampleHz;
        format.channels=1;
        format.format=AUDIO_S16SYS;
        format.samples=256;
        format.callback=play;
        format.userdata=this;
        if (outputEnabled && !getenv("NTV64_MUTE")) {
            initialized=SDL_InitSubSystem(SDL_INIT_AUDIO)==0;
            if (initialized)
                device=SDL_OpenAudioDevice(nullptr,0,&format,nullptr,0);
            if (device) SDL_PauseAudioDevice(device,0);
            else fprintf(stderr,"Audio unavailable (%s). Continuing silently.\n",SDL_GetError());
        }
        deadline=Clock::now();
    }
    void advance(unsigned cycle) {
        while (lastCycle<cycle) {
            unsigned next=(Mos6581::clockHz-remainder+Mos6581::sampleHz-1)/Mos6581::sampleHz;
            unsigned step=std::min(cycle-lastCycle,next);
            sid.advance(step);
            lastCycle+=step;
            remainder+=step*Mos6581::sampleHz;
            if (step<next) break;
            remainder-=Mos6581::clockHz;
            auto sample=sid.output();
            if (device && !fast && count<capacity) {
                buffer[(head+count)%capacity]=sample;
                ++count;
            }
        }
    }
public:
    bool warping() const { return fast; }
    void warp(bool enable) {
        if (fast==enable) return;
        if (device) SDL_LockAudioDevice(device);
        fast=enable;
        count=0;
        deadline=Clock::now();
        if (device) SDL_UnlockAudioDevice(device);
    }
    void reset() {
        if (device) SDL_CloseAudioDevice(device);
        if (initialized) SDL_QuitSubSystem(SDL_INIT_AUDIO);
        *this=Audio{};
    }
    uint8_t read(unsigned reg,unsigned cycle) {
        if (!started) return memory[0xd400+reg];
        if (device) SDL_LockAudioDevice(device);
        advance(cycle);
        uint8_t value=reg==27 ? sid.oscillator3() : sid.envelope3();
        if (device) SDL_UnlockAudioDevice(device);
        return value;
    }
    void write(int reg,uint8_t value,unsigned cycle) {
        if (reg>=25 || (!started && !value)) return;
        if (!started) start(cycle);
        if (device) SDL_LockAudioDevice(device);
        advance(cycle);
        sid.write(reg,value);
        if (device) SDL_UnlockAudioDevice(device);
    }
    bool outputEnabled=true;
    // Leave room for at least one 16,000-cycle CPU slice. Once sound
    // starts we use shorter slices to keep input and playback responsive.
    bool paceProgram=false;
    int slice() const {return started || paceProgram ? 4000 : 16000;}
    void pace(unsigned cycles) {
        deadline=std::max(deadline,Clock::now()-std::chrono::milliseconds(10));
        deadline+=duration(cycles);
        std::this_thread::sleep_until(deadline);
    }
    void finish(unsigned cycles,bool waiting,bool realtime=true) {
        if (fast) realtime=false;
        if (waiting) paceProgram=false;
        if (!started) {
            if (paceProgram && realtime) pace(cycles);
            return;
        }
        if (device) SDL_LockAudioDevice(device);
        advance(cycles);
        lastCycle=0;
        memory[0xd41b]=sid.oscillator3();
        memory[0xd41c]=sid.envelope3();
        if (device) {
            // A disconnected or suspended output must not stall the CPU.
            auto limit=Clock::now()+std::chrono::milliseconds(250);
            while (count>768) {
                SDL_UnlockAudioDevice(device);
                if (Clock::now()>=limit) {
                    fprintf(stderr,"Audio playback stalled. Continuing silently.\n");
                    SDL_CloseAudioDevice(device);
                    device=0;
                    deadline=Clock::now();
                    return;
                }
                SDL_Delay(1);
                SDL_LockAudioDevice(device);
            }
            SDL_UnlockAudioDevice(device);
        } else if (realtime) pace(cycles);
        if (waiting) deadline=Clock::now();
    }
    void drain() {
        if (device) SDL_Delay(45);
    }
};
static Audio audio;
void sid_write(unsigned reg,uint8_t value,unsigned cycles) { audio.write(reg,value,cycles); }
uint8_t sid_read(unsigned reg,unsigned cycles) { return audio.read(reg,cycles); }
