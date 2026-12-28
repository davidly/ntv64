// SDL game shelf. Each game runs in a fresh monitor process.
#define SDL_MAIN_HANDLED
#include <SDL.h>
#include <array>
#include <cerrno>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <cstdint>
#include "catalog.hxx"
#include "../roms.hxx"
#ifdef NTV64_PI
#include "../pi/gpio.hxx"
#endif
#ifdef _WIN32
#include <process.h>
#else
#include <spawn.h>
#include <sys/wait.h>
extern char **environ;
#endif

namespace fs=std::filesystem;
using library::Game;
using std::string;
constexpr int W=400,H=280,rows=12;
constexpr uint32_t navy=0x101433,blue=0x292d72,ice=0xb6c8ff,white=0xf5f6ff,
                   cyan=0x75e4de,gold=0xffdc85,coral=0xff858d;
static std::array<uint32_t,W*H> image;

static void box(int x,int y,int w,int h,uint32_t c) {
    for (int i=y;i<y+h;++i) std::fill_n(image.data()+i*W+x,w,c);
}
static void text(int x,int y,const string& s,uint32_t color,int scale=1) {
    for (unsigned char c:s) {
        if (x+8*scale>W) break;
        if (c>='a' && c<='z') c-=32;
        if (c<32 || c>95) c='?';
        for (int i=0;i<8;++i) {
            auto bits=chargenRom[(c&63)*8+i];
            for (int j=0;j<8;++j)
                if (bits&(128>>j)) box(x+scale*j,y+scale*i,scale,scale,color);
        }
        x+=8*scale;
    }
}

struct Menu {
    const std::vector<Game>& games;
    int selected=0;
    string error;
    int count() const {return int(games.size());}
    void move(int n) {
        if (!count()) return;
        error.clear();
        if (n==1 || n==-1) selected=(selected+count()+n)%count();
        else selected=std::clamp(selected+n,0,count()-1);
    }
    void jump(char key) {
        for (int n=1;n<=count();++n) {
            int next=(selected+n)%count();
            if (library::lower(games[next].title)[0]==key) {
                selected=next;
                error.clear();
                break;
            }
        }
    }
    void draw() const {
        image.fill(navy);
        box(0,0,W,36,blue);
        text(12,10,"NTV64",white,2);
        int x=106;
        for (auto c:{coral,gold,cyan,ice}) {
            for (int i=0;i<16;++i) box(x-i/2,10+i,5,1,c);
            x+=7;
        }
        text(148,14,"GAME LIBRARY",ice);
        string pos=std::to_string(count() ? selected+1 : 0)+" / "+std::to_string(count());
        text(W-12-int(pos.size())*8,14,pos,cyan);
        text(28,45,"TITLE",ice);
        text(288,45,"MEDIA",ice);
        text(344,45,"DRIVE",ice);
        int first=selected/rows*rows;
        for (int n=first;n<std::min(count(),first+rows);++n) {
            const auto& g=games[n];
            int y=60+(n-first)*13;
            bool active=n==selected;
            if (active) {
                box(8,y-3,384,13,cyan);
                text(12,y,">",navy);
            }
            text(28,y,g.title.substr(0,31),active ? navy : white);
            text(288,y,g.format,active ? navy : ice);
            text(344,y,g.drive ? "1541" : g.entry.empty() ? "-" : "HOST",active ? navy : gold);
        }
        if (!count()) {
            text(84,110,"NO LOCAL GAMES FOUND",gold);
            text(36,135,"ADD PRG, CRT, BAS, D64 OR G64 FILES",white);
        }
        box(8,218,384,34,blue);
        if (count()) {
            const auto& g=games[selected];
            text(16,224,g.path.filename().u8string().substr(0,35),cyan);
            text(320,224,g.input,gold);
            string hint=g.hint.empty() ? "F9 JOYSTICK   F12 KEYBOARD" : g.hint;
            text(16,238,error.empty() ? hint : error,error.empty() ? white : coral);
        }
        text(12,262,"L/R PAGE  ENTER/FIRE PLAY  F8 BACK  ESC QUIT",ice);
    }
};

// Suppress a held stick on entry, repeat directions but never auto-fire.
struct Stick {
    unsigned last=0;
    Uint32 since=0;
    bool ready=false,repeating=false;
    bool update(Menu& m,unsigned bits,Uint32 now) {
        if (!bits) ready=true;
        if (!ready) return false;
        unsigned pressed=bits&~last;
        if (bits!=last) {
            last=bits;
            repeating=false;
        } else if (!bits || now-since<(repeating?110u:350u)) return false;
        else repeating=true;
        since=now;
        if (pressed&16) return m.count()>0;
        if (bits&1) m.move(-1);
        else if (bits&2) m.move(1);
        else if (bits&4) m.move(-rows);
        else if (bits&8) m.move(rows);
        return false;
    }
};

struct SDLSession {
    SDL_Window *window=nullptr;
    SDL_Renderer *renderer=nullptr;
    SDL_Texture *texture=nullptr;
    std::vector<SDL_Joystick*> pads;
    ~SDLSession() {
        for (auto p:pads) SDL_JoystickClose(p);
        if (texture) SDL_DestroyTexture(texture);
        if (renderer) SDL_DestroyRenderer(renderer);
        if (window) SDL_DestroyWindow(window);
        SDL_Quit();
    }
    unsigned sticks() {
        unsigned bits=0;
        for (auto p:pads) {
            if (!SDL_JoystickGetAttached(p)) continue;
            int hat=SDL_JoystickNumHats(p)>0 ? SDL_JoystickGetHat(p,0) : 0;
            int axes=SDL_JoystickNumAxes(p);
            int x=axes>0 ? SDL_JoystickGetAxis(p,0) : 0;
            int y=axes>1 ? SDL_JoystickGetAxis(p,1) : 0;
            if ((hat&SDL_HAT_UP) || y<-16000) bits|=1;
            if ((hat&SDL_HAT_DOWN) || y>16000) bits|=2;
            if ((hat&SDL_HAT_LEFT) || x<-16000) bits|=4;
            if ((hat&SDL_HAT_RIGHT) || x>16000) bits|=8;
            if (SDL_JoystickNumButtons(p)>0 && SDL_JoystickGetButton(p,0)) bits|=16;
        }
        return bits;
    }
};

enum Result { quit, play, refresh, failure, shutdownPi };
static Result choose(Menu& m,bool smoke) {
    SDLSession s;
    if (SDL_Init(SDL_INIT_VIDEO)) return failure;
    SDL_InitSubSystem(SDL_INIT_JOYSTICK);
    SDL_Rect bounds{0,0,1000,760};
    SDL_GetDisplayUsableBounds(0,&bounds);
    int scale=std::clamp(std::min(bounds.w/W,(bounds.h-48)/H),1,3);
    unsigned flags=SDL_WINDOW_RESIZABLE|SDL_WINDOW_ALLOW_HIGHDPI;
    auto full=std::getenv("NTV64_FULLSCREEN");
    if (full && !strcmp(full,"1")) flags|=SDL_WINDOW_FULLSCREEN_DESKTOP;
    s.window=SDL_CreateWindow("ntv64  /  Game Library",SDL_WINDOWPOS_CENTERED,
        SDL_WINDOWPOS_CENTERED,W*scale,H*scale,flags);
    if (!s.window) return failure;
    s.renderer=SDL_CreateRenderer(s.window,-1,0);
    if (!s.renderer || SDL_RenderSetLogicalSize(s.renderer,W,H)) return failure;
    s.texture=SDL_CreateTexture(s.renderer,SDL_PIXELFORMAT_RGB888,SDL_TEXTUREACCESS_STREAMING,W,H);
    if (!s.texture) return failure;
#ifdef NTV64_PI
    panel::GPIO gpio;
    panel::Button power;
    if (!smoke && (!gpio.start() || !gpio.leds(panel::power))) {
        perror("Pi GPIO"); return failure;
    }
#endif
    Stick stick;
    bool dirty=true;
    for (;;) {
        if (dirty) {
            m.draw();
            if (SDL_UpdateTexture(s.texture,nullptr,image.data(),W*4) ||
                SDL_RenderClear(s.renderer) || SDL_RenderCopy(s.renderer,s.texture,nullptr,nullptr))
                return failure;
            SDL_RenderPresent(s.renderer);
            dirty=false;
        }
        if (smoke) {
            SDL_Event key{};
            key.type=SDL_KEYDOWN;
            key.key.keysym.sym=SDLK_DOWN;
            if (SDL_PushEvent(&key)!=1) return failure;
            key.key.keysym.sym=SDLK_RETURN;
            if (SDL_PushEvent(&key)!=1) return failure;
        }
        SDL_Event e;
        while (SDL_PollEvent(&e)) {
            if (e.type==SDL_QUIT) return quit;
            if (e.type==SDL_WINDOWEVENT || e.type==SDL_RENDER_DEVICE_RESET ||
                e.type==SDL_RENDER_TARGETS_RESET) dirty=true;
            if (e.type==SDL_JOYDEVICEADDED) {
                if (auto p=SDL_JoystickOpen(e.jdevice.which)) s.pads.push_back(p);
            }
            if (e.type==SDL_JOYDEVICEREMOVED) {
                for (auto i=s.pads.begin();i!=s.pads.end();) {
                    if (!SDL_JoystickGetAttached(*i)) {
                        SDL_JoystickClose(*i);
                        i=s.pads.erase(i);
                    } else ++i;
                }
            }
            if (e.type!=SDL_KEYDOWN) continue;
            auto key=e.key.keysym.sym;
            if (key==SDLK_ESCAPE || (key==SDLK_q && (e.key.keysym.mod&(KMOD_CTRL|KMOD_GUI)))) return quit;
            if (key==SDLK_F5) return refresh;
            if (key==SDLK_RETURN || key==SDLK_KP_ENTER || key==SDLK_SPACE) {
                if (m.count() && !e.key.repeat) return play;
            } else if (key==SDLK_UP) m.move(-1);
            else if (key==SDLK_DOWN) m.move(1);
            else if (key==SDLK_LEFT || key==SDLK_PAGEUP) m.move(-rows);
            else if (key==SDLK_RIGHT || key==SDLK_PAGEDOWN) m.move(rows);
            else if (key==SDLK_HOME) m.move(-m.count());
            else if (key==SDLK_END) m.move(m.count());
            else if ((key>=SDLK_a && key<=SDLK_z) || (key>=SDLK_0 && key<=SDLK_9)) m.jump(char(key));
            dirty=true;
        }
        if (smoke) return failure;
        auto now=SDL_GetTicks();
        unsigned bits=s.sticks();
#ifdef NTV64_PI
        unsigned pins;
        if (!gpio.readPins(pins)) {perror("Pi GPIO"); return failure;}
        if (power.update(pins&panel::shutdownBit,now,3000)) return shutdownPi;
        bits|=(pins|(pins>>5))&31;
#endif
        int old=m.selected;
        if (stick.update(m,bits,now)) return play;
        dirty|=old!=m.selected;
        SDL_Delay(12);
    }
}

// The menu has released its SDL display and GPIO requests before spawning.
// Pass paths and disk names as separate arguments, including the literal '*'.
static int launch(const fs::path& monitor,const Game& g) {
    string input=(g.format=="g64" ? "serial-" : "")+g.input;
#ifdef _WIN32
    if (_putenv_s("NTV64_MENU",input.c_str()) || _putenv_s("NTV64_1541",g.drive?"1":"0")) return -1;
    auto exe=L"\""+monitor.wstring()+L"\"";
    auto arg=L"\""+g.path.wstring()+L"\"";
    std::wstring entry(g.entry.begin(),g.entry.end());
    const wchar_t *args[]={exe.c_str(),arg.c_str(),entry.empty()?nullptr:entry.c_str(),nullptr};
    return int(_wspawnv(_P_WAIT,monitor.c_str(),args));
#else
    if (setenv("NTV64_MENU",input.c_str(),1) || setenv("NTV64_1541",g.drive?"1":"0",1)) return -1;
    auto exe=monitor.string(),path=g.path.string(),entry=g.entry;
    char *args[]={exe.data(),path.data(),entry.empty()?nullptr:entry.data(),nullptr};
    pid_t child;
    int error=posix_spawn(&child,exe.c_str(),nullptr,nullptr,args,environ);
    if (error) {errno=error; return -1;}
    int status;
    while (waitpid(child,&status,0)<0) if (errno!=EINTR) return -1;
    return WIFEXITED(status) ? WEXITSTATUS(status) : 1;
#endif
}

int main(int argc,char **argv) {
    SDL_SetMainReady();
    bool list=argc>1 && !strcmp(argv[1],"--list");
    bool smoke=argc>1 && !strcmp(argv[1],"--smoke");
    int arg=(list || smoke) ? 2 : 1;
    if (argc>arg+1 || (argc>1 && !strcmp(argv[1],"--help"))) {
        puts("Usage: launcher [--list | --smoke] [game-directory]");
        return argc>arg+1 ? 2 : 0;
    }
    char *base=SDL_GetBasePath();
    if (!base) {fprintf(stderr,"%s\n",SDL_GetError()); return 1;}
    fs::path bin=fs::u8path(base);
    SDL_free(base);
    auto root=(bin/"..").lexically_normal();
    auto folder=argc>arg ? fs::absolute(argv[arg]) : root/"games";
#ifdef NTV64_PI
    auto monitor=bin/"monitor";
#elif defined(_WIN32)
    auto monitor=root/"monitor"/"monitor.exe";
#else
    auto monitor=root/"monitor"/"monitor";
#endif
    auto games=library::scan(folder,argc==arg);
    if (list) {
        for (const auto& g:games)
            printf("%s\t%s\t%s\t%s\t%s\n",g.title.c_str(),g.path.u8string().c_str(),
                   g.entry.c_str(),g.drive?"1541":g.entry.empty()?"-":"host",g.input.c_str());
        return 0;
    }
    Menu menu{games,0,{}};
    if (smoke) {
        std::vector<Game> sample;
        for (auto name:{"termwalker.d64","laserinvaders.D64","hearts.d64","demo.saves.d64","foo.g64"})
            library::add(sample,name,false);
        if (sample.size()!=4 || !sample[0].drive || sample[1].entry!="LASERINVADERS" ||
            sample[2].input!="matrix" || !sample[3].drive) return 1;
        Menu check{sample,0,{}};
        Stick stick;
        if (stick.update(check,16,0)) return 1;
        stick.update(check,0,1);
        stick.update(check,2,2);
        if (check.selected!=1 || !stick.update(check,16,3) || stick.update(check,16,500)) return 1;
        check.jump('h');
        if (check.selected!=2) return 1;
        check.move(rows);
        check.move(1);
        if (check.selected || choose(check,true)!=play || check.selected!=1) return 1;
        puts("Launcher catalog, navigation, fire latch and SDL drawing passed");
        return 0;
    }
    for (;;) {
        switch (choose(menu,false)) {
            case failure: fprintf(stderr,"Launcher: %s\n",SDL_GetError()); return 1;
            case quit: return 0;
#ifdef NTV64_PI
            case shutdownPi: return panel::shutdownExit;
#else
            case shutdownPi: return 0;
#endif
            case refresh:
                games=library::scan(folder,argc==arg);
                menu.selected=0;
                menu.error.clear();
                break;
            case play: {
                int status=launch(monitor,games[menu.selected]);
#ifdef NTV64_PI
                if (status==panel::shutdownExit) return status;
#endif
                if (status<0) perror("Starting monitor");
                menu.error=status<0 ? "CANNOT START MONITOR - CHECK BUILD" :
                           status ? "GAME FAILED TO LOAD - CHECK CONSOLE" : "";
                break;
            }
        }
    }
}
