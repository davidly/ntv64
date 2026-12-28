// Fixed workload independent of installed games, firmware contents and SDL drivers.
static int benchmark(bool analog) {
    vic::phase=0; // Anchor the synthetic workload at the start of a frame.
    banking::direction=0x2f;
    banking::latch=0x35;
    cpu.pc=0xc000;
    cpu.fInterruptDisable=true;
    // Copy characters, mix in the raster counter and move sprite 0.
    static constexpr uint8_t program[]={
        0xbd,0x00,0x04, // LDA $0400,X
        0x4d,0x12,0xd0, // EOR $D012
        0x9d,0x00,0x04, // STA $0400,X
        0xe8,           // INX
        0xd0,0xf4,      // BNE $C000
        0xee,0x00,0xd0, // INC $D000
        0x4c,0x00,0xc0  // JMP $C000
    };
    std::copy_n(program,sizeof program,memory+cpu.pc);
    memory[0xd011]=0x1b;
    memory[0xd016]=8;
    memory[0xd018]=0x18; // screen at $0400, generated font at $2000
    for (int i=0;i<2048;++i) memory[0x2000+i]=uint8_t(i*37+i/8);
    for (int i=0;i<1000;++i) {
        memory[0x400+i]=uint8_t(i);
        memory[0xd800+i]=uint8_t(i%15+1);
    }
    memory[0xd015]=255;
    for (int i=0;i<8;++i) {
        memory[0x7f8+i]=uint8_t(128+i);
        memory[0xd000+2*i]=uint8_t(40+i*28);
        memory[0xd001+2*i]=uint8_t(70+i*18);
        memory[0xd027+i]=uint8_t(1+i);
    }
    auto& timer=cia::chips[0].timers[0];
    timer.control=1;
    timer.stages=3;
    audio.outputEnabled=false;
    for (int i=0;i<3;++i) {
        audio.write(7*i+1,uint8_t(8+5*i),0);
        audio.write(7*i+6,0xf0,0);
        audio.write(7*i+4,0x21,0);
    }
    audio.write(24,15,0);
    const char *mode=std::getenv("NTV64_1541");
    if (mode && !strcmp(mode,"1")) {
        drive::powerOn(dos1541Rom);
        drive::balance=7LL*machine::clockHz;
        drive::catchUp(); // Finish reset before installing the test program.
        drive::processor.pc=0x200;
        // Poll VIA timer 1 and store the low byte in drive RAM.
        static constexpr uint8_t poll[]={0xad,0x04,0x18,0x85,0x10,0x4c,0,2};
        std::copy_n(poll,sizeof poll,drive::ram+0x200);
    }

    unsigned clocks=0;
    uint32_t checksum=0;
    auto runFrames=[&](unsigned count) {
        while (count--) {
            auto frame=vic::frames;
            do {
                unsigned cycles=cpu.emulate(audio.slice());
                if (!cycles || cpu.jammed || drive::processor.jammed) return false;
                audio.finish(cycles,false,false);
                clocks+=cycles;
            } while (vic::frames==frame);
            raster(false);
            if (analog) palDisplay();
            // Consume the rendered image even in optimized headless builds.
            for (auto pixel:pixels) checksum+=pixel;
        }
        return true;
    };
    if (!runFrames(20)) return 1;
    clocks=checksum=0;
    constexpr unsigned frames=500;
    auto start=std::chrono::steady_clock::now();
    if (!runFrames(frames)) return 1;
    double elapsed=std::chrono::duration<double>(std::chrono::steady_clock::now()-start).count();
    printf("Monitor benchmark (%s, 1541 %s, PAL filter %s, headless)\n",
           vic::ntsc ? "NTSC" : "PAL",drive::enabled() ? "on" : "off",analog ? "on" : "off");
    printf("%u frames, %u clocks, checksum %08x in %.4f s\n",frames,clocks,checksum,elapsed);
    printf("%.3f MHz, %.1f FPS, %.1f%% of real time\n",
           clocks/elapsed/1e6,frames/elapsed,100.0*clocks/machine::clockHz/elapsed);
    return 0;
}
