#pragma once
#include <array>
#include <SDL.h>

// Each group is PA0..PA7, with PB0 at the left. Aliases below synthesize
// shifted keys without changing the state of either physical Shift key.
constexpr SDL_Keycode switches[64]={
    SDLK_BACKSPACE,SDLK_RETURN,SDLK_RIGHT,SDLK_F7,SDLK_F1,SDLK_F3,SDLK_F5,SDLK_DOWN,
    SDLK_3,SDLK_w,SDLK_a,SDLK_4,SDLK_z,SDLK_s,SDLK_e,SDLK_LSHIFT,
    SDLK_5,SDLK_r,SDLK_d,SDLK_6,SDLK_c,SDLK_f,SDLK_t,SDLK_x,
    SDLK_7,SDLK_y,SDLK_g,SDLK_8,SDLK_b,SDLK_h,SDLK_u,SDLK_v,
    SDLK_9,SDLK_i,SDLK_j,SDLK_0,SDLK_m,SDLK_k,SDLK_o,SDLK_n,
    SDLK_EQUALS,SDLK_p,SDLK_l,SDLK_MINUS,SDLK_PERIOD,SDLK_QUOTE,SDLK_LEFTBRACKET,SDLK_COMMA,
    SDLK_BACKSLASH,SDLK_RIGHTBRACKET,SDLK_SEMICOLON,SDLK_HOME,SDLK_RSHIFT,SDLK_END,SDLK_PAGEUP,SDLK_SLASH,
    SDLK_1,SDLK_BACKQUOTE,SDLK_TAB,SDLK_2,SDLK_SPACE,SDLK_LALT,SDLK_q,SDLK_ESCAPE
};
struct Alias { SDL_Keycode host,key; bool shift; };
constexpr Alias aliases[]={
    {SDLK_LEFT,SDLK_RIGHT,true},{SDLK_UP,SDLK_DOWN,true},{SDLK_INSERT,SDLK_BACKSPACE,true},
    {SDLK_F2,SDLK_F1,true},{SDLK_F4,SDLK_F3,true},{SDLK_F6,SDLK_F5,true},{SDLK_F8,SDLK_F7,true},
    {SDLK_KP_ENTER,SDLK_RETURN,false},{SDLK_DELETE,SDLK_BACKSPACE,false},
    {SDLK_RALT,SDLK_LALT,false},{SDLK_KP_PLUS,SDLK_EQUALS,false},
    {SDLK_KP_MINUS,SDLK_MINUS,false},{SDLK_KP_MULTIPLY,SDLK_RIGHTBRACKET,false},
    {SDLK_KP_EQUALS,SDLK_END,false},{SDLK_RCTRL,SDLK_TAB,false},{SDLK_LCTRL,SDLK_TAB,false}
};
static std::array<bool,64> held{};
static std::array<bool,std::size(aliases)> aliasHeld{};
static bool shiftLock=false;
static std::array<bool,64> pointerKeys{};
namespace deck { static void cancel(); }

static void releaseKeys() {
    deck::cancel();
    pointerKeys.fill(false);
    held.fill(false);
    aliasHeld.fill(false);
    shiftLock=false;
    clearControls();
}

static void rebuildMatrix() {
    // Rebuild from all sources so releasing Up while holding Down, for
    // example, drops only the synthetic Shift.
    auto active=held;
    if (shiftLock) active[15]=true;
    for (size_t i=0;i<aliasHeld.size();++i) if (aliasHeld[i]) {
        active[std::find(switches,switches+64,aliases[i].key)-switches]=true;
        if (aliases[i].shift) active[15]=true;
    }
    memset(matrix,0,sizeof matrix);
    for (int i=0;i<64;++i) if (active[i] || pointerKeys[i]) matrix[i/8]|=1<<(i%8);
}

static bool matrixEvent(SDL_Keycode key,bool down) {
    auto physical=std::find(switches,switches+64,key);
    if (physical!=switches+64) held[physical-switches]=down;
    else if (key==SDLK_CAPSLOCK) {
        if (down) shiftLock=!shiftLock;
    } else {
        size_t i=0;
        while (i<aliasHeld.size() && aliases[i].host!=key) ++i;
        if (i==aliasHeld.size()) return false;
        aliasHeld[i]=down;
    }
    rebuildMatrix();
    return true;
}
