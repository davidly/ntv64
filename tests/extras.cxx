// Run upstream games without a window or real-time pacing. Inputs use
// the monitor's SDL handler. Inspect the guest without patching its RAM.
#define main monitor_main
#include "../ntv64.cxx"
#undef main

static int frameCount;
static std::string game;
static void check(bool ok,const char *what) {
    if (ok) return;
    fprintf(stderr,"%s at frame %d, PC $%04x: %s\n",game.c_str(),frameCount,cpu.pc,what);
    exit(1);
}

static void advanceFrames(int count) {
    while (count--) {
        auto n=vic::frames;
        for (int j=0;j<30 && vic::frames==n;++j) {
            warp.update();
            check(!audio.warping(),"unexpected warp in game");
            if (frameCount<8) runSlice(); // type RUN through the BASIC host
            else audio.finish(cpu.emulate(2000),false,false);
        }
        check(vic::frames==n+1,"no completed frame");
        ++frameCount;
    }
    raster(false);
}

static void press(SDL_Keycode code,int duration=10) {
    SDL_Event e{};
    e.type=SDL_KEYDOWN;
    e.key.keysym.sym=code;
    handle(e,nullptr);
    advanceFrames(duration);
    e.type=SDL_KEYUP;
    handle(e,nullptr);
}

static void multiMan() {
    check(joystickMode && memory[0x800]==0,"padded SYS loader");
    advanceFrames(100);
    int x=memory[0xd000],y=memory[0xd001];
    press(SDLK_RIGHT,20);
    advanceFrames(30);
    check(memory[0xd000]>x && memory[0xd001]>y,"walk off ledge");
    check(memory[0xd002]==memory[0xd000] && memory[0xd003]==memory[0xd001]+22,
          "two player sprites stay aligned");
    int ground=memory[0xd001];
    press(SDLK_UP,6);
    check(memory[0xd001]<ground,"jump");
    advanceFrames(50);
    check(memory[0xd001]==ground,"land");
    puts("MultiMan passed: $0800 loader, joystick 1, walk, jump and landing");
}

static void pong() {
    advanceFrames(100);
    check(memory[0xd015]==3 && memory[0xd002]==128,"serve");
    // The court, ball and paddle must also reach the monitor texture.
    check(pixels[124*width+148]==palette[2] && pixels[100*width+330]==palette[13],
          "rendered ball and paddle");
    press(SDLK_f);
    check(memory[0xd002]>128,"moving ball");
    int y=memory[0xd001];
    press(SDLK_s,6);
    check(memory[0xd001]>y,"paddle down");
    y=memory[0xd001];
    press(SDLK_w,6);
    check(memory[0xd001]<y,"paddle up");
    // The game reads and clears $D01E before the frame ends.
    // Observe its response: the ball reverses near the right paddle.
    int previous=0;
    bool bounced=false;
    for (int i=0;i<120 && !bounced;++i) {
        advanceFrames(1);
        int x=memory[0xd002]+((memory[0xd010]&2) ? 256 : 0);
        bounced=previous>=300 && previous<320 && x==previous-2;
        previous=x;
    }
    check(bounced,"ball crosses X=256 and hits paddle");
    puts("Ping Pong passed: serve, paddle, X high bit and sprite collision");
}

static void wolf() {
    advanceFrames(100);
    int x=memory[0xd000],y=memory[0xd001];
    press(SDLK_d,20);
    check(memory[0xd000]>x,"right");
    press(SDLK_w,20);
    check(memory[0xd001]<y,"up");
    press(SDLK_a,20);
    press(SDLK_s,20);
    check(memory[0xd000]==x && memory[0xd001]==y,"return to start");
    puts("C64Wolf passed: joystick 2 movement in all four directions");
}

static void pills() {
    advanceFrames(100);
    press(SDLK_SPACE);
    advanceFrames(190);
    check(onScreen("PILLS LEFT") && memory[0x7a1]=='0',"initial stock");
    press(SDLK_SPACE);
    check(memory[0xd003]<207,"launch");
    advanceFrames(90);
    check(memory[0x7a1]=='1' && memory[0x7bd]=='9',"score and remaining pills");
    puts("Ray's Pills passed: launch, hit and score");
}

static void hangman() {
    advanceFrames(100);
    press(SDLK_F12);
    advanceFrames(290);
    check(onScreen("7419 WORDS"),"packed XL title");
    // First four dictionary bytes at $A000 in the unpacked XL release.
    const uint8_t dictionary[]={0x1f,0x21,0xe4,0x6c};
    for (unsigned i=0;i<sizeof dictionary;++i)
        check(banking::peek(0xa000+i)==dictionary[i],"dictionary under BASIC ROM");
    press(SDLK_SPACE);
    advanceFrames(140);
    check(onScreen("TYPE A LETTER"),"start round");
    constexpr int losses=1024+24*40+31;
    check(memory[losses]=='0',"initial losses");
    for (auto key:{SDLK_z,SDLK_x,SDLK_q,SDLK_j,SDLK_w,SDLK_f,SDLK_v,SDLK_k,SDLK_b,SDLK_d}) {
        press(key);
        advanceFrames(65);
        if (memory[losses]=='1') break;
    }
    check(memory[losses]=='1',"six wrong guesses");
    advanceFrames(200);
    press(SDLK_SPACE);
    advanceFrames(100);
    check(onScreen("TYPE A LETTER"),"new round");
    puts("Hangman XL passed: packed SYS, matrix guesses, loss and restart");
}

static void defuse() {
    auto screen=[](std::string text) {
        auto ram=vic::source(vic::screenBase());
        return std::search(ram,ram+1000,text.begin(),text.end(),
            [](uint8_t c,char t){return (c&63)==(t&63);})!=ram+1000;
    };
    advanceFrames(100);
    check(screen("START LEVEL"),"title");
    press(SDLK_f);
    advanceFrames(80);
    check(screen("LEVEL 001") && screen("WIRES"),"level briefing");
    press(SDLK_f);
    advanceFrames(40);
    check(screen("LEVEL") && screen("FRONT"),"start level");
    check(screen("02:30"),"initial timer");
    advanceFrames(65);
    check(screen("02:28"),"timer changed");
    press(SDLK_RETURN);
    advanceFrames(30);
    check(screen("WORKING ON MODULE"),"module selected");
    press(SDLK_BACKSPACE);
    advanceFrames(30);
    check(!screen("WORKING ON MODULE"),"exit module");
    puts("DEFUSE 64 passed: level start, timer, selection and DEL");
}

static void ghostHour() {
    advanceFrames(100);
    press(SDLK_f);
    advanceFrames(190);
    press(SDLK_f);
    advanceFrames(190);
    check(vic::bank()==0x4000 && (memory[0xd015]&7)==7,"graveyard sprites");
    int x=memory[0xd000],floor=memory[0xd001];
    press(SDLK_d,25);
    advanceFrames(75);
    check(memory[0xd000]>x && memory[0xd002]==memory[0xd000],"walk with overlay");
    press(SDLK_w,20);
    check(memory[0xd001]<floor && memory[0xd005]==memory[0xd001]-3,"jump with candle");
    advanceFrames(180);
    check(memory[0xd001]==floor,"land in graveyard");
    puts("Ghost Hour passed: title, story, walk, jump and candle alignment");
}

static void chord(SDL_Keycode direction) {
    SDL_Event e{};
    e.type=SDL_KEYDOWN;
    e.key.keysym.sym=direction;
    handle(e,nullptr);
    press(SDLK_f,15);
    e.type=SDL_KEYUP;
    handle(e,nullptr);
}

static void dreadcastle() {
    advanceFrames(140);
    press(SDLK_f);
    advanceFrames(150);
    int floor=memory[0xd001];
    auto shape=[] {return *vic::source(vic::screenBase()+1016);};
    check(shape()==0xa0,"Oscar standing");
    chord(SDLK_w);
    advanceFrames(45);
    check(shape()>=0xba && shape()<=0xbf,"bat form");
    press(SDLK_w);
    check(memory[0xd001]<floor,"wing beat");
    advanceFrames(130);
    chord(SDLK_s);
    advanceFrames(25);
    check(shape()==0xa0 && memory[0xd001]==floor,"Oscar restored");
    puts("Dreadcastle passed: fire combinations, transformation, flight and return");
}

static void cryptmorrow() {
    advanceFrames(140);
    press(SDLK_f);
    advanceFrames(120);
    int x=memory[0xd000],y=memory[0xd001];
    press(SDLK_d,30);
    advanceFrames(1);
    check(memory[0xd000]==x+30,"walk right");
    advanceFrames(40);
    press(SDLK_w);
    advanceFrames(1);
    check(memory[0xd001]==y-10,"walk up");
    advanceFrames(70);
    check(!(memory[0xd015]&2),"weapon hidden");
    press(SDLK_f,4);
    check((memory[0xd015]&2) && memory[0xd003]+16==memory[0xd001],"upward strike");
    advanceFrames(30);
    check(!(memory[0xd015]&2),"weapon retracted");
    puts("Cryptmorrow passed: movement and directional attack");
}

static void parking() {
    advanceFrames(100);
    check(memory[0xd015]==127,"title sprites");
    press(SDLK_f);
    advanceFrames(190);
    press(SDLK_f);
    advanceFrames(390);
    press(SDLK_f);
    advanceFrames(10);
    // Custom digits start at screen code $10. Watch the units position.
    auto units=[] {return *vic::source(vic::screenBase()+3*40+38);};
    check(!memory[0xd015] && units()==0x10,"empty score");
    // The traffic pattern depends on interrupt timing. Catch the first
    // point even when more cars park before the old frame 800 check.
    for (int i=0;i<80 && units()==0x10;++i) advanceFrames(1);
    check(units()==0x11,"first car parked");
    int previous=units();
    while (frameCount<980) {
        advanceFrames(1);
        check(units()>=previous && units()<=0x19,"score retained");
        previous=units();
    }
    puts("Parking Ticket passed: instructions, playfield and first point");
}

static void laser() {
    advanceFrames(140);
    press(SDLK_f);
    advanceFrames(120);
    check(memory[0x408]=='0' && memory[0x424]=='3',"initial status");
    int x=memory[0xd000];
    press(SDLK_d,30);
    check(memory[0xd000]>x,"ship movement");
    advanceFrames(40);
    press(SDLK_w);
    advanceFrames(70);
    press(SDLK_f,15);
    advanceFrames(105);
    check(!memcmp(memory+0x408,"100",3) && memory[0x424]=='2',"hit and respawn");
    puts("Laser Invaders passed: D64 boot, steering, scoring and respawn");
}

// BASIC INPUT may suspend the emulated clock.
static void prompt(const char *text) {
    for (int i=0;i<2000;++i) {
        runSlice();
        if (waiting && onScreen(text)) return;
    }
    check(false,text);
}

static void hammurabi() {
    for (int i=0;i<1000 && !onScreen("ANY KEY");++i) runSlice();
    check(onScreen("ANY KEY"),"welcome");
    typeText("X");
    prompt("WISH TO BUY");
    check(onScreen("YEAR 1"),"first report");
    typeText("0\n");
    prompt("WISH TO SELL");
    typeText("0\n");
    prompt("WISH TO FEED");
    typeText("2000\n");
    prompt("WISH TO PLANT");
    typeText("700\n");
    prompt("YEAR 2");
    check(onScreen("WISH TO BUY") && onScreen("1000 ACRES"),"second report");
    puts("Hammurabi passed: BASIC GET, numeric INPUT, planting and next year");
}

static void bubbles() {
    advanceFrames(vic::ntsc ? 105 : 103);
    check(pendingLoad.empty() && memory[0xd015]==15 && (memory[0xd01a]&1),
          "stack autostart and raster IRQ");
    // The shot timing selects the colors via the SID noise generator.
    int noise=memory[0xd41b];
    advanceFrames(2);
    check(memory[0xd41b]!=noise,"SID oscillator 3 advancing");
    int start=memory[0xd001];
    press(SDLK_f);
    advanceFrames(10);
    check(memory[0xd001]<start-40,"bubble in flight");
    advanceFrames(185);
    check(memory[0xd001]==start,"reload");
    press(SDLK_f,15);
    advanceFrames(85);
    int x=memory[0xd002];
    press(SDLK_d,vic::ntsc ? 17 : 25);
    check(memory[0xd002]>x,"aim right");
    advanceFrames(75);
    press(SDLK_f);
    advanceFrames(70);
    // Custom screen codes 0..9, five digits at row 3 column 34.
    if (vic::ntsc) {
        advanceFrames(80);
        press(SDLK_f);
        advanceFrames(80);
    }
    const uint8_t score[]={0,0,0,uint8_t(vic::ntsc ? 7 : 5),0};
    check(!memcmp(memory+0x400+3*40+34,score,5),
          vic::ntsc ? "70 points after four shots" : "50 points after three shots");
    puts("Tiny Bubbles passed: stack autostart, IRQ, aim, shots and score");
}

static void hearts() {
    advanceFrames(170);
    check(onScreen("F1 FOR INSTRUCTIONS"),"serial bus idle at startup");
    press(SDLK_F12,5);
    advanceFrames(45);
    press(SDLK_SPACE,8);
    advanceFrames(222);
    check(onScreen("HEARTS & BONES!") && onScreen("F1 TO PLAY"),"board ready");
    press(SDLK_F1);
    advanceFrames(60);
    check(onScreen("GOOD LUCK!") && memory[1024+4*40+1]=='0',"first tiles revealed");
    puts("Hearts n Bones passed: packed disk launch, title, board and reveal");
}

static void maze() {
    advanceFrames(200);
    check((memory[0xd011]&32) && vic::bank()==0x8000,"high resolution bitmap");
    auto entrance=pixels;
    press(SDLK_p,15);
    advanceFrames(285);
    // Check the overhead map across the upper part of the viewport.
    auto walls=[] {
        int count=0;
        for (int y=36;y<172;++y)
            count+=std::count(pixels.begin()+y*width+32,pixels.begin()+y*width+352,palette[0]);
        return count;
    };
    check(walls()>5000 && pixels!=entrance,"map drawn");
    advanceFrames(120);
    press(SDLK_t,20); // dismiss map
    advanceFrames(160);
    press(SDLK_g,10);
    advanceFrames(190);
    check(walls()<4000 && pixels!=entrance,"step into 3D corridor");
    puts("C64maze passed: high resolution bitmap, overhead map and movement");
}

static void circuits() {
    advanceFrames(480);
    check(onScreen("BUILD THE CIRCUIT"),"first grid");
    typeText("R\n");
    advanceFrames(120);
    check(onScreen("REVEALING CIRCUIT"),"solution reveal");
    advanceFrames(300);
    typeText("X\n");
    advanceFrames(100);
    check(onScreen("ROW/COL COUNTS OFF") && memory[1024+7*40+18]==0x98,"mark and validate");
    puts("C64 Circuits passed: BASIC reveal, cell edit and invalid solution");
}

static void tenlander() {
    advanceFrames(2);
    press(SDLK_F9,1);
    advanceFrames(117);
    int y=memory[0xd001];
    press(SDLK_w,25);
    advanceFrames(15);
    check(memory[0xd000]==150 && memory[0xd001]>y && onScreen("F: 18"),
          "BASIC joystick thrust and fuel");
    for (int i=0;i<3000 && !waiting;++i) runSlice();
    check(waiting && onScreen("READY.") && memory[0xd021]==2,"crash and return to BASIC");
    puts("Tenlander passed: BASIC joystick, fuel, terrain and crash");
}

static void balloon() {
    auto caption=[](const std::string& text) {
        return std::search(memory+1024,memory+2024,text.begin(),text.end())!=memory+2024;
    };
    advanceFrames(280);
    check(caption("BALLOON FLIGHT"),"title");
    advanceFrames(20);
    press(SDLK_f,15);
    advanceFrames(25);
    int y=memory[0xd005];
    press(SDLK_f);
    advanceFrames(10);
    check(memory[0xd005]<y && memory[0xd005]==memory[0xd007],"balloon rises");
    advanceFrames(200);
    check(caption("GAME OVER!") && caption("SCORE"),"wall collision");
    puts("Balloon Flight passed: launch, lift and game over");
}

static bool hasText(const std::string& text) {
    // Ignore reverse video and alternate glyph banks.
    return std::search(memory+1024,memory+2024,text.begin(),text.end(),
                       [](uint8_t c,char ch){ return (c&63)==(ch&63); })!=memory+2024;
}

static void cards(bool blackjack) {
    advanceFrames(750);
    if (!blackjack && drive::enabled()) {
        // The three serial LOADs can outlast the host loader's schedule.
        while (frameCount<3500 && !hasText("PLAY BRISCOLA")) advanceFrames(25);
        check(hasText("PLAY BRISCOLA"),"Briscola title after serial LOAD");
        advanceFrames(80);
    }
    check(memory[44]==16,"loader relocated BASIC to $1001");
    if (blackjack) {
        typeText("G");
        prompt("QUANTI GIOCATORI");
        typeText("1\n");
        prompt("INSERISCI IL TUO NOME");
        typeText("JOE\n");
        advanceFrames(100);
        typeText("S");
        prompt("QUANTI SOLDI");
        typeText("1000\n");
        advanceFrames(120);
        typeText("S");
        prompt("QUANTO PUNTI");
        typeText("20\n");
        advanceFrames(100);
        check(hasText("TUTTO O.K.") && hasText("JOE"),"bet confirmation");
        puts("Black Jack passed");
    } else {
        typeText("P");
        advanceFrames(150);
        typeText("JOE\n");
        advanceFrames(200);
        typeText("Y");
        advanceFrames(1200);
        check(hasText("YOUR TURN") && hasText("DECK"),"deal");
        puts("Briscola passed");
    }
}

static void motron() {
    prompt("NAME PLAYER1");
    typeText("ALAN\n");
    prompt("NAME PLAYER2");
    typeText("BOB\n");
    advanceFrames(200);
    check(hasText("PRESS FIRE ON JOY"),"start screen");
    press(SDLK_F9,1);
    press(SDLK_SPACE,6);
    advanceFrames(100);
    check(memory[1024+10*40+11]==160 && memory[1024+15*40+29]==160,"both trails");
    advanceFrames(500);
    check(memory[0xd020]==8,"winner border");
    press(SDLK_SPACE);
    advanceFrames(100);
    check(hasText("BOB") && hasText("1"),"second player scored");
    puts("Motron passed");
}

static void ronino() {
    advanceFrames(200);
    press(SDLK_SPACE,5);
    advanceFrames(95);
    press(SDLK_RIGHT,6);
    advanceFrames(94);
    press(SDLK_SPACE,8);
    advanceFrames(142);
    press(SDLK_UP);
    advanceFrames(90);
    press(SDLK_SPACE);
    advanceFrames(240);
    check(hasText("CPU THINKING") && hasText("PLY: 1"),"player move");
    advanceFrames(1400);
    check(hasText("TURN: RED") && hasText("PLY: 2"),"CPU reply");
    puts("Ronino passed");
}

static void unigames() {
    int offset=drive::enabled() ? 100 : 0;
    advanceFrames(450+offset);
    check(memory[0xd015]==128,"splash sprite");
    for (int t:{500,800,980,1200,1450,1600,1800}) {
        advanceFrames(t+offset-frameCount);
        press(t==800 ? SDLK_SPACE : SDLK_f);
    }
    advanceFrames(2000+offset-frameCount);
    check(memory[0xd015]==255 && memory[0xd001]==97 && memory[0xd009]==201 &&
          hasText("SPEED:"),"split screen runners");
    puts("Uni Games passed");
}

static void gladsheim() {
    advanceFrames(350);
    press(SDLK_F12,5);
    advanceFrames(95);
    press(SDLK_n,8);
    advanceFrames(92);
    for (int i=0;i<8;++i) {
        press(SDLK_RETURN,6);
        advanceFrames(54);
    }
    advanceFrames(90);
    for (int x:{30,31}) {
        check(memory[17]==x && memory[18]==34,"party position");
        press(SDLK_v,7);
        advanceFrames(73);
        std::vector<uint8_t> bytes;
        check(!disk.load("GLADSHEIM SAVE",bytes) && bytes.size()==3074 &&
              bytes[2+0xbc4]==x && bytes[2+0xbc5]==34,"saved party position");
        press(x==30 ? SDLK_d : SDLK_a,6);
        advanceFrames(94);
    }
    check(memory[17]==30,"walk back");
    press(SDLK_l,6);
    advanceFrames(100);
    check(memory[17]==31,"restore latest position");
    puts("Gladsheim passed");
}

static void raid() {
    // BOOT records the installer result before its checksum and unpack.
    advanceFrames(100);
    if (drive::enabled()) {
        advanceFrames(100);
        check(memory[0x2a7]!=0xfb && !memory[0x2a9] && drive::processor.pc<2048,
              "uploaded loader executing in drive RAM");
        advanceFrames(200);
        check(drive::halftrack>=46,"fast load through track 23");
        advanceFrames(500);
    } else {
        check(memory[0x2a7]==0xfb && memory[0x2a9]==0,"KERNAL fallback");
        advanceFrames(500);
    }
    auto ink=[](int y) {
        auto row=pixels.begin()+width*y+32;
        return 320-std::count(row,row+320,palette[0]);
    };
    check(vic::bank()+vic::screenBase()==0x4000 && ink(16)>30 && ink(243)>30,
          "title and both open borders");
    auto title=pixels;
    press(SDLK_f);
    advanceFrames(290);
    press(SDLK_a,50);
    advanceFrames(50);
    check(ink(45)>280 && ink(16)>30 && ink(243)>30 && pixels!=title,
          "maze, score and level");
    puts("Raid on Fort Knox Deluxe passed");
}

static void mineshaft(const char *path,bool restore) {
    check(drive::enabled(),"1541 required");
    std::vector<uint8_t> saved;
    if (restore) check(!disk.load("DIGGER",saved) && saved.size()==1247,"persistent save");
    // Game draws its own bitmap font. Count the green menu lettering
    // and the blue toolbar after selecting Continue.
    auto count=[](int x,int y,int w,int h,int color) {
        int n=0;
        for (int row=y;row<y+h;++row) {
            auto first=pixels.begin()+row*width+x;
            n+=std::count(first,first+w,palette[color]);
        }
        return n;
    };
    auto menu=[&](int start) {
        advanceFrames(start);
        press(SDLK_f);
        advanceFrames(restore ? 589 : 389);
        check(count(88,99,208,77,13)>1800,"bunker menu after drive access");
    };
    if (!restore) {
        // IRQ between ATN and CLK, then IRQ during the filename transfer.
        for (int start:{574,690}) {
            menu(start);
            reset();
            frameCount=0;
            check(loadProgram(path,"*"),"restart");
            audio.paceProgram=false;
        }
    }
    menu(restore ? 801 : 600);
    if (restore) {
        check(!memcmp(memory+0xc200,saved.data()+3,512),"restored bunker map");
        advanceFrames(50);
    } else {
        // Move from Continue to Save to Disk.
        advanceFrames(50);
        press(SDLK_s,6);
        advanceFrames(44);
        press(SDLK_s,6);
        advanceFrames(74);
    }
    press(SDLK_f);
    advanceFrames(restore ? 140 : 1050);
    if (!restore) {
        check(!disk.load("DIGGER",saved) && saved.size()==1247,"five-block save");
        check(!memcmp(memory+0xc200,saved.data()+3,512),"saved bunker map");
    }
    check(count(32,228,320,10,6)>900,"bunker controls");
    puts(restore ? "Mineshaft Gap restore passed" : "Mineshaft Gap save passed");
}

static void crowboy() {
    advanceFrames(600);
    press(SDLK_f);
    advanceFrames(100);
    check(memory[0xd015]==1 && memory[0xd001]==164,"player on the ground");
    auto start=pixels;
    press(SDLK_d,100);
    check(memory[0xd000]>160 && !std::equal(start.begin()+90*width,start.begin()+91*width,
                                            pixels.begin()+90*width),"side scrolling");
    advanceFrames(80);
    press(SDLK_w,10);
    check(memory[0xd001]<160,"jump");
    advanceFrames(100);
    check(memory[0xd001]==164,"landing");
    puts("Crow Boy passed");
}

static void panik() {
    advanceFrames(899);
    press(SDLK_f);
    advanceFrames(290);
    check(hasText("A099") && memory[0xd000]==176,"initial ammo and player");
    press(SDLK_a,50);
    advanceFrames(40);
    press(SDLK_f,vic::ntsc ? 22 : 11);
    check(memory[0xd000]<176 && hasText(vic::ntsc ? "A096" : "A097") && hasText("X0001"),"move and fire");
    puts("Panik Boom passed");
}

static void snek() {
    advanceFrames(600);
    check(memory[0xd015]==3 && vic::screenBase()==0x3400,"menu sprites and screen");
    press(SDLK_f);
    advanceFrames(90);
    check(!memory[0xd015] && hasText("SNEK.") && hasText("SCOR:"),"playfield");
    advanceFrames(10);
    press(SDLK_d,100);
    advanceFrames(110);
    press(SDLK_w,13);
    advanceFrames(67);
    check(hasText("SNEK IS DEAD.") && hasText("GAME OVER"),"wall collision");
    puts("Snek64 passed");
}

static void rex() {
    advanceFrames(1820);
    check(memory[0xd015]==127 && memory[0xd001]==206,"intro finished");
    press(SDLK_f);
    // C-Rex reads CIA1 tenths and seconds to vary obstacle spacing.
    // The first collision is at score 170. Jump at 154 and keep
    // the landing check at 249 before hitting the next obstacle.
    advanceFrames(145);
    press(SDLK_w,30);
    check(memory[0xd001]<180 && memory[0xd003]==memory[0xd001],"jump over cactus");
    advanceFrames(65);
    check(memory[0xd001]==206 && hasText("000249"),"land before next cactus");
    advanceFrames(240);
    check(memory[0xd001]==206 && hasText("NO INTERNET CONNECTION.") && hasText("000313"),
          "landing, collision and score");
    puts("C-Rex Offline passed");
}

static void nature() {
    advanceFrames(850);
    check(hasText("HIT A KEY TO PLAY"),"attract mode");
    typeText("A");
    advanceFrames(350);
    check(hasText("DO YOU NEED THE DIRECTIONS"),"question");
    typeText("N\n");
    advanceFrames(300);
    check(hasText("DO YOU WANT THREE BUGS"),"question");
    typeText("N\n");
    advanceFrames(300);
    check(hasText("PLEASE ENTER SKILL LEVEL"),"question");
    typeText("1\n");
    advanceFrames(500);
    check(hasText("CALORIES") && hasText("SKILL 1"),"frog and skill display");
    puts("Back to Nature passed");
}

static void keyboardStart() {
    advanceFrames(500);
    press(SDLK_F12,1);
    advanceFrames(69);
    press(SDLK_SPACE);
    advanceFrames(170);
    press(SDLK_SPACE);
    advanceFrames(190);
    press(SDLK_RETURN);
    advanceFrames(140);
    press(SDLK_F12,1);
    advanceFrames(99);
    press(SDLK_f);
    advanceFrames(90);
    int x=memory[0xd000],y=memory[0xd001];
    press(SDLK_d,20);
    advanceFrames(180);
    if (game=="bcjoywadx") {
        check(memory[0xd015]==1 && memory[0xd000]==x+24 && memory[0xd001]==y,
              "move east on the overworld");
    } else if (game=="lightcycle") {
        check(vic::bank()+vic::screenBase()==0x8000 &&
              std::count(pixels.begin(),pixels.end(),palette[2])>2500 &&
              std::count(pixels.begin(),pixels.end(),palette[5])>2500,"red and green trails");
    } else {
        check(memory[0xd015]==3 && memory[0x40d]=='6' && memory[0x423]=='2',
              "six points and two lives");
    }
}

static void arcadeStart() {
    // Start Space Firehawk on the wave that scores ten on the first hit.
    advanceFrames(game=="sfirehawk64" ? 501 : 500);
    press(SDLK_f);
    advanceFrames(290);
    press(SDLK_f);
    advanceFrames(90);
    int x=memory[0xd000];
    int score=memory[0x43e];
    advanceFrames(50);
    // In Space Firehawk stop short of the right edge and keep firing
    // through the next wave. NTSC lands two additional hits.
    bool firehawk=game=="sfirehawk64";
    press(SDLK_d,firehawk ? 20 : 50);
    advanceFrames(100);
    press(SDLK_f,firehawk ? 120 : 60);
    advanceFrames(90);
    press(SDLK_a,50);
    advanceFrames(100);
    if (game=="bricks") {
        check(memory[0xd015]==7 && memory[0xd000]<x && memory[0xd005]<memory[0xd001],
              "move paddle with ball in play");
    } else if (game=="konia") {
        check(memory[0xd015]==0xc3 && memory[0xd001]==120 && memory[0xd003]==112,
              "phone minigame");
    } else if (game=="pogobot1.2") {
        int y=memory[0xd001];
        advanceFrames(100);
        check(vic::bank()+vic::screenBase()==0x4400 && memory[0xd001]<y &&
              memory[0xd001]==memory[0xd003],"bounce with paired sprites in Meadow");
    } else {
        check(memory[0xd015]==255 && score==0xa1 && memory[0x43e]==(vic::ntsc ? 0xa4 : 0xa2),
              vic::ntsc ? "increase score from 10 to 40" : "increase score from 10 to 20");
    }
}

// Standalone PRGs from Dr. Mortal Wombat. Check the active VIC screen,
// sprite mask and a characteristic part of the rendered palette together.
static bool standalone() {
    struct Scene {
        const char *name;
        int screen, sprites, color, minimum;
        const char *stage;
    };
    static const Scene scenes[]={
        {"ballnchain",  0xcc00,255, 1, 3000,"score table after losing the ball"},
        {"beltrunner",  0xc000,  0,14,10000,"ship shop"},
        {"corescape",   0xf400,255,14,30000,"scrolling playfield"},
        {"goftancient", 0x7c00,  1,15, 5000,"cockpit and star field"},
        {"metalmayhem", 0xc400,255, 2,18000,"split-screen arena"},
        {"minotrace",   0xc800,255, 5, 9000,"maze turn"},
        {"overload",    0xc800,  0, 7, 3000,"reactor controls"},
        {"plekthora",   0x4800,255, 9, 3000,"first wave"},
        {"portalbuster",0xc000,255,15, 2500,"ship and portals"},
        {"shalldom",    0xc800,  2,11,30000,"hex map"}
    };
    for (const auto& scene:scenes) {
        if (game!=scene.name) continue;
        advanceFrames(500);
        press(SDLK_f);
        advanceFrames(290);
        press(SDLK_f);
        advanceFrames(190);
        auto before=pixels;
        press(SDLK_d,40);
        advanceFrames(60);
        press(SDLK_f,50);
        advanceFrames(250);
        if (game=="shalldom") {
            advanceFrames(800);
            press(SDLK_f);
            advanceFrames(790);
        }
        check(!cpu.jammed && pixels!=before && memory[0xd015]==scene.sprites &&
              vic::bank()+vic::screenBase()==scene.screen &&
              std::count(pixels.begin(),pixels.end(),palette[scene.color])>=scene.minimum,
              scene.stage);
        printf("%s passed: %s\n",scene.name,scene.stage);
        return true;
    }
    return false;
}

// Local visual builds with a test tone in place of the music player.
// FNV-1a over eight consecutive x64sc 3.9 PAL frames (254 through 261).
// The two viewports share raster rows 16 through 286.
static void scene(int start,unsigned reference,int counter=0) {
    advanceFrames(start);
    int before=memory[counter];
    unsigned hash=2166136261u;
    for (int i=0;i<8;++i) {
        advanceFrames(1);
        for (int y=1;y<272;++y) for (int x=0;x<384;++x) {
            auto index=std::find(palette,palette+16,pixels[y*384+x])-palette;
            hash=(hash^unsigned(index))*16777619u;
        }
    }
    if (counter) check(uint8_t(memory[counter]-before)==8,"SID interrupt cadence");
    check(hash==reference,"eight PAL frames");
    printf("%s passed eight PAL frames\n",game.c_str());
}

int main(int argc,char **argv) {
    if (argc!=2 && argc!=3) return 2;
    game=argv[1];
    vic::capture=true;
    reset();
    if (game=="stercore_xd" || game=="death_weapon" || game=="dead_test") {
        auto path="games/extras/"+game+".crt";
        check(loadProgram(path.c_str()),"load cartridge");
        audio.paceProgram=false;
        if (game=="dead_test") {
            advanceFrames(vic::ntsc ? 2500 : 2150);
            for (int row=2;row<=5;++row) {
                auto result=memory+0x400+40*row+13;
                check(result[0]==15 && result[1]==11,"Ultimax diagnostic OK");
            }
        } else {
            advanceFrames(610);
            press(SDLK_f,10);
            advanceFrames(85);
            auto x=[] { return memory[0xd000]+256*(memory[0xd010]&1); };
            bool ntscShield=vic::ntsc && game=="stercore_xd";
            if (ntscShield) {
                // The shield alternately hides and shows sprite zero.
                check(memory[0xd015]==0xfe && x()==72,"shield blink");
                advanceFrames(1);
            }
            int start=x();
            check(memory[0xd015]==255 && start==(game=="stercore_xd"?72:172),"game start");
            press(SDLK_d,ntscShield ? 46 : 28);
            advanceFrames(10);
            check(x()==(game=="stercore_xd"?128:284),"move player right");
        }
        printf("%s cartridge passed\n",game.c_str());
        return 0;
    }
    const char *entry=game=="laserinvaders" ? "LASERINVADERS" :
                      (game=="TinyBubbles" || game=="hearts" || argc==3) ? "*" : nullptr;
    auto path=std::string(argc==3 ? argv[2] : "games/extras")+"/"+game+(entry ? ".d64" : ".prg");
    auto rawPath=std::filesystem::path(path).replace_extension(".g64");
    if (argc==3 && std::filesystem::exists(rawPath)) {
        printf("Serial boot from %s\n",rawPath.string().c_str());
        check(loadProgram(rawPath.string().c_str()),"mount G64");
        typeText("LOAD\"*\",8,1\n");
        while (!waiting && vic::frames<10000) runSlice();
        check(waiting,"serial boot");
        typeText("RUN\n");
        if (game=="raid" || game=="roguebot" || game=="termwalker" || game=="unigames")
            press(SDLK_F9,1);
    } else check(loadProgram(path.c_str(),entry),"load");
    audio.paceProgram=false;
    if (game=="mm") multiMan();
    else if (game=="pong") pong();
    else if (game=="wolf") wolf();
    else if (game=="rays-pills") pills();
    else if (game=="hangman-xl-packed") hangman();
    else if (game=="defuse64") defuse();
    else if (game=="ghosthour") ghostHour();
    else if (game=="dreadcastle-1.2") dreadcastle();
    else if (game=="cryptmorrow-1.0.1") cryptmorrow();
    else if (game=="parking") parking();
    else if (game=="laserinvaders") laser();
    else if (game=="hammurabi") hammurabi();
    else if (game=="TinyBubbles") bubbles();
    else if (game=="hearts") hearts();
    else if (game=="c64maze") maze();
    else if (game=="c64circuits") circuits();
    else if (game=="tenlander") tenlander();
    else if (game=="balloonflight") balloon();
    else if (game=="blackjack" || game=="briscola") cards(game=="blackjack");
    else if (game=="unigames") unigames();
    else if (game=="gladsheim") gladsheim();
    else if (game=="motron") motron();
    else if (game=="ronino") ronino();
    else if (game=="raid") raid();
    else if (game=="mineshaftgap") mineshaft(path.c_str(),std::getenv("NTV64_TEST_RESTORE")!=nullptr);
    else if (game=="crowboy") crowboy();
    else if (game=="panik_boom") panik();
    else if (game=="snek64") snek();
    else if (game=="rex") rex();
    else if (game=="nature") nature();
    else if (game=="termwalker" || game=="soilediron") {
        check(memory[0xba]==8,"last LOAD device");
        advanceFrames(750);
        press(SDLK_f,11);
        advanceFrames(2300-frameCount);
        if (game=="termwalker") {
            press(SDLK_f);
            advanceFrames(90);
            check(memory[0xd015]==15 && memory[0xd000]==60 && memory[0xd001]==60,
                  "first level after fastload");
        } else {
            int x=memory[0xd004];
            press(SDLK_d,90);
            advanceFrames(10);
            check(memory[0xd015]==0xfc && memory[0xd004]>x+40 &&
                  memory[0xd006]==memory[0xd004]+24,"walk across ramparts");
        }
    } else if (game=="brokenaltars") {
        advanceFrames(600);
        press(SDLK_f);
        advanceFrames(130);
        press(SDLK_w,60);
        advanceFrames(50);
        press(SDLK_a,40);
        advanceFrames(10);
        check(memory[0xd015]==1 && memory[0xd000]==104 && memory[0xd001]==69,
              "move campaign menu pointer");
        advanceFrames(20);
        press(SDLK_f);
        advanceFrames(1070);
        check(memory[0xd015]==13 && memory[0xd004]==158 && memory[0xd006]==182,
              "start campaign");
    } else if (game=="trenchangle") {
        advanceFrames(600);
        press(SDLK_F12,1);
        advanceFrames(199);
        press(SDLK_F1);
        advanceFrames(740);
        std::vector<uint8_t> save;
        check(!disk.load("GEOTSTATE",save) && save.size()>2,"write GEOTSTATE");
        press(SDLK_F12,2);
        advanceFrames(148);
        press(SDLK_f);
        advanceFrames(590);
        check(vic::bank()+vic::screenBase()==0xc000 && banking::ram(0xc35a)==20 &&
              banking::ram(0xc35e)==18,"THE RACE map");
    } else if (game=="roguebot" || game=="comchinko") {
        advanceFrames(600);
        press(SDLK_f);
        advanceFrames(290);
        press(SDLK_d,20);
        advanceFrames(130);
        press(SDLK_f);
        if (game=="roguebot") {
            advanceFrames(140);
            check(vic::bank()+vic::screenBase()==0xec00 && memory[0xd015]==3 &&
                  memory[0xd002]==96 && memory[0xd003]==76,"first room");
        } else {
            advanceFrames(1240);
            check(vic::bank()+vic::screenBase()==0xe000 && banking::ram(0xe023)==0xa1 &&
                  banking::ram(0xe024)==0xa2,"score 12");
        }
    } else if (game=="bcjoywadx" || game=="lightcycle" || game=="kosmodrom") keyboardStart();
    else if (game=="bricks" || game=="konia" || game=="pogobot1.2" || game=="sfirehawk64") arcadeStart();
    else if (game=="cubism-logo") scene(146,0xae847269,0xd2b);
    else if (game=="cubism-sine") scene(146,0x339aa6e5,0xc06);
    else if (game=="caruso-sine") scene(145,0x0f232117,0x1006);
    else if (game=="caruso-many") scene(146,0x80d7d7dc);
    else if (game=="caruso-split") scene(142,0x737755c5);
    else if (!standalone()) return 2;
#ifdef TEST_ENDURANCE
    if (const char *value=std::getenv("NTV64_ENDURANCE")) {
        int total=std::atoi(value);
        check(total>0 && total%200==0,"expected positive multiple of 200 frames");
        unsigned changes=0,previous=0,stale=0;
        auto start=vic::frames;
        for (int k=0;k<total/200;++k) {
            auto move=k%2 ? SDLK_d : SDLK_a;
            press(move,20);
            press(SDLK_f,20);
            advanceFrames(160);
            check(!cpu.jammed,"CPU jam");
            unsigned hash=2166136261u;
            for (auto color:pixels) hash=(hash^color)*16777619u;
            if (k && hash!=previous) {
                ++changes;
                stale=0;
            } else if (k) ++stale;
            check(stale<50,"unchanged display for 10000 frames");
            previous=hash;
            if ((k+1)%50==0 || k+1==total/200) {
                check(vic::frames-start==unsigned(k+1)*200,"frame count");
                printf("%s %d frames, %u screen changes, PC $%04x, hash %08x\n",
                       game.c_str(),(k+1)*200,changes,cpu.pc,hash);
                fflush(stdout);
            }
        }
    }
#endif
}
