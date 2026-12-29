#include <SDL.h>
#ifdef NTV64_PI
#include "../pi/gpio.hxx"
#endif
#include <array>
#include <memory>
#include "tv.hxx"
#include "keyboard.hxx"
static bool directKeyboard=false;
#include "deck.hxx"

// VIC-II character and bitmap modes. Preserve the full border
// when the window is resized and keep glyphs aligned to the raster.
static constexpr int width=vic::width,height=vic::height;
static constexpr uint32_t palette[]={
    0x000000,0xffffff,0x813338,0x75cec8,0x8e3c97,0x56ac4d,0x352879,0xedf171,
    0x8e5029,0x553800,0xc46c71,0x4a4a4a,0x7b7b7b,0xa9ff9f,0x706deb,0xb2b2b2
};
static std::array<uint32_t,width*height> pixels;

#include "pal.hxx"

static void raster(bool blink) {
    std::array<uint32_t,16> colors{};
    for (int i=0;i<16;++i) {
        float gain=1+.08f*tv::level[1];
        colors[i]=tv::visible ? tv::tint(palette[i],gain,100*(1-gain)+6*tv::level[0]) : palette[i];
    }
    // At READY the emulated clock stops. Read live RAM for edits and blink.
    if (vic::frames && !waiting) {
        auto& picture=vic::picture();
        auto& sprites=vic::completed();
        // Most groups contain no sprite pixels. Check eight at once
        // before resolving individual border and sprite priorities.
        static_assert(width%8==0);
        for (int pos=0;pos<width*height;pos+=8) {
            uint64_t dots;
            std::memcpy(&dots,&sprites[pos],sizeof dots);
            if (!dots) {
                for (int i=0;i<8;++i) pixels[pos+i]=colors[picture[pos+i]&15];
            } else for (int i=0;i<8;++i) {
                int bg=picture[pos+i],dot=sprites[pos+i];
                pixels[pos+i]=colors[dot && !(bg&vic::border) ? dot-1 : bg&15];
            }
        }
        return;
    }
    pixels.fill(colors[memory[0xd020]&15]);
    int cursor=blink && waiting ? memory[0xd1]+256*memory[0xd2]+memory[0xd3] : -1;
    for (int y=0;y<200;++y) for (int x=0;x<320;++x)
        pixels[(y+36)*width+x+32]=colors[vic::background(x,y,cursor)&15];
    if (memory[0xd015]) {
        std::array<bool,320*200> covered{};
        vic::sprites([&](int x,int y,int i,bool foreground,int color){
            if (vic::background(x,y)&vic::border) return;
            if (covered[320*y+x]) return;
            covered[320*y+x]=true;
            if (foreground && (memory[0xd01b]&(1<<i))) return;
            pixels[(y+36)*width+x+32]=colors[color];
        });
    }
}

static const char *exchangeDisk(const std::string& path) {
    if (!drive::enabled()) return "Start the monitor with a G64 or with NTV64_1541=1 and a D64 to change disks.";
    if (drive::writing() || (drive::mechanism.r[0]&4))
        return "Wait for the drive motor to stop, then drop the disk again.";
    auto ext=std::filesystem::path(path).extension().string();
    for (char& c:ext) c=char(std::tolower((unsigned char)c));
    std::ifstream file(path,std::ios::binary);
    if (ext==".g64") {
        if (!drive::insertG64(file)) return "Cannot mount this G64.";
        drive::diskChanged();
        disk=D64{};
        return nullptr;
    }
    if (ext!=".d64") return "Drop a D64 or G64 disk image.";
    D64 next;
    if (!next.mountFile(file,path))
        return "Cannot mount this D64 or its save copy.";
    disk=std::move(next);
    drive::insert(disk.rawImage(),&disk);
    drive::diskChanged();
    return nullptr;
}

static SDL_Texture *frame;
static bool redraw=true;

// The VIC still completes every raster and collision check. Only skip
// presentation when the image and all visible controls are unchanged.
// Return 1 for a new presentation, 0 for a repeat and -1 on SDL failure.
static int present(SDL_Renderer *r,SDL_Texture *t,bool analog,bool fresh=true) {
    static decltype(pixels) previous;
    bool changed=redraw || (fresh && pixels!=previous);
    if (!changed && (!tv::visible || deck::state()==deck::previous)) return 0;
    if (changed) {
        previous=pixels;
        if (analog) palDisplay();
        if (SDL_UpdateTexture(t,nullptr,pixels.data(),width*4)) return -1;
    }
    if (SDL_RenderClear(r) || SDL_RenderCopy(r,t,nullptr,tv::visible ? &tv::tube : nullptr) ||
        (tv::visible && (SDL_RenderCopy(r,frame,nullptr,&deck::cabinet) || deck::draw(r))))
        return -1;
    SDL_RenderPresent(r);
    redraw=false;
    return 1;
}

static std::string driveTitle;
static std::string windowTitle() {
    std::string title=vic::ntsc ? "Commodore 64 - NTSC" : "Commodore 64 - PAL";
    if (directKeyboard) title+=" - Keyboard matrix (F12)";
    if (std::getenv("NTV64_MENU")) title+=" - F8 Library";
    return title+driveTitle;
}

static void resetMonitor(SDL_Window *window) {
    directKeyboard=false;
    releaseKeys();
    reset(true);
    if (window) SDL_SetWindowTitle(window,windowTitle().c_str());
}

static bool handle(const SDL_Event& e,SDL_Window *window) {
    if (e.type==SDL_WINDOWEVENT || e.type==SDL_RENDER_TARGETS_RESET) redraw=true;
    if (e.type==SDL_RENDER_DEVICE_RESET) {
        redraw=true;
        deck::previous={-2};
        tv::refresh(frame);
    }
    if (e.type==SDL_KEYDOWN || e.type==SDL_MOUSEBUTTONDOWN || e.type==SDL_DROPFILE)
        warp.boot=false;
    if ((e.type==SDL_KEYDOWN || e.type==SDL_KEYUP) && e.key.keysym.sym==SDLK_PAGEDOWN) {
        if (!e.key.repeat) {
            warp.held=e.type==SDL_KEYDOWN;
            warp.update();
        }
        return true;
    }
    if (e.type==SDL_DROPFILE && e.drop.file) {
        std::string path=e.drop.file;
        SDL_free(e.drop.file);
        auto error=exchangeDisk(path);
        if (error) {
            fprintf(stderr,"%s\n",error);
            if (window) SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_ERROR,"Disk unchanged",error,window);
        } else if (window) {
            driveTitle=" - Drive 8 - "+std::filesystem::path(path).filename().string();
            SDL_SetWindowTitle(window,windowTitle().c_str());
        }
        return true;
    }
    if (e.type==SDL_MOUSEBUTTONDOWN && e.button.button==SDL_BUTTON_LEFT) {
        SDL_Rect screen=tv::visible ? tv::tube : SDL_Rect{0,0,width,height};
        SDL_Point point{e.button.x,e.button.y};
        if (SDL_PointInRect(&point,&screen)) {
            int x=(point.x-screen.x)*width/screen.w;
            int y=(point.y-screen.y)*height/screen.h;
            if (unsigned(vic::firstLine+y)>=vic::frameLines) return true;
            vic::pen.aim=(vic::firstLine+y)*vic::lineCycles+(vic::viewport+x)/8;
            vic::pen.aimX=vic::rasterX(vic::viewport+x)/2;
            return true;
        }
    }
    if (e.type==SDL_MOUSEBUTTONUP && e.button.button==SDL_BUTTON_LEFT) deck::release();
    if (tv::visible && e.type==SDL_MOUSEMOTION) {
        deck::motion(e.motion.x,e.motion.y-tv::H);
    }
    if (e.type==SDL_WINDOWEVENT && e.window.event==SDL_WINDOWEVENT_LEAVE) deck::hover=-1;
    if (tv::visible && (e.type==SDL_MOUSEBUTTONDOWN || e.type==SDL_MOUSEWHEEL)) {
        int x,y,step=0;
        static float fraction[2]={};
        if (e.type==SDL_MOUSEBUTTONDOWN) {
            x=e.button.x;
            y=e.button.y;
            if (e.button.button!=SDL_BUTTON_LEFT && e.button.button!=SDL_BUTTON_RIGHT) return true;
            if (y>=tv::H) {
                if (e.button.button==SDL_BUTTON_LEFT) deck::click(x,y-tv::H);
                return true;
            }
            if (x>=tv::panel-52 && x<tv::panel+52 && y>=852 && y<893) return false;
            step=e.button.button==SDL_BUTTON_RIGHT || (SDL_GetModState()&KMOD_SHIFT) ? -1 : 1;
        } else {
            int mx,my;
            float lx,ly;
            SDL_GetMouseState(&mx,&my);
            SDL_RenderWindowToLogical(SDL_GetRenderer(window),mx,my,&lx,&ly);
            x=int(lx);
            y=int(ly);
        }
        for (int i=0;i<2;++i) {
            int dx=x-tv::panel,dy=y-tv::knobs[i];
            if (dx*dx+dy*dy>65*65) continue;
            if (e.type==SDL_MOUSEWHEEL) {
                float delta=e.wheel.preciseY;
                fraction[i]+=e.wheel.direction==SDL_MOUSEWHEEL_FLIPPED ? -delta : delta;
                step=int(fraction[i]);
                fraction[i]-=step;
            }
            if (step) {
                tv::level[i]=std::clamp(tv::level[i]+step,-5,5);
                tv::refresh(frame);
                redraw=true;
            }
        }
        return true;
    }
    if (e.type==SDL_QUIT) return false;
    if (e.type==SDL_WINDOWEVENT && e.window.event==SDL_WINDOWEVENT_FOCUS_LOST) {
        warp.held=false;
        warp.update();
        releaseKeys();
    }
    if (e.type==SDL_KEYDOWN && e.key.keysym.sym==SDLK_f &&
        (e.key.keysym.mod&(KMOD_CTRL|KMOD_GUI)) && cart::freezer(cart::hardware)) {
        if (!e.key.repeat) cart::freeze();
        return true;
    }
    // macOS may consume F11 for Show Desktop. Handle Command+Return
    // before joystick and matrix input so the game never sees Return.
    if (e.type==SDL_KEYDOWN && (e.key.keysym.sym==SDLK_F11 ||
        ((e.key.keysym.mod&KMOD_GUI) &&
         (e.key.keysym.sym==SDLK_RETURN || e.key.keysym.sym==SDLK_KP_ENTER)))) {
        if (!e.key.repeat) {
            bool full=SDL_GetWindowFlags(window)&SDL_WINDOW_FULLSCREEN;
            if (SDL_SetWindowFullscreen(window,full ? 0 : SDL_WINDOW_FULLSCREEN_DESKTOP))
                fprintf(stderr,"Fullscreen: %s\n",SDL_GetError());
        }
        return true;
    }
    if (e.type==SDL_KEYDOWN && (e.key.keysym.sym==SDLK_F12 ||
        (e.key.keysym.sym==SDLK_k && (e.key.keysym.mod&KMOD_GUI)))) {
        if (!e.key.repeat) {
            directKeyboard=!directKeyboard;
            releaseKeys();
        }
        return true;
    }
    if ((directKeyboard || joystickMode) && (e.type==SDL_KEYDOWN || e.type==SDL_KEYUP)) {
        auto key=e.key.keysym.sym;
        bool down=e.type==SDL_KEYDOWN;
        auto mods=e.key.keysym.mod;
        bool shortcut=(mods&KMOD_GUI) || ((mods&KMOD_CTRL) &&
            (key==SDLK_q || key==SDLK_r || key==SDLK_c || key==SDLK_v));
        if (down && e.key.repeat) return true;
        constexpr SDL_Keycode bindings[2][5]={
            {SDLK_w,SDLK_s,SDLK_a,SDLK_d,SDLK_f},
            {SDLK_UP,SDLK_DOWN,SDLK_LEFT,SDLK_RIGHT,SDLK_SPACE}
        };
        if (!directKeyboard) for (int port=0;port<2;++port) for (int k=0;k<5;++k) {
            if (e.key.keysym.sym!=bindings[port][k]) continue;
            if (e.type==SDL_KEYUP) joystick[port]&=~(1<<k);
            else if (!shortcut) joystick[port]|=1<<k;
            return true;
        }
        if ((!down || !shortcut) && matrixEvent(key,down)) return true;
    }
    if (e.type==SDL_TEXTINPUT && !joystickMode && !directKeyboard) typeText(e.text.text);
    if (e.type!=SDL_KEYDOWN) return true;
    auto key=e.key.keysym.sym;
    auto mods=e.key.keysym.mod;
    if (mods&(KMOD_CTRL|KMOD_GUI)) {
        if (key==SDLK_q) return false;
        if (key==SDLK_r && !e.key.repeat) {
            if (mods&KMOD_SHIFT)
                videoChoice::manual=vic::ntsc ? videoChoice::PAL : videoChoice::NTSC;
            resetMonitor(window);
        }
        if (key==SDLK_c) interrupt=1;
        if (key==SDLK_v && !e.key.repeat) {
            char *text=SDL_GetClipboardText();
            if (text) {typeText(text); SDL_free(text);}
        }
        return true;
    }
    switch (key) {
        case SDLK_ESCAPE: interrupt=1; break;
        case SDLK_F1: case SDLK_F3: case SDLK_F5: case SDLK_F7:
            keys.push_back(0x85+(key-SDLK_F1)/2+((mods&KMOD_SHIFT)?4:0));
            break;
        case SDLK_F9:
            if (!e.key.repeat) {
                directKeyboard=false;
                joystickMode=!joystickMode;
                releaseKeys();
            }
            break;
        case SDLK_F10:
            if (!e.key.repeat) {
                deck::cancel();
                deck::sync();
                tv::visible=!tv::visible;
                redraw=true;
                SDL_RenderSetLogicalSize(SDL_GetRenderer(window),tv::visible ? tv::W : width,
                                         tv::visible ? deck::fullHeight : height);
            }
            break;
        case SDLK_RETURN: case SDLK_KP_ENTER: keys.push_back(13); break;
        case SDLK_DELETE: case SDLK_BACKSPACE: keys.push_back(20); break;
        case SDLK_INSERT: keys.push_back(148); break;
        case SDLK_LEFT: keys.push_back(157); break;
        case SDLK_RIGHT: keys.push_back(29); break;
        case SDLK_UP: keys.push_back(145); break;
        case SDLK_DOWN: keys.push_back(17); break;
        case SDLK_HOME: keys.push_back((mods&KMOD_SHIFT) ? 147 : 19); break;
    }
    return true;
}

static bool onScreen(const std::string& text) {
    std::string codes;
    for (unsigned char c:text) codes+=char(c&63);
    return std::search(memory+1024,memory+2024,codes.begin(),codes.end())!=memory+2024;
}

#ifdef TEST_KEYBOARD
#include "../tests/keyboard.hxx"
#elif defined(TEST_SNAKE)
#include "../tests/snake.hxx"
#elif defined(TEST_T2048)
#include "../tests/t2048.hxx"
#elif defined(TEST_ROCKET)
#include "../tests/rocket.hxx"
#elif defined(TEST_SHOOTER)
#include "../tests/shooter.hxx"
#elif defined(TEST_SCROLL)
#include "../tests/scroll.hxx"
#elif defined(TEST_QUEEN)
#include "../tests/queen.hxx"
#endif

#include "benchmark.hxx"

int main(int argc,char **argv) {
    const char *filter=std::getenv("NTV64_PAL");
    bool analog=filter && !strcmp(filter,"1");
    bool smoke=argc==2 && !strcmp(argv[1],"--smoke");
    bool bench=argc==2 && !strcmp(argv[1],"--benchmark");
    if (argc>3 || (argc>=2 && !smoke && !bench && argv[1][0]=='-')) {
        fprintf(stderr,"Usage: monitor [program.bas | program.prg | cartridge.crt | disk.d64 [name] | disk.g64 | --smoke | --benchmark]\n");
        return argc==2 && !strcmp(argv[1],"--help") ? 0 : 1;
    }
    vic::capture=true;
    videoChoice::start(argc>=2 && !smoke && !bench ? argv[1] : nullptr);
    reset();
    if (bench) return benchmark(analog);
    if (argc>=2 && !smoke && !loadProgram(argv[1],argc==3 ? argv[2] : nullptr)) return 1;
    // Only the game launcher supplies this per-process input profile.
    const char *profile=smoke ? nullptr : std::getenv("NTV64_MENU");
    bool serial=profile && !strncmp(profile,"serial-",7);
    if (serial) {
        profile+=7;
        typeText("LOAD\"*\",8,1\n");
    }
    auto applyProfile=[&] {
        if (!profile) return;
        directKeyboard=!strcmp(profile,"matrix");
        if (!strcmp(profile,"text")) joystickMode=false;
        if (!strcmp(profile,"joy")) joystickMode=true;
    };
    if (!serial) applyProfile();
    SDL_SetMainReady();
    if (SDL_Init(SDL_INIT_VIDEO)) {fprintf(stderr,"%s\n",SDL_GetError()); return 1;}
    atexit(SDL_Quit);
    atexit([]{audio.reset();});
    SDL_Rect area{0,0,1024,768};
    SDL_GetDisplayUsableBounds(0,&area);
    float scale=std::min({1.f,area.w*.94f/tv::W,(area.h-60.f)/deck::fullHeight});
    auto w=SDL_CreateWindow(windowTitle().c_str(),SDL_WINDOWPOS_CENTERED,SDL_WINDOWPOS_CENTERED,
        int(tv::W*scale),int(deck::fullHeight*scale),SDL_WINDOW_RESIZABLE|SDL_WINDOW_ALLOW_HIGHDPI);
    std::unique_ptr<SDL_Window,decltype(&SDL_DestroyWindow)> window(w,SDL_DestroyWindow);
    SDL_SetHint(SDL_HINT_RENDER_SCALE_QUALITY,"nearest");
    auto r=w ? SDL_CreateRenderer(w,-1,0) : nullptr;
    // Destroy the renderer and its textures before the window on every
    // return path, including failed initialization and headless tests.
    std::unique_ptr<SDL_Renderer,decltype(&SDL_DestroyRenderer)> renderer(r,SDL_DestroyRenderer);
    auto t=r ? SDL_CreateTexture(r,SDL_PIXELFORMAT_RGB888,SDL_TEXTUREACCESS_STREAMING,width,height) : nullptr;
    SDL_SetHint(SDL_HINT_RENDER_SCALE_QUALITY,"linear");
    frame=r ? SDL_CreateTexture(r,SDL_PIXELFORMAT_ARGB8888,SDL_TEXTUREACCESS_STATIC,tv::W,tv::H) : nullptr;
    deck::texture=r ? SDL_CreateTexture(r,SDL_PIXELFORMAT_RGB888,SDL_TEXTUREACCESS_STATIC,tv::W,deck::H) : nullptr;
    if (!t || !frame || !deck::texture || SDL_SetTextureBlendMode(frame,SDL_BLENDMODE_BLEND) ||
        !tv::refresh(frame) || SDL_RenderSetLogicalSize(r,tv::W,deck::fullHeight)) {
        fprintf(stderr,"Display: %s\n",SDL_GetError()); return 1;
    }
#ifdef TEST_KEYBOARD
    return testKeyboard(w,t);
#endif
#ifdef NTV64_PI
    panel::GPIO gpio;
    panel::Controls controls;
    const char *swap=std::getenv("NTV64_SWAP_PORTS");
    bool swapPorts=swap && !strcmp(swap,"1");
    const char *full=std::getenv("NTV64_FULLSCREEN");
    if (!smoke && full && !strcmp(full,"1") && SDL_SetWindowFullscreen(w,SDL_WINDOW_FULLSCREEN_DESKTOP)) {
        fprintf(stderr,"Fullscreen: %s\n",SDL_GetError());
        return 1;
    }
    if (!smoke && !gpio.start()) {perror("Cannot claim Pi GPIO"); return 1;}
#endif
    SDL_StartTextInput();
    bool showedKeyboard=false;
    unsigned start=SDL_GetTicks(),next=start;
    int stage=0;
    unsigned changed=0;
    while (true) {
        SDL_Event e;
        while (SDL_PollEvent(&e)) {
            if (profile && e.type==SDL_KEYDOWN && e.key.keysym.sym==SDLK_F8) return 0;
            if (handle(e,w)) continue;
#if defined(TEST_SNAKE) || defined(TEST_T2048) || defined(TEST_ROCKET) || defined(TEST_SHOOTER) || defined(TEST_SCROLL) || defined(TEST_QUEEN)
            return 1;
#else
            return smoke ? 1 : 0;
#endif
        }
#ifdef NTV64_PI
        if (!smoke) {
            unsigned bits;
            bool busy=drive::enabled() && drive::writing();
            bool light=drive::enabled() && (drive::mechanism.r[0]&8);
            if (!gpio.readPins(bits) || !gpio.leds(panel::power|(light ? panel::activity : 0))) {
                perror("Pi GPIO");
                return 1;
            }
            auto action=controls.update(bits,SDL_GetTicks(),swapPorts,busy,physicalJoystick);
            if (action==panel::Action::shutdown) return panel::shutdownExit;
            if (action==panel::Action::reset) {
                if (profile) return 0;
                resetMonitor(w);
            }
        }
#endif
        if (showedKeyboard!=directKeyboard) {
            showedKeyboard=directKeyboard;
            SDL_SetWindowTitle(w,windowTitle().c_str());
        }
        if (!waiting || !keys.empty() || interrupt) {
            runSlice();
            if (waiting && serial) {
                // A G64 needs a real serial LOAD. Wait for the editor
                // before queuing RUN so loading cannot consume the keys.
                serial=false;
                typeText("RUN\n");
                applyProfile();
            } else if (waiting && joystickMode) {
                joystickMode=false;
                releaseKeys();
            }
        }
        unsigned now=SDL_GetTicks();
        if (int(now-next)>=0) {
            // A PAL frame outlasts this interval. Convert each picture once,
            // except at READY where the live screen is drawn from RAM.
            static auto shown=vic::frames;
            static bool live=true;
            bool fresh=redraw || waiting || live || !vic::frames || shown!=vic::frames;
            if (fresh) raster((now/400)%2==0);
            shown=vic::frames;
            live=waiting;
            if (present(r,t,analog,fresh)<0) {
                fprintf(stderr,"%s\n",SDL_GetError()); return 1;
            }
#ifdef TEST_SNAKE
            testSnake(w,now-start);
#elif defined(TEST_T2048)
            test2048(w,now-start);
#elif defined(TEST_ROCKET)
            testRocket(w,now-start);
#elif defined(TEST_SHOOTER)
            testShooter(w,now-start);
#elif defined(TEST_SCROLL)
            testScroll(w,now-start);
#elif defined(TEST_QUEEN)
            testQueen(w,now-start);
#endif
            next=now+16;
            if (smoke && waiting) {
                if (!stage && onScreen("38911 BASIC BYTES FREE") && onScreen("READY.")) {
                    SDL_Event fast{};
                    fast.type=SDL_KEYDOWN;
                    fast.key.keysym.sym=SDLK_PAGEDOWN;
                    handle(fast,w);
                    if (!audio.warping()) return 1;
                    fast.type=SDL_KEYUP;
                    handle(fast,w);
                    if (audio.warping()) return 1;
                    fast.type=SDL_KEYDOWN;
                    handle(fast,w);
                    fast.type=SDL_WINDOWEVENT;
                    fast.window.event=SDL_WINDOWEVENT_FOCUS_LOST;
                    handle(fast,w);
                    if (audio.warping() || !keys.empty()) return 1;
                    SDL_Event input{};
                    input.type=SDL_TEXTINPUT;
                    strcpy(input.text.text,"print 6*8");
                    handle(input,w);
                    input.type=SDL_KEYDOWN;
                    input.key.keysym.sym=SDLK_BACKSPACE;
                    handle(input,w);
                    typeText("7\nPOKE 53280,2\n");
                    ++stage;
                } else if (stage==1 && onScreen(" 42 ") && pixels[0]==palette[2]) {
                    SDL_Event test{};
                    test.type=SDL_MOUSEBUTTONDOWN;
                    test.button.x=tv::panel;
                    for (int i=0;i<2;++i) {
                        test.button.y=tv::knobs[i];
                        test.button.button=SDL_BUTTON_LEFT;
                        handle(test,w);
                        if (tv::level[i]!=1) return 1;
                        test.button.button=SDL_BUTTON_RIGHT;
                        handle(test,w);
                        if (tv::level[i]!=0) return 1;
                    }
                    test={};
                    test.type=SDL_KEYDOWN;
                    test.key.keysym.sym=SDLK_F10;
                    handle(test,w);
                    if (tv::visible) return 1;
                    changed=now;
                    ++stage;
                } else if (stage==2 && now-changed>150) {
                    SDL_Event test{};
                    test.type=SDL_KEYDOWN;
                    test.key.keysym.sym=SDLK_F10;
                    handle(test,w);
                    if (!tv::visible) return 1;
                    test.key.keysym.sym=SDLK_F11;
                    handle(test,w);
                    changed=now;
                    ++stage;
                } else if (stage==3 && now-changed>500 && (SDL_GetWindowFlags(w)&SDL_WINDOW_FULLSCREEN)) {
                    SDL_Event test{};
                    test.type=SDL_KEYDOWN;
                    test.key.keysym.sym=SDLK_F11;
                    handle(test,w);
                    changed=now;
                    ++stage;
                } else if (stage==4 && now-changed>500 && !(SDL_GetWindowFlags(w)&SDL_WINDOW_FULLSCREEN)) {
                    puts("C64 monitor smoke test passed.");
                    return 0;
                }
            }
        }
        if (smoke && now-start>6000) {
            fprintf(stderr,"Monitor timeout at stage %d, PC $%04X\n",stage,cpu.pc);
            return 1;
        }
        if (waiting && keys.empty()) SDL_Delay(6);
    }
}
