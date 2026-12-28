# Raspberry Pi Zero 2 W

Use Raspberry Pi OS Lite 64-bit with SSH enabled, HDMI connected before boot
and a keyboard on the USB OTG port. The Pi build runs the SDL monitor on
the console. The usual desktop builds never access GPIO. The Pi version uses
the [Linux GPIO v2 interface](https://docs.kernel.org/userspace-api/gpio/chardev.html)
directly on gpiochip0 and checks for the pinctrl-bcm2835 controller.

## Wire with power disconnected

Use passive, single-button Atari-style joysticks and **male** DE-9
(DB9) breakouts. Follow the numbered terminals, since the solder side
mirrors the mating face. Wire colors vary. Before connecting the Pi, check
continuity between terminal 8 and each signal only when its switch closes.
Leave terminals **5, 7 and 9 disconnected**. No joystick supply is needed.
Never connect a 5 V signal to a GPIO. Do not attach powered controllers,
autofire circuits or a real computer to these breakouts.

Each entry below gives the physical 40-pin header number followed by the
BCM GPIO number in parentheses. Start with port 2 for most games.

| Switch | DB9 | Port 2 header (GPIO) | Port 1 header (GPIO) |
|---|---:|---:|---:|
| Up | 1 | 11 (17) | 29 (5) |
| Down | 2 | 13 (27) | 31 (6) |
| Left | 3 | 15 (22) | 32 (12) |
| Right | 4 | 16 (23) | 33 (13) |
| Fire | 6 | 18 (24) | 35 (19) |
| Common | 8 | 14 (GND) | 34 (GND) |

| Accessory | Header (GPIO) | Other end |
|---|---:|---|
| Normally open reset switch | 38 (20) | 39 (GND) |
| Normally open shutdown switch | 40 (21) | 30 (GND) |
| Red monitor running LED | 36 (16) | 25 (GND) |
| Green 1541 LED | 37 (26) | 20 (GND) |

For **each LED**, connect the output through its own 470 Ω resistor to
the long lead (anode). Connect the short lead (cathode) to ground.
Grounds can share a breadboard rail. Inputs use internal pull-ups.
Unused accessories can be left unplugged. The Pi build still reserves
all fourteen GPIOs. Disable conflicting overlays such as I²S audio.

See the [header diagram](https://pinout.xyz/), [Pi electrical guidance](https://www.raspberrypi.com/documentation/computers/raspberry-pi.html)
and [C64 connector table](https://www.c64-wiki.com/wiki/Control_Port).

## First power-up

Run from the checkout as your regular Pi user with access to the gpio
group. The installer uses sudo for packages and system service changes.
Keep the checkout in a permanent location without spaces.

```sh
bash pi/install.sh --diagnostic
./pi/diagnostic
```

No ROMs are needed for this step. Look for red, green, then both LEDs.
After three seconds red stays on and green follows any switch. Exercise
both sticks, diagonals, fire and both buttons. The terminal should show
only the pressed controls. Reset and shutdown have no effect in this
utility. Exit with Ctrl+C before opening the emulator.

Supply the four authorized [ROM files](../roms/SHA256) under roms/.
The local monitor embeds firmware, so keep it private. Build and launch
from the Pi's local console before enabling automatic boot.

```sh
bash pi/install.sh
SDL_VIDEODRIVER=kmsdrm SDL_AUDIODRIVER=alsa NTV64_FULLSCREEN=1 ./pi/monitor
```

Use Ctrl+Q to exit. Physical joysticks remain connected independently of
F9, F12 and keyboard release. Set NTV64_SWAP_PORTS=1 to reverse the
two sockets. Reset acts like Ctrl+R and discards unsaved work. The red
LED indicates the monitor is running. Green follows the actual 1541
VIA LED bit in full drive mode, including drive error flashes. Host-side
disk shortcuts do not operate that LED.

## Boot to the game library

Run `./pi/launcher` to browse the local games with either GPIO joystick or
the keyboard. Move up or down, page left or right, and press Fire to play.
The launcher releases the pins and display while the monitor runs.
**In a launched game, the physical reset button returns to the library**
instead of resetting the machine. Use Ctrl+R to reset in place. F8 also
returns to the list. Save first. The three-second shutdown hold works in
both the library and a launched game when running under the boot service.

After checking the wiring and SSH access, run `bash pi/install.sh --boot-launcher`
to enable this menu at the next boot. To preview the unit without changing
boot settings, use `bash pi/install.sh --unit launcher`. The normal
`--boot` option switches back to BASIC. Stop the service before rebuilding.

## Boot directly to BASIC

Verify SSH access first. The following installs and enables the service
on the **next boot**. It takes over tty1 without logging in a shell.
Keep the Pi user and checkout in place. The monitor runs as that user.

```sh
bash pi/install.sh --boot
sudo reboot
```

The service starts fullscreen with KMSDRM, ALSA and full 1541 emulation
for mounted disks. It reads optional one-per-line settings from
/etc/default/ntv64, for example NTV64_SWAP_PORTS=1 or NTV64_PAL=1.
Use SSH or Ctrl+Alt+F2 for maintenance. After updates, stop the service,
run bash pi/build.sh and start it again.

**Save and close files before shutdown.** Hold the shutdown button for
three seconds. The monitor exits with status 42. Only the installed boot
service interprets that status as a request for Linux to power off.
A manual launch simply returns to the shell. Normal quit, reset and a
failed startup never request poweroff. Both buttons must be released
after boot before they work. A request detected during a 1541 write is
ignored until you release and try again. This cannot save open BASIC
programs or incomplete disk operations. The red LED goes out before Linux
finishes shutting down. Wait for shutdown to complete before unplugging.
The switch does not disconnect power or start a halted Pi.

```sh
journalctl -b -u ntv64.service
sudo systemctl stop ntv64.service
./pi/diagnostic
sudo systemctl start ntv64.service
```

To restore normal console boot, run bash pi/install.sh --disable and
reboot. This leaves the disabled unit on disk. For a blank screen check
the journal, HDMI connection, KMS driver and SDL video backend. For
audio check ALSA device selection. For GPIO errors check group membership,
pin conflicts and the chip label. Do not run the monitor as root.

## Development checks

On Linux, bash pi/test.sh uses mock GPIO calls and needs neither hardware
nor ROMs. bash pi/build.sh --diagnostic builds just the tester. With
local ROMs, bash pi/build.sh builds both programs. The monitor's --smoke
and --benchmark modes bypass GPIO. To preview the unit without installing
it, use bash pi/install.sh --unit.
