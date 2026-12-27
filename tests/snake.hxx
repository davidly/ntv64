// Test the upstream Snake64 PRG through the SDL event handler. Observe the
// same screen and color RAM as the renderer, without writing game state.
static void testSnake(SDL_Window *window, unsigned ms) {
    enum Phase { start, paused, resumed, left, right, seek, coast, crashed, restart };
    static Phase phase=start;
    static unsigned since=0;
    static int last=499;
    const uint8_t *screen=memory+1024;
    auto find=[&](int code) {
        return int(std::find(screen,screen+960,code)-screen);
    };
    int head=find(87), food=find(90);
    auto check=[&](bool ok,const char *what) {
        if (!ok) {
            fprintf(stderr,"Snake: %s at %u ms, stage %d, head %d, food %d\n",
                    what,ms,int(phase),head,food);
            exit(1);
        }
    };
    auto press=[&](char c) {
        SDL_Event event{};
        if (c=='\r') {
            event.type=SDL_KEYDOWN;
            event.key.windowID=SDL_GetWindowID(window);
            event.key.state=SDL_PRESSED;
            event.key.keysym.sym=SDLK_RETURN;
        } else {
            event.type=SDL_TEXTINPUT;
            event.text.windowID=SDL_GetWindowID(window);
            event.text.text[0]=c;
        }
        check(handle(event,window),"handle key");
    };
    check(ms<25000,"timeout");
    if (phase==crashed) {
        if (ms-since>2300) { press(' '); phase=restart; }
        return;
    }
    if (head==960) {
        if (phase==coast && screen[last]==86) {
            check(last%40==0 || last%40==39 || last<40 || last>=920,"wall collision");
            puts("Wall collision");
            phase=crashed;
            since=ms;
        }
        return; // A frame can fall between clearing and drawing the head.
    }
    if (phase==restart) {
        check(head==499 && screen[999]==177,"new round");
        puts("Snake passed: restarted with length 1");
        exit(0);
    }
    if (phase==start) {
        check(head==499 && screen[999]==177 && food<960,"starting board");
        check((memory[0xd800+food]&15)!=(memory[0xd021]&15),"visible food");
        press('\r');
        phase=paused;
        since=ms;
        return;
    }
    if (phase==paused) {
        check(head==499,"pause");
        if (ms-since>650) { press('\r'); phase=resumed; }
        return;
    }
    if (head==last) return;
    int delta=head-last;
    last=head;
    if (phase==resumed) {
        check(head==500,"resume");
        puts("Pause and resume");
        press('z');
        phase=left;
        return;
    }
    if (phase==left) {
        check(head==460,"left turn");
        press('/');
        phase=right;
        return;
    }
    if (phase==right) {
        check(head==461,"right turn");
        puts("Left and right turns");
        phase=seek;
    }
    if (phase!=seek) return;
    if (screen[999]==178) {
        check(find(81)<960 && food<960,"body and replacement food");
        puts("Ate food, grew, length counter changed to 2");
        phase=coast;
        return;
    }
    // Steer toward the actual randomly placed food. If directly behind,
    // turn onto an adjacent row or column before reversing direction.
    int direction=delta==1 ? 0 : delta==40 ? 1 : delta==-1 ? 2 : 3;
    int dx=food%40-head%40,dy=food/40-head/40;
    int horizontal=dx>0 ? 0 : 2,vertical=dy>0 ? 1 : 3;
    if ((direction%2==0 && dx && horizontal==direction) ||
        (direction%2==1 && dy && vertical==direction)) return;
    int next=direction%2==0 ? (dy ? vertical : (head<40 ? 1 : 3))
                            : (dx ? horizontal : (head%40 ? 2 : 0));
    press((next+4-direction)%4==1 ? '/' : 'z');
}
