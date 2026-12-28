#include "gpio.hxx"
#include <csignal>

static volatile sig_atomic_t done=0;
static void finish(int) {done=1;}

int main() {
    std::signal(SIGINT,finish);
    std::signal(SIGTERM,finish);
    panel::GPIO gpio;
    if (!gpio.start()) {perror("Cannot claim Pi GPIO"); return 1;}
    puts("LED test: red, green, then both. Buttons only report here. Ctrl+C exits.");
    constexpr const char *names[]={"2 up","2 down","2 left","2 right","2 fire",
                                   "1 up","1 down","1 left","1 right","1 fire","reset","shutdown"};
    unsigned prev=~0u;
    for (unsigned step=0;!done;++step) {
        unsigned bits;
        if (!gpio.readPins(bits)) {perror("Pi GPIO"); return 1;}
        unsigned leds=step<100 ? panel::power : step<200 ? panel::activity :
                      step<300 ? 3 : panel::power|(bits ? panel::activity : 0);
        if (!gpio.leds(leds)) {perror("Pi GPIO"); return 1;}
        if (bits!=prev) {
            printf("Pressed");
            if (!bits) printf(" none");
            for (unsigned i=0;i<12;++i)
                if (bits&(1u<<i)) printf("  %s (GPIO%u)",names[i],panel::inputs[i]);
            puts("");
            fflush(stdout);
            prev=bits;
        }
        usleep(10000);
    }
}
