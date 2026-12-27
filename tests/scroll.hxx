// Symbol addresses from ACME's label dump for bc613071.
static void testScroll(SDL_Window *w,unsigned ms) {
#ifdef TEST_DISK
    static unsigned launched=0;
    static int step=0;
    if (!launched) {
        if (ms>8000) { fprintf(stderr,"D64 launch timed out at %d\n",step); exit(1); }
        if (!waiting || !keys.empty()) return;
        if (step==0) typeText("LOAD \"$\",8\nLIST\n");
        else if (step==1) {
            if (!onScreen("SCROLL") || !onScreen("BLOCKS FREE.")) exit(1);
            typeText("LOAD \"SCROLL\",8,1\n");
        } else {
            typeText("RUN\n");
            launched=ms;
        }
        ++step;
        return;
    }
    ms-=launched;
    if (ms>=450 && (!joystickMode || !audio.paceProgram)) {
        fprintf(stderr,"D64 RUN did not enable game controls and pacing\n");
        exit(1);
    }
#endif
    static unsigned stage=0,since=0,phases=0,flips=0;
    static bool fired=false;
    static std::array<uint32_t,48*8> label;
    auto key=[&](SDL_Keycode code,bool down){
        SDL_Event e{};
        e.type=down ? SDL_KEYDOWN : SDL_KEYUP;
        e.key.keysym.sym=code;
        handle(e,w);
    };
    auto check=[&](bool ok){
        if (ok) return;
        fprintf(stderr,"Scroll failed at stage %u, offsets %x, buffers %x, fired %d\n",
                stage,phases,flips,fired);
        exit(1);
    };
    check(ms<12000);
#ifdef TEST_BITMAP
    static unsigned picture=0,last=0;
    static unsigned long long settled=0;
    if (picture<2) {
        if (ms<300 || ms-last<100 || !(memory[0xd011]&32)) return;
        if (vic::bank()!=(picture+1)*0x4000) {
            key(SDLK_SPACE,false);
            return;
        }
        // The bank can switch mid-frame. Wait for a complete image
        // produced entirely after the observed register change.
        if (!settled) settled=vic::frames+2;
        if (vic::frames<settled) return;
        settled=0;
        // FNV-1a of the original palette indices in display order.
        uint32_t hash=2166136261u;
        for (int y=0;y<200;++y) for (int x=0;x<320;++x) {
            auto rgb=pixels[(36+y)*width+32+x];
            auto index=std::find(palette,palette+16,rgb)-palette;
            hash=(hash^uint32_t(index))*16777619u;
        }
        check(hash==(picture ? 0xf27e649eu : 0x3d6c58a5u));
        puts(picture ? "Hi-res bitmap passed" : "Multicolor bitmap passed");
        key(SDLK_SPACE,true);
        ++picture;
        last=ms;
        return;
    }
    if (ms-last<100) return;
    if (!stage && (memory[0xd011]&32)) {
        key(SDLK_SPACE,false);
        return;
    }
    if (ms-last<450 || !vic::rasterEnabled()) return;
#else
    if (ms<450) return;
#endif
    if (!stage) {
        if (std::getenv("NTV64_TEST_MATRIX")) {
            key(SDLK_F12,true);
            key(SDLK_F12,false);
            check(directKeyboard);
        }
        key(SDLK_SPACE,true);
        ++stage;
        return;
    }
    if (memory[0x3677]!=1) return;
    if (stage==1) {
        key(SDLK_SPACE,false);
        since=ms;
        vic::stalledClocks=vic::spriteClocks=0;
        ++stage;
        return;
    }
    if (ms-since<120) return;
    // The Score label stays put while the floor markers move by single dots.
    for (int i=0;i<48*8;++i) {
        auto dot=pixels[(36+i/48)*width+32+i%48];
        if (stage==2) label[i]=dot;
        check(label[i]==dot);
    }
    for (int x=16;x<300;++x) {
        int i=(36+176)*width+32+x;
        if (pixels[i]==palette[7] && pixels[i-1]!=palette[7]) {
            phases|=1<<(x%8);
            break;
        }
    }
    flips|=1<<(memory[4]&1);
    for (int i=0;i<6;++i) fired|=memory[0x34bc+i]!=0;
    switch(stage) {
    case 2:
        check(std::count(label.begin(),label.end(),palette[1])>10);
        key(SDLK_l,true);
        key(SDLK_SPACE,true);
        ++stage;
        break;
    case 3:
        if (memory[0x33bb]<80) return;
        key(SDLK_SPACE,false);
        key(SDLK_l,false);
        key(SDLK_i,true);
        ++stage;
        break;
    case 4:
        if (memory[0x33bd]>100) return;
        key(SDLK_i,false);
        key(SDLK_j,true);
        key(SDLK_k,true);
        ++stage;
        break;
    case 5:
        if (memory[0x33bb]>65 || memory[0x33bd]<116) return;
        key(SDLK_j,false);
        key(SDLK_k,false);
        ++stage;
        break;
    case 6:
        if (phases!=255 || flips!=3 || !fired) return;
#ifdef TEST_SCROLL
        check(vic::stalledClocks>=1000 && vic::spriteClocks>0);
        printf("VIC stalled the CPU for %u clocks during play (%u sprite DMA)\n",
               vic::stalledClocks,vic::spriteClocks);
        if (getenv("NTV64_TEST_SORT")) {
            extern unsigned sortLoads,sortSubtracts;
            check(sortLoads>100 && sortSubtracts>100);
            printf("Sprite sort passed with %u LAX and %u AXS instructions\n",sortLoads,sortSubtracts);
        }
#endif
        puts("Scroll passed: fixed HUD, eight fine offsets, buffer flips, IJKL and fire");
        exit(0);
    }
}
