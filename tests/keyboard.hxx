// Drive the normal SDL handler, then scan the CIA through 6510 instructions.
static int testKeyboard(SDL_Window *w,SDL_Texture *screen) {
    auto key=[&](SDL_Keycode code,bool down=true) {
        SDL_Event e{};
        e.type=down ? SDL_KEYDOWN : SDL_KEYUP;
        e.key.keysym.sym=code;
        handle(e,w);
    };
    auto scan=[](int port,int select) {
        // Configure the driving side as outputs and the sensing side as inputs.
        uint8_t program[]={
            0xa9,255,0x8d,uint8_t(2+port),0xdc,
            0xa9,0,0x8d,uint8_t(3-port),0xdc,
            0xa9,uint8_t(select),0x8d,uint8_t(port),0xdc,
            0xad,uint8_t(1-port),0xdc
        };
        memcpy(memory+0xc000,program,sizeof program);
        cpu.pc=0xc000;
        cpu.fInterruptDisable=true;
        // A display fetch can extend the probe beyond 22 system clocks.
        for (int i=0;i<7;++i) cpu.emulate(1);
        return uint8_t(~cpu.a);
    };
    auto check=[](bool ok,const char *name,int index=-1){
        if (!ok) {
            fprintf(stderr,"Keyboard failure: %s (%d)\n",name,index);
            exit(1);
        }
    };
#ifndef NTV64_NO_FIRMWARE
    while (!waiting) runSlice();
#endif
    SDL_Event toggle{};
    toggle.type=SDL_KEYDOWN;
    toggle.key.keysym.sym=SDLK_RETURN;
    toggle.key.keysym.mod=KMOD_GUI;
    joystickMode=true;
    handle(toggle,w);
    check(SDL_GetWindowFlags(w)&SDL_WINDOW_FULLSCREEN,"Command+Return fullscreen");
    toggle.key.repeat=1;
    handle(toggle,w);
    check(SDL_GetWindowFlags(w)&SDL_WINDOW_FULLSCREEN,"ignore fullscreen repeat");
    key(SDLK_F11);
    check(!(SDL_GetWindowFlags(w)&SDL_WINDOW_FULLSCREEN),"F11 windowed");
    check(keys.empty() && !matrix[0] && !joystick[0],"fullscreen input isolation");
    joystickMode=false;
    SDL_Event penClick{};
    penClick.type=SDL_MOUSEBUTTONDOWN;
    penClick.button.button=SDL_BUTTON_LEFT;
    penClick.button.x=tv::tube.x+tv::tube.w/2;
    penClick.button.y=tv::tube.y+tv::tube.h/2;
    handle(penClick,w);
    check(vic::pen.aim==151*63+35 && vic::pen.aimX==92,"pen coordinates");
    vic::pen.aim=-1;
    pixels.fill(0);
    pixels[width+10]=0xff0000;
    palDisplay();
    check(pixels[10]==0 && pixels[width+9]!=0 && pixels[2*width+10]!=0 &&
          pixels[3*width+10]==0 && pixels[width-1]==0,"PAL line delay");
    pixels.fill(0xffffff);
    palDisplay();
    check(pixels.front()==0xffffff && pixels.back()==0xffffff,"PAL flat field");
    auto draw=[&] { return present(SDL_GetRenderer(w),screen,false); };
    check(draw()==1 && draw()==0,"reuse unchanged screen");
    pixels.back()^=1;
    check(draw()==1 && draw()==0,"last pixel update");
    deck::hover=1;
    check(draw()==1 && draw()==0,"keyboard-only update");
    deck::hover=-1;
    check(draw()==1,"keyboard hover cleared");
    SDL_Event expose{};
    expose.type=SDL_WINDOWEVENT;
    expose.window.event=SDL_WINDOWEVENT_EXPOSED;
    handle(expose,w);
    check(draw()==1 && draw()==0,"window exposed");
    key(SDLK_F10);
    check(draw()==1 && draw()==0,"hide cabinet");
    key(SDLK_F10);
    check(draw()==1,"show cabinet");
    auto mouse=[&](int id,int dx=0,int dy=22,bool hold=false) {
        auto k=std::find_if(deck::caps.begin(),deck::caps.end(),[&](auto& c){ return c.id==id; });
        check(k!=deck::caps.end(),"missing key",id);
        SDL_Event e{};
        e.type=SDL_MOUSEBUTTONDOWN;
        e.button.button=SDL_BUTTON_LEFT;
        e.button.x=k->x+k->w/2+dx;
        e.button.y=tv::H+k->y+dy;
        handle(e,w);
        check(deck::pressed==id,"key hit",id);
        if (!hold) {
            e.type=SDL_MOUSEBUTTONUP;
            handle(e,w);
        }
    };
#ifndef NTV64_NO_FIRMWARE
    // Mix normal host typing and clicks to enter PRINT 6*7 in BASIC.
    SDL_Event text{};
    text.type=SDL_TEXTINPUT;
    strcpy(text.text.text,"print ");
    handle(text,w);
    mouse(19); mouse(49); mouse(24); mouse(1);
    unsigned start=SDL_GetTicks();
    do {
        runSlice();
        check(SDL_GetTicks()-start<3000,"clicked BASIC command");
    } while (!waiting);
    check(onScreen(" 42 "),"mixed typing and clicks");
    mouse(10,-15,50); mouse(10,15,50); // Commodore+A and Shift+A
    mouse(61); mouse(10); mouse(15); mouse(10);
    mouse(59,14); mouse(8,0,50); mouse(4,0,50); // quote, red, F2
    mouse(deck::lock); mouse(10); mouse(deck::lock); mouse(10);
    check(keys==std::deque<uint8_t>{0xb0,0xc1,0xb0,0xc1,34,28,137,0xc1,65},"key legends");
    keys.clear();
    // Check the two graphic legends and shifted punctuation against
    // the ROM tables independently of the mouse hit testing.
    for (int id=0;id<64;++id) {
        if (deck::modifier(id) || id==63) continue;
        for (int mod:{15,61,58}) {
            auto expected=kernalRom[(mod==15 ? 0xbc2 : mod==61 ? 0xc03 : 0xc78)+id];
            mouse(mod);
            mouse(id);
            check(expected==255 ? keys.empty() : keys.size()==1 && keys.front()==expected,
                  "one-shot modifier",id);
            keys.clear();
        }
        int shifted=kernalRom[0xbc2+id], cbm=kernalRom[0xc03+id];
        if (cbm>160 && cbm<=223 && cbm!=shifted) {
            mouse(id,-15,50);
            check(keys.size()==1 && keys.front()==cbm,"left graphic",id);
            keys.clear();
        }
        if (shifted>160 && shifted<=223 && id!=60) {
            mouse(id,15,50);
            check(keys.size()==1 && keys.front()==shifted,"right graphic",id);
            keys.clear();
        }
    }
    auto previousPC=cpu.pc;
    auto previousSP=cpu.sp;
    mouse(deck::restore);
    check(!waiting && cpu.nmiPending && cpu.pc==previousPC,"RESTORE request");
    auto clocks=cpu.emulate(1);
    check(clocks>=7 && !cpu.nmiPending && cpu.sp==uint8_t(previousSP-3),"RESTORE entry");
    check(memory[0x100+previousSP]==(previousPC>>8) &&
          memory[0x100+uint8_t(previousSP-1)]==uint8_t(previousPC),"RESTORE return PC");
    check(cpu.pc==(memory[0xfffa]+256*memory[0xfffb]) && !waiting,"RESTORE NMI");
    reset();
    while (!waiting) runSlice();
#endif
    key(SDLK_F12);
    for (int id=0;id<64;++id) {
        mouse(id,0,24,true);
        check(scan(0,255^(1<<(id/8)))==(1<<(id%8)),"mouse switch",id);
        releaseKeys();
    }
    key(SDLK_a);
    mouse(10);
    check(scan(0,0xfd)==4,"mouse release preserves physical A");
    key(SDLK_a,false);
    mouse(15); mouse(10,0,22,true);
    check(scan(0,0xfd)==132,"latched shift plus A");
    SDL_Event up{};
    up.type=SDL_MOUSEBUTTONUP;
    up.button.button=SDL_BUTTON_LEFT;
    handle(up,w);
    check(scan(0,0)==0,"release outside keyboard");
#ifndef NTV64_NO_FIRMWARE
    puts("On-screen keyboard passed: BASIC, symbols, modifiers, RESTORE and 64 switches");
    // Independent expected host keys indexed by unshifted PETSCII code.
    auto host=[](int c)->SDL_Keycode {
        if (c>='A' && c<='Z') return c+32;
        switch(c) {
        case 0x14:return SDLK_BACKSPACE;
        case 0x1d:return SDLK_RIGHT;
        case 0x11:return SDLK_DOWN;
        case 0x13:return SDLK_HOME;
        case 0x85:return SDLK_F1;
        case 0x86:return SDLK_F3;
        case 0x87:return SDLK_F5;
        case 0x88:return SDLK_F7;
        case 2:return SDLK_LALT;
        case 3:return SDLK_ESCAPE;
        case 4:return SDLK_TAB;
        case '+':return SDLK_EQUALS;
        case ':':return SDLK_QUOTE;
        case '@':return SDLK_LEFTBRACKET;
        case '*':return SDLK_RIGHTBRACKET;
        case '=':return SDLK_END;
        case '^':return SDLK_PAGEUP;
        case '_':return SDLK_BACKQUOTE;
        default:return c;
        }
    };
    for (int i=0;i<64;++i) {
        int c=memory[0xeb81+i];
        SDL_Keycode k=c==1 ? (i==15 ? SDLK_LSHIFT : SDLK_RSHIFT) : host(c);
        key(k);
        for (int j=0;j<8;++j) {
            check(scan(0,~(1<<j))==(j==i/8 ? 1<<(i%8) : 0),"forward",i);
            check(scan(1,~(1<<j))==(j==i%8 ? 1<<(i/8) : 0),"reverse",i);
        }
        key(k,false);
        check(scan(0,0)==0 && scan(1,0)==0,"release",i);
    }
#endif
    key(SDLK_UP);
    key(SDLK_DOWN);
    check(scan(0,0)==128 && scan(0,0xfd)==128,"shifted cursor");
    key(SDLK_UP,false);
    check(scan(0,0xfd)==0 && scan(0,0xfe)==128,"overlapping cursor");
    key(SDLK_DOWN,false);
    key(SDLK_LSHIFT);
    key(SDLK_F2);
    check(scan(0,0xfe)==16 && scan(0,0xfd)==128,"F2");
    key(SDLK_F2,false);
    check(scan(0,0xfd)==128,"physical shift");
    key(SDLK_LSHIFT,false);
    key(SDLK_a);
    key(SDLK_w);
    key(SDLK_d);
    check(scan(0,0xfb)==6,"three-key ghosting");
    check(!joystick[0] && !joystick[1] && keys.empty(),"direct input isolation");
    joystick[0]=4;
    check(scan(0,255)==6,"joy 2 through ghosted keyboard");
    joystick[0]=0;
    joystick[1]=2;
    check(scan(1,255)==6,"joy 1 through ghosted keyboard");
    joystick[1]=0;
    SDL_Event focus{};
    focus.type=SDL_WINDOWEVENT;
    focus.window.event=SDL_WINDOWEVENT_FOCUS_LOST;
    handle(focus,w);
    check(scan(0,0)==0,"focus loss");
    key(SDLK_CAPSLOCK);
    key(SDLK_CAPSLOCK,false);
    check(scan(0,0xfd)==128,"shift lock");
    key(SDLK_F12);
    check(scan(0,0)==0,"mode change");
    key(SDLK_F9);
    key(SDLK_w);
    check(scan(1,255)==1,"joystick port 2");
    key(SDLK_w,false);
    key(SDLK_SPACE);
    check(scan(0,255)==16,"joystick port 1");
    puts("Keyboard passed: 64 mouse switches, chords, focus and joysticks");
#ifndef NTV64_NO_FIRMWARE
    releaseKeys();
    reset();
    check(loadProgram("keyboard.bas"),"load keyboard demo");
    auto until=[&](auto ready,const char *name) {
        unsigned start=SDL_GetTicks();
        while (!ready()) {
            check(SDL_GetTicks()-start<5000,name);
            runSlice();
        }
    };
    until([]{return memory[1354+7*40+7]==46;},"draw BASIC grid");
    key(SDLK_F12);
    key(SDLK_a);
    until([]{return memory[1354+40+2]==42;},"A pressed in BASIC");
    key(SDLK_a,false);
    until([]{return memory[1354+40+2]==46;},"A released in BASIC");
    key(SDLK_ESCAPE);
    until([]{return waiting;},"RUN/STOP");
    check(onScreen("RESTORE TEXT INPUT"),"demo exit");
    puts("BASIC matrix demo passed");
#endif
    for (auto mod:{KMOD_CTRL,KMOD_GUI}) {
        bool before=vic::ntsc;
        directKeyboard=mod==KMOD_GUI;
        joystickMode=!directKeyboard;
        SDL_Event e{};
        e.type=SDL_KEYDOWN;
        e.key.keysym.sym=SDLK_r;
        e.key.keysym.mod=mod|KMOD_SHIFT;
        handle(e,w);
        check(vic::ntsc!=before && !directKeyboard && !vic::frames,"video reset");
        check(strstr(SDL_GetWindowTitle(w),before ? "PAL" : "NTSC"),"video title");
        e.key.repeat=1;
        handle(e,w);
        check(vic::ntsc!=before,"ignore repeated video shortcut");
        e.key.repeat=0;
        e.key.keysym.mod=mod;
        handle(e,w);
        check(vic::ntsc!=before,"ordinary reset retains video mode");
    }
    puts("PAL/NTSC monitor shortcut and title passed");
    // The freezer shortcut must bypass joystick fire and matrix F.
    for (auto mod:{KMOD_CTRL,KMOD_GUI}) {
        cart::hardware=cart::ActionReplay;
        cart::reset();
        joystickMode=true;
        directKeyboard=mod==KMOD_GUI;
        SDL_Event e{};
        e.type=SDL_KEYDOWN;
        e.key.keysym.sym=SDLK_f;
        e.key.keysym.mod=mod;
        auto before=joystick[0];
        handle(e,w);
        check(cart::nmiPending && cart::mode==cart::Ultimax && joystick[0]==before,"freeze");
        cart::reset();
        e.key.repeat=1;
        handle(e,w);
        check(!cart::nmiPending,"freeze auto-repeat");
    }
    return 0;
}
