// Observe the unmodified StoryTllr64 game. The input loops and lower
// screen address are specific to the pinned Part 1 disk.
static void testQueen(SDL_Window *w,unsigned ms) {
    static int step=0;
    static bool restore=std::getenv("NTV64_TEST_RESTORE")!=nullptr;
    static unsigned last=0;
    if (ms>45000) {
        fprintf(stderr,"Queen timeout at step %d, PC $%04x\n",step,cpu.pc);
        exit(1);
    }
    if (joystickMode) {
        SDL_Event e{};
        e.type=SDL_KEYDOWN;
        e.key.keysym.sym=SDLK_F9;
        handle(e,w);
    }
    if (!keys.empty() || memory[198] || selected || ms-last<250) return;
    auto send=[&](const char *command){
        SDL_Event e{};
        e.type=SDL_TEXTINPUT;
        SDL_strlcpy(e.text.text,command,sizeof e.text.text);
        handle(e,w);
        if (*command!=' ' && *command!='y') {
            e={};
            e.type=SDL_KEYDOWN;
            e.key.keysym.sym=SDLK_RETURN;
            handle(e,w);
        }
        last=ms;
    };
    if (cpu.pc==0x2aba || cpu.pc==0x2abd) {
        send(restore && step==1 ? "y" : " ");
        return;
    }
    if (cpu.pc!=0x979 && cpu.pc!=0x97c) return;
    auto screen=vic::source(0x3400);
    std::string text;
    for (int i=520;i<1000;++i) {
        int c=screen[i]&63;
        text+=c<32 ? c+64 : c;
    }
    struct Action { const char *room,*command; };
    static const Action play[]={
        {"HOTEL ROOM","take brochure"},{"HOTEL ROOM","save"},{"HOTEL ROOM","south"},
        {"HALLWAY","save"},{"HALLWAY","south"},{"ELEVATOR","north"},
        {"HALLWAY","north"},{"HOTEL ROOM","inventory"},{"HOTEL ROOM",nullptr}
    };
    static const Action reload[]={
        {"HOTEL ROOM","load"},{"HALLWAY","inventory"},{"HALLWAY",nullptr}
    };
    auto action=restore ? reload[step] : play[step];
    if (text.find(action.room)!=0) return;
    if (!restore && step==1 && text.find("TAKEN")==std::string::npos) return;
    if (!action.command) {
        if (text.find("CARRYING")==std::string::npos || text.find("BROCHURE")==std::string::npos) return;
        if (memory[0x98]) { fprintf(stderr,"Unclosed room channel\n"); exit(1); }
        puts(restore ? "Restart passed: restored hallway and brochure" :
                       "Queen passed: returned to the hotel room with the brochure");
        exit(0);
    }
    printf("%s > %s\n",action.room,action.command);
    send(action.command);
    ++step;
}
