// Link only into the simulated GPIO test. No real device is opened.
#include "gpio.hxx"
#include <cassert>
#include <cstdarg>
#include <cstdlib>
#include <sys/eventfd.h>

static int chip=-1,inputs=-1,outputs=-1;
static unsigned switches=0,lights=0;
static bool wrongChip=false;
extern "C" int __wrap_open(const char *name,int) {
    assert(!strcmp(name,"/dev/gpiochip0"));
    return chip=eventfd(0,EFD_CLOEXEC);
}
extern "C" int __wrap_ioctl(int fd,unsigned long op,...) {
    va_list args;
    va_start(args,op);
    if (op==GPIO_GET_CHIPINFO_IOCTL) {
        assert(fd==chip);
        auto info=va_arg(args,gpiochip_info*);
        strcpy(info->label,wrongChip ? "other" : "pinctrl-bcm2835");
    } else if (op==GPIO_V2_GET_LINE_IOCTL) {
        assert(fd==chip && !wrongChip);
        auto req=va_arg(args,gpio_v2_line_request*);
        bool input=req->num_lines==12;
        assert(input || req->num_lines==2);
        for (unsigned i=0;i<req->num_lines;++i)
            assert(req->offsets[i]==(input ? panel::inputs[i] : panel::outputs[i]));
        if (input) assert(req->config.flags==(GPIO_V2_LINE_FLAG_INPUT |
                             GPIO_V2_LINE_FLAG_ACTIVE_LOW | GPIO_V2_LINE_FLAG_BIAS_PULL_UP));
        else assert(req->config.flags==GPIO_V2_LINE_FLAG_OUTPUT);
        req->fd=eventfd(0,EFD_CLOEXEC);
        (input ? inputs : outputs)=req->fd;
    } else {
        auto values=va_arg(args,gpio_v2_line_values*);
        if (op==GPIO_V2_LINE_GET_VALUES_IOCTL) {
            assert(fd==inputs && values->mask==4095);
            values->bits=switches;
        } else {
            assert(op==GPIO_V2_LINE_SET_VALUES_IOCTL && fd==outputs && values->mask==3);
            lights=values->bits;
        }
    }
    va_end(args);
    return 0;
}

int main() {
    {
        panel::GPIO gpio;
        wrongChip=true;
        assert(!gpio.start());
    }
    wrongChip=false;
    {
        panel::GPIO gpio;
        assert(gpio.start());
        for (switches=0;switches<4096;++switches) {
            unsigned bits;
            assert(gpio.readPins(bits) && bits==switches);
            assert(gpio.leds(bits&3) && lights==(bits&3));
        }
    }
    assert(!lights);
    puts("Simulated GPIO passed chip rejection, input/output requests, all switch states and LED cleanup");
}
