// Observe the unmodified Rocket Lander PRG. Only SDL key events drive play.
static void testRocket(SDL_Window *w,unsigned ms) {
    enum Stage { title, solo, launch, priority, drift, thrust, landing, restart };
    static Stage stage=title;
    static unsigned since=0;
    static unsigned long long launchFrame=0;
    static bool separated=false;
    auto check=[&](bool ok,const char *operation){
        if (ok) return;
        fprintf(stderr,"Rocket Lander: %s, stage %d, PC $%04x, %u ms\n",operation,stage,cpu.pc,ms);
        exit(1);
    };
    auto key=[&](SDL_Keycode code,bool pressed){
        SDL_Event event{};
        event.type=pressed?SDL_KEYDOWN:SDL_KEYUP;
        event.key.keysym.sym=code;
        handle(event,w);
    };
    auto v=memory+0xd000;
    auto shipVisible=[&](int i){
        int x=v[2*i]+((v[16]&(1<<i))?256:0)-24;
        int y=v[2*i+1]-50;
        if (x<0 || x+24>320 || y<0 || y+21>200) return false;
        int dots=0;
        for (int row=0;row<21;++row) for (int col=0;col<24;++col)
            if (pixels[(y+36+row)*width+x+32+col]==palette[v[39+i]&15]) ++dots;
        return dots>=20;
    };
    check(ms<22000,"timeout");
    switch(stage) {
    case title:
        if (!onScreen("BOTH PLAYERS") || !onScreen("PILOT 2") || memory[1061]<48) return;
        check(joystickMode && v[21]==15,"sprites and joystick mode");
        key(SDLK_w,true);
        since=ms;
        stage=solo;
        break;
    case solo:
        if (ms-since<250) return;
        check(onScreen("BOTH PLAYERS"),"one joystick must not start the game");
        key(SDLK_UP,true);
        stage=launch;
        break;
    case launch:
        if (v[0]!=29 || v[2]!=29 || onScreen("BOTH PLAYERS")) return;
        key(SDLK_w,false);
        key(SDLK_UP,false);
        // Live registers can change while the completed image still
        // shows the title. Allow one full raster after launch.
        launchFrame=vic::frames;
        stage=priority;
        break;
    case priority:
        if (vic::frames<launchFrame+2) return;
        check(v[0]==29 && v[2]==29 && shipVisible(0),"initial sprite priority");
        puts("Two-player launch passed");
        stage=drift;
        break;
    case drift:
        if (v[0]<=29) return;
        key(SDLK_f,true);
        key(SDLK_SPACE,true);
        key(SDLK_RIGHT,true);
        stage=thrust;
        break;
    case thrust:
        if (memory[2040]==131 && memory[2041]==133 &&
            shipVisible(0) && shipVisible(1) && (memory[0xd404]&1))
            separated=true;
        // Release after 55 ticks of fuel consumption, independent of host FPS.
        if (memory[0xc029]>200) return;
        check(separated && memory[0xc02a]<=200,"steering, flames, fuel and SID gate");
        key(SDLK_f,false);
        key(SDLK_SPACE,false);
        key(SDLK_RIGHT,false);
        puts("Steering, both ships and thrust passed");
        stage=landing;
        break;
    case landing:
        if (!onScreen("BOTH PLAYERS") || !onScreen("PILOT 2") || memory[1061]<48) return;
        check(memory[1037]=='1' && memory[1061]=='1',"right pad scores");
        check(!(memory[0xd404]&1),"thrust off");
        puts("Both pilots landed and scored one point");
        key(SDLK_s,true);
        key(SDLK_DOWN,true);
        stage=restart;
        break;
    case restart:
        if (onScreen("BOTH PLAYERS") || memory[1986]!=49 || v[0]!=29) return;
        check(memory[1037]=='0' && memory[1061]=='0',"clear scores");
        check(memory[0xc029]==255 && memory[0xc02a]==255,"refill fuel");
        puts("Rocket Lander restart passed");
        exit(0);
    }
}
