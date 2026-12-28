// Run only via geos.py on temporary copies of the GEOS disks.
#define MONITOR
#define main ntv64_main
#include "../ntv64.cxx"
#undef main
#include <filesystem>

static void frames(int n) {
    static int elapsed = 0;
    while (n--) {
        auto start = vic::frames;
        for (int j=0; j<25 && start==vic::frames; ++j) {
            if (elapsed<8) runSlice();
            else audio.finish(cpu.emulate(2000),false,false);
        }
        if (start==vic::frames) exit(2);
        ++elapsed;
    }
}

static void press(SDL_Keycode key, int duration) {
    SDL_Event e{};
    e.type=SDL_KEYDOWN;
    e.key.keysym.sym=key;
    handle(e,nullptr);
    frames(duration);
    e.type=SDL_KEYUP;
    handle(e,nullptr);
    frames(10);
}

static void point(int x,int y) {
    // Read GEOS mouseX/mouseY for feedback. Move only via joystick input.
    for (int j=0;j<80;++j) {
        int dx=x-memory[58]-256*memory[59], dy=y-memory[60];
        if (abs(dx)>2) press(dx>0?SDLK_RIGHT:SDLK_LEFT,std::clamp(abs(dx)/4,2,22));
        else if (abs(dy)>2) press(dy>0?SDLK_DOWN:SDLK_UP,std::clamp(abs(dy)/4,2,22));
        else return;
    }
    fprintf(stderr,"Pointer failed to reach %d,%d\n",x,y);
    exit(3);
}

static void click() { press(SDLK_SPACE,3); }

// FNV-1a over rendered RGB values, excluding moving pointers and blinking carets.
static void check(const char *label,int x,int y,int w,int h,uint32_t expected) {
    raster(false);
    uint32_t hash=2166136261u;
    for (int j=y;j<y+h;++j)
        for (int i=x;i<x+w;++i)
            hash=(hash^(pixels[j*384+i]&0xffffff))*16777619u;
    if (hash!=expected) {
        fprintf(stderr,"%s screen mismatch %08x at PC %04x\n",label,hash,cpu.pc);
        exit(4);
    }
    printf("%s passed\n",label);
}

int main(int argc,char **argv) {
    if (argc!=2) return 1;
    std::string mode=argv[1];
    if (mode!="paint" && mode!="write" && mode!="reopen" && mode!="reu") return 1;
    vic::capture=true;
    reset();
    if (!loadProgram("boot-test.d64","GEOS")) return 1;
    if (!warp.boot) { fprintf(stderr,"GEOS warp did not arm\n"); return 1; }
    unsigned start=SDL_GetTicks();
    while (warp.boot && vic::frames<5000) runSlice();
    printf("Warp ended at frame %u after %u ms\n",unsigned(vic::frames),SDL_GetTicks()-start);
    if (audio.warping() || vic::frames<4200 || vic::frames>4750) return 1;
    audio.paceProgram=false;
    frames(4800-vic::frames);
    if (mode=="reu") {
        point(164,57); // Configure
        click(); click(); frames(1300);
        check("512K detected",219,144,115,14,0xc9d46b5d);
        point(145,129); // Release the default drive C allocation.
        click(); frames(160);
        point(295,86); // Drive B, RAM 1571
        click(); frames(220);
        point(10,7); click(); frames(55);
        point(20,34); click(); frames(1550); // File / Quit
        point(291,77); click(); frames(480);
        check("Empty RAM disk",46,52,244,25,0xa8f02ef5);
        point(291,36); click(); frames(450);
        point(164,96); // Copy Preference Manager to B.
        click(); frames(42); click(); frames(30);
        point(291,77); click(); frames(1400);
        click(); frames(440);
        check("RAM disk directory",46,52,244,65,0x3fddeb35);
        point(52,57); click(); click(); frames(560);
        check("Preference Manager from RAM",165,65,125,43,0x13d567c9);
        return 0;
    }
    point(291,36);
    SDL_Event e{};
    e.type=SDL_DROPFILE;
    e.drop.file=SDL_strdup("apps-test.d64");
    handle(e,nullptr);
    click(); // Refresh drive A.
    frames(360);
    if (mode=="reopen") {
        point(164,58);
        click(); click();
        frames(1600);
        check("Reopened text",34,73,46,9,0xd97f6b5d);
        return 0;
    }
    check("Applications directory",80,53,155,10,0x36e072bd);
    // Free workspace on this disposable disk by dragging the other app to trash.
    bool paint=mode=="paint";
    point(paint?108:164,55);
    click(); frames(42);
    click(); frames(30);
    point(285,154);
    click(); frames(830);
    point(paint?164:108,58);
    click(); click();
    frames(1200);
    if (paint) check("geoPaint",122,195,88,22,0xd20aff6d);
    else check("geoWrite",155,187,63,15,0x1176c275);
    std::filesystem::copy_file("apps-test.saves.d64","ready.d64");
    if (paint) return 0;

    point(103,64); // Create
    click(); frames(120);
    press(SDLK_F12,2);
    for (char c:std::string("test")) press(c,4);
    press(SDLK_RETURN,4);
    frames(650);
    for (char c:std::string("hello world")) press(c,4);
    frames(80);
    check("Typed text",34,73,46,9,0xd97f6b5d);
    press(SDLK_F12,2);
    point(38,6); // File / Close
    click(); frames(50);
    click(); frames(850);
}
