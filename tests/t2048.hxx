// Observe the unmodified PRG at the input loop. Addresses are from ACME's
// symbol map for rmsk2/c64_2048 69a45d4. All moves go through the GUI.
static void test2048(SDL_Window *window,unsigned ms) {
    enum Stage { title, animation, silent, sound, opening, move, undo, play, again, quit, done };
    static Stage stage=title;
    static unsigned since=0, moves=0, seed=101;
    static uint8_t initialColor;
    static std::array<uint8_t,19> original;
    auto check=[&](bool ok,const char *what) {
        if (ok) return;
        fprintf(stderr,"T2048: %s, stage %d, PC $%04X, %u inputs\n",what,int(stage),cpu.pc,moves);
        exit(1);
    };
    auto key=[&](int code) {
        SDL_Event event{};
        if (code>127) {
            event.type=SDL_KEYDOWN;
            event.key.keysym.sym=code;
        } else {
            event.type=SDL_TEXTINPUT;
            event.text.text[0]=char(code);
        }
        check(handle(event,window),"input");
        since=ms;
    };
    check(ms<90000,"timeout");
    // D018 bit 0 reads high and is not part of either address.
    int pointers=memory[0xd018]&0xfe;
    if (stage==done) {
        if (!waiting) return;
        check(onScreen("READY.") && pointers==0x14 &&
              memory[0x314]==0x31 && memory[0x315]==0xea,"restore KERNAL");
        puts("New game, quit and return to BASIC passed");
        exit(0);
    }
    if (!keys.empty() || memory[198] || ms-since<32) return;
    if (!(cpu.pc==0xffe4 || (cpu.pc>=0xf13e && cpu.pc<=0xf157) ||
          (cpu.pc>=0x995 && cpu.pc<=0x99c))) return;
    const auto score=memory+0x9e2;
    const auto board=memory+0x9e5;
    int tiles=16-std::count(board,board+16,0);
    switch (stage) {
        case title:
            check(onScreen("START GAME") && pointers==0x1c,"RAM font title");
            initialColor=memory[0xd80a];
            stage=animation;
            break;
        case animation:
            if (memory[0xd80a]==initialColor) return;
            puts("Title and IRQ color animation passed");
            key(SDLK_F5);
            stage=silent;
            break;
        case silent:
            check(onScreen("SOUND OFF"),"sound off");
            key(SDLK_F5);
            stage=sound;
            break;
        case sound:
            check(onScreen("SOUND ON"),"sound on");
            key(SDLK_F1);
            stage=opening;
            break;
        case opening:
            check(tiles==2,"two starting tiles");
            if (!cia::chips[0].tod.time[1]) return;
            std::copy_n(score,original.size(),original.begin());
            key('a');
            stage=move;
            break;
        case move:
            if (std::equal(original.begin(),original.end(),score)) { key('d'); return; }
            key('u');
            stage=undo;
            break;
        case undo:
            check(std::equal(original.begin(),original.end(),score),"undo");
            puts("F5 sound toggle, F1 start, clock, move and undo passed");
            stage=play;
            break;
        case play:
            if (onScreen("GAME OVER")) {
                check(tiles==16 && (score[0] || score[1] || score[2]),"final position");
                printf("Game over after %u movement keys, BCD score %02x%02x%02x\n",
                       moves,score[0],score[1],score[2]);
                key('y');
                stage=again;
                break;
            }
            seed=seed*1664525u+1013904223u;
            key("wasd"[seed>>30]);
            ++moves;
            break;
        case again:
            check(tiles==2 && !score[0] && !score[1] && !score[2],"restart");
            key('k');
            stage=quit;
            break;
        case quit:
            key('y');
            stage=done;
            break;
        case done: break;
    }
}
