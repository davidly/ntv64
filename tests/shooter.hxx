// Drive Space Shooter through the monitor's normal joystick mapping.
static void testShooter(SDL_Window *w,unsigned ms) {
    static int stage=0;
    auto v=memory+0xd000;
    auto key=[&](SDL_Keycode code,bool down){
        SDL_Event event{};
        event.type=down ? SDL_KEYDOWN : SDL_KEYUP;
        event.key.keysym.sym=code;
        handle(event,w);
    };
    if (ms>25000) {
        fprintf(stderr,"Space Shooter timed out at stage %d, x=%d, colors=%d/%d/%d\n",
                stage,v[0],v[37],v[39],v[38]);
        exit(1);
    }
    if (vic::rasterEnabled() && stage>0) {
        // Count distinct sprite silhouettes in the five bands of a single
        // frame. Narrow gaps within a ship belong to the same object.
        auto objects=[](int top) {
            int count=0,last=-20;
            for (int x=0;x<320;++x) {
                for (int y=top;y<top+21;++y) {
                    if (!vic::completed()[(y+vic::top)*vic::width+x+vic::left]) continue;
                    if (x-last>10) ++count;
                    last=x;
                    break;
                }
            }
            return count;
        };
        if (stage==1 && onScreen("LIVES:03") && objects(10)==4 && objects(40)==3 &&
            objects(70)==4 && objects(100)==3 && objects(179)==1) {
            puts("Space Shooter passed: 14 aliens and one ship in the same frame");
            key(SDLK_a,true);
            stage=2;
        }
        if (stage==2 && onScreen("SCORE:") && !onScreen("SCORE:000000")) {
            puts("Multiplexed Space Shooter scoring passed");
            exit(0);
        }
        return;
    }
    switch(stage) {
    case 0:
        if (ms<450 || !joystickMode || !onScreen("LIVES:00")) return;
        key(SDLK_f,true);
        ++stage;
        break;
    case 1: {
        if (!onScreen("LIVES:03") || v[21]!=255 || v[28]!=31 || v[0]!=175 || v[1]!=229) return;
        // Check all three ship colors in the actual rendered frame.
        for (int reg : {37,39,38}) {
            int count=0;
            for (int y=0;y<21;++y) for (int x=0;x<24;++x)
                if (pixels[(v[1]-50+36+y)*width+v[0]-24+32+x]==palette[v[reg]&15]) ++count;
            if (count<2) return;
        }
        key(SDLK_a,true);
        ++stage;
        break;
    }
    case 2:
        if (v[0]>107) return;
        key(SDLK_a,false);
        key(SDLK_d,true);
        ++stage;
        break;
    case 3:
        if (v[0]<225) return;
        key(SDLK_d,false);
        ++stage;
        break;
    case 4:
        if (!onScreen("SCORE:") || onScreen("SCORE:000000")) return;
        puts("Space Shooter passed: mixed sprites, ship colors, steering and scoring");
        exit(0);
    }
}
