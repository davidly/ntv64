#pragma once
#include <cerrno>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <fcntl.h>
#include <linux/gpio.h>
#include <sys/ioctl.h>
#include <unistd.h>

namespace panel {
// Linux GPIO line offsets, in CIA port order (A is joystick 2).
constexpr unsigned inputs[]={17,27,22,23,24, 5,6,12,13,19, 20,21};
constexpr unsigned outputs[]={16,26};
constexpr unsigned power=1,activity=2,resetBit=1<<10,shutdownBit=1<<11;
constexpr int shutdownExit=42;

struct Button {
    bool down=false,armed=false;
    uint32_t since=0;
    // Require a stable release after boot or a previous press. Subtraction
    // in SDL's unsigned tick domain also works across the 49-day wrap.
    bool update(bool pressed,uint32_t now,uint32_t hold) {
        if (pressed!=down) {
            down=pressed;
            since=now;
        }
        if (!down && now-since>=40) armed=true;
        if (!down || !armed || now-since<hold) return false;
        armed=false;
        return true;
    }
};

enum class Action { none, reset, shutdown };
struct Controls {
    Button reset,shutdown;
    Action update(unsigned bits,uint32_t now,bool swap,bool writing,uint8_t *ports) {
        ports[swap]=bits&31;
        ports[!swap]=(bits>>5)&31;
        // Never queue a reset or shutdown to fire later after button release.
        // Require a new hold if the drive was writing at the deadline.
        bool stop=shutdown.update(bits&shutdownBit,now,3000);
        bool restart=reset.update(bits&resetBit,now,40);
        if (writing) return Action::none;
        if (stop) return Action::shutdown;
        if (restart && !(bits&shutdownBit)) return Action::reset;
        return Action::none;
    }
};

// One atomic read of both sticks and buttons, independent of emulated
// CIA access frequency. Claim only these lines, never the entire chip.
class GPIO {
    int in=-1,out=-1;
    unsigned last=0;
    template<size_t N>
    static int request(int chip,const unsigned (&pins)[N],uint64_t flags) {
        gpio_v2_line_request req{};
        req.num_lines=N;
        for (size_t i=0;i<N;++i) req.offsets[i]=pins[i];
        req.config.flags=flags;
        std::strcpy(req.consumer,"ntv64");
        if (ioctl(chip,GPIO_V2_GET_LINE_IOCTL,&req)<0) return -1;
        return req.fd;
    }
public:
    GPIO()=default;
    GPIO(const GPIO&)=delete;
    GPIO& operator=(const GPIO&)=delete;
    ~GPIO() {
        if (out>=0) {leds(0); close(out);}
        if (in>=0) close(in);
    }
    bool start() {
        int chip=open("/dev/gpiochip0",O_RDONLY|O_CLOEXEC);
        if (chip<0) return false;
        gpiochip_info info{};
        if (ioctl(chip,GPIO_GET_CHIPINFO_IOCTL,&info)==0) {
            if (std::strcmp(info.label,"pinctrl-bcm2835")) {
                std::fprintf(stderr,"Unexpected GPIO controller %s\n",info.label);
                errno=ENODEV;
            } else {
                in=request(chip,inputs,GPIO_V2_LINE_FLAG_INPUT |
                           GPIO_V2_LINE_FLAG_ACTIVE_LOW | GPIO_V2_LINE_FLAG_BIAS_PULL_UP);
                if (in>=0) out=request(chip,outputs,GPIO_V2_LINE_FLAG_OUTPUT);
            }
        }
        int error=errno;
        close(chip);
        errno=error;
        return out>=0;
    }
    bool readPins(unsigned& bits) {
        gpio_v2_line_values values{};
        values.mask=(1u<<12)-1;
        if (ioctl(in,GPIO_V2_LINE_GET_VALUES_IOCTL,&values)<0) return false;
        bits=unsigned(values.bits);
        return true;
    }
    bool leds(unsigned bits) {
        if (bits==last) return true;
        gpio_v2_line_values values{};
        values.mask=power|activity;
        values.bits=bits;
        if (ioctl(out,GPIO_V2_LINE_SET_VALUES_IOCTL,&values)<0) return false;
        last=bits;
        return true;
    }
};
}
