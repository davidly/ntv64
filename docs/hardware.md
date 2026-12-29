# Hardware and timing

[Back to ntv64](../README.md) · Run commands from the repository root.

## Implementation and scope

The CPU and support headers come from David Lee's
[ntvao at 35662a8](https://github.com/davidly/ntvao/tree/35662a8) under CC0.
The adapted core protects BASIC and KERNAL ROMs and replaces
Apple-1 I/O with callbacks for the revision 3 KERNAL. Reset runs the ROM
memory test. The host supplies text input and RUN/STOP. The ROM handles BASIC, tokenization, line editing and scrolling.

## CPU memory banking

The 6510 data direction register ($0000) and port ($0001) select all
eight standard memory maps without a cartridge. The low three bits
control LORAM, HIRAM and CHAREN. Input pins on these lines read high.
Bits 3, 6 and 7 retain their last driven levels when switched to input.
The emulator does not model charge decay on these pins.

The CPU reads its internal registers at $0000 and $0001. On a CPU
write, the RAM beneath the register captures the byte on the VIC-II
bus during the first half of that clock. The VIC-II and REU access
those physical RAM bytes directly. For example, a sprite at address
zero displays the captured bytes in its first row. The PAL and NTSC
tests cover writes during sprite pointer, refresh, idle and bitmap
fetches, plus an REU swap that leaves the CPU port unchanged.

| Low bits | $A000–$BFFF | $D000–$DFFF | $E000–$FFFF |
| --- | --- | --- | --- |
| 000 or 100 | RAM | RAM | RAM |
| 001 | RAM | Character ROM | RAM |
| 010 | RAM | Character ROM | KERNAL |
| 011 | BASIC | Character ROM | KERNAL |
| 101 | RAM | I/O | RAM |
| 110 | RAM | I/O | KERNAL |
| 111 | BASIC | I/O | KERNAL |

Writes to a visible ROM go to the underlying RAM. Writes to visible I/O
go to the devices. A BASIC PRG beginning with SYS can include a binary
payload through $FFFF. The loader writes it to physical RAM without
triggering hardware registers. Restore the normal map before returning
to BASIC. With the KERNAL hidden, programs must supply their own interrupt
vectors or keep interrupts disabled.

With I/O visible, the VIC-II registers repeat every 64 bytes from
$D000 through $D3FF. The unused registers at $D02F through $D03F
and their mirrors read as $FF. Unconnected bits in $D016, $D018
and the VIC color registers read high. For example, setting the
border to color 5 makes $D020 read back as $F5.

Color RAM at $D800 through $DBFF stores only the low four bits.
The high four bits on a CPU read come from the VIC bus during the
first half of that clock. The same bus supplies all eight bits of
an undriven IO1 or IO2 read. The firmware-free tests compare these
reads with x64sc 3.9 in text, bitmap and extended-color modes on
PAL and NTSC, with video capture both enabled and disabled.

Run `python3 tests/banking.py` after building the CLI to exercise the
memory maps, writes beneath ROM, execution across a bank boundary,
BRK and raster interrupt vectors, and return to BASIC.

## CIA timers and the BASIC clock

Both 6526 chips have 16-bit timers A and B. Programs can read a live
counter, set its reload latch, force a load, start or stop it, and select
one-shot or continuous operation. Timer B can count Timer A underflows.
The timers support pulse and toggle output on PB6 and PB7. Reading the
interrupt control register acknowledges the pending sources. CIA1 drives
IRQ and CIA2 drives edge-triggered NMI. Set `NTV64_CIA=6526` for the
original chip's extra clock of interrupt delay. The default keeps the
shorter delay. Both models track pending counts after a stop, delayed
force loads and latch writes on the reload clock. Timer B decrements
two clocks after a timer A underflow in cascade mode. A taken branch
that stays on the same page polls for NMI and CIA timer IRQ before its
last clock. CLI, SEI and PLP use the previous interrupt mask for the
poll. An NMI during BRK can redirect the vector while leaving the
software interrupt flag set in the stacked status.

The PHI2 timer tests cover startup with and without force load, reload
timing, and the interrupt control register. A separate CIA1 probe uses
24 one-shot settings and checks the return address saved on IRQ entry
against x64sc. This distinguishes an interrupt arriving on the last
clock of an instruction from one the CPU has already sampled.

An NMI arriving before IRQ vector selection can redirect the interrupt
without another stack frame. In serial output mode, Timer A clocks the
byte transfer and completion sets bit 3 in the interrupt control register.
The transmitter buffers one additional byte. In input mode each rising
CNT edge samples SP, most significant bit first. After eight bits the
receiver updates SDR and sets interrupt bit 3. Reading SDR leaves the
interrupt pending until the program reads the interrupt control register.

Set `NTV64_CIA_CABLE=1` to connect CIA1 and CIA2 through a virtual
user-port cable in either frontend. Configure one CIA for serial output
and the other for input. Use $DC0C and $DD0C to send and receive.
The default leaves the chips disconnected. The cable connects the two
emulated chips only. It does not access host serial devices or model
electrical contention when both ends drive the pins.

The KERNAL detects PAL at startup and programs CIA1 Timer A to update
the BASIC jiffy clock. TI measures emulated time. For elapsed host time
when benchmarking an unthrottled program, use a command such as
`time ./ntv64 sieve.bas`. The CPU and timers pause together while the
host waits for input at READY. The monitor keeps running when a SYS
program returns to READY with raster interrupts enabled.

Run `python tests/timers.py` after building the CLI. It tests the counters
directly and runs a generated machine-code PRG that installs interrupt
handlers in RAM, checks timer readback, chains B to A and verifies that
CIA2 can interrupt with ordinary IRQs disabled.

CIA timing is approximate at instruction boundaries. External CNT pulses
and some internal pipeline delays are not modeled. Both CIA time-of-day
clocks count 50 Hz pulses in emulated time. CRA bit 7 selects five or
six pulses per tenth. Reading hours latches the clock until a tenths
read. Writing hours stops it and writing tenths starts it. Set CRB bit 7
to write the alarm instead. An alarm match sets interrupt source bit 2.

## PAL display timing

The [VIC-II timing reference](https://www.cebix.net/VIC-Article.txt)
describes how the display takes the bus on bad lines. The emulator latches
display enable on line $30. On lines $30 through $F7 matching the low
three bits of $D011, the CPU pauses on its first read from cycle 12
through 54. Writes can finish during the three warning cycles before
the 40 display fetches. The raster and CIA timers continue advancing.
A stream of NOPs loses 1,075 CPU clocks per frame at a fixed scroll
setting with the display enabled.

Run `python tests/raster.py` to check the eight scroll offsets, display enable
latch, read and write timing, CIA readback and two raster interrupts that
split the image into three color bands. The scrolling shooter test checks
that bus stalls actually occur during play while the score stays fixed.

Sprite DMA checks the enable bits and Y positions on PAL cycles 55 and
56. Each active sprite claims two CPU clocks for its data, starting at
cycle 58 for sprite 0 and wrapping into the next line for sprites 3–7.
The three warning clocks can overlap earlier fetches. A stream of reads
loses five clocks for one sprite or 19 clocks for all eight on a line.
Vertical expansion repeats rows for 42 fetch lines instead of 21.
The raster test covers each slot, overlapping requests, late enables and
bad lines. The scrolling game reports sprite stalls separately.

### VSP, FLI and line crunch

Build both standalone PAL probes with `python3 games/dma.py`. Start one
at a time and reset to exit.

```sh
./monitor/monitor games/vsp.prg
./monitor/monitor games/fli.prg
```

The Python raster tests compare 10 flexible line distance programs
(1 to 64 delayed lines) and 20 mid-line $D011 changes against PAL
6569R3 captures from x64sc 3.9. The latter switch from bitmap to text,
extended color, an invalid mode or another scroll position and restore
the original mode one line later. The sprite crunch tests exercise
all eight sprite slots before, on and after the critical cycle.

The same 20 mode and scroll probes also run against 8565 captures.
On this revision both edges of the bitmap and extended-color bits
take effect four dots into the store. Twelve $D016 timing probes per
revision compare the full 384-pixel width, including both side borders.

The collision probes move two overlapping sprites across 16 X positions
and read $D01E or $D01F twice, eight clocks apart, at two start times.
On each revision all 64 first reads match x64sc 3.9. Sixteen second
reads differ. Clearing the latch four dots earlier reproduces x64sc
but fails the spritevssprite diagnostic, which also fails in x64sc
on both revisions. The tests record both results and retain the
end-of-read clear pending confirmation on physical hardware.

The Python raster tests also generate 112 temporary programs that use
INC or DEC on $D011. They vary the instruction timing and enable zero,
one, two or eight sprites to test overlapping DMA. Each test compares
the active screen with a stored hash from VICE 3.9 x64sc on PAL 6569R3.
Eight additional programs advance horizontal fine scrolling once per
frame. They compare eight consecutive frames each, including the
leftmost pixels before the first bitmap byte reaches the display.
Another 40 programs move writes to $D016 across both borders and writes
to $D01B, $D01C, $D01D and $D027 across two overlapping sprites. Each
runs on both PAL models. The tests compare the final 320×200 pixels,
including sprite priority and border masking, with x64sc reference hashes
and check both sprite collision registers.
These checks run in `python3 tests/regress.py` without installing VICE.

In the **VSP** probe, a write to $D011 on cycle 22 of line 51 starts
screen fetches eight cells late. Look for the black gap at the top left.
Only 32 cells are fetched on that line, so later rows start eight cells
earlier in memory. This emulates the visible effect. It does not simulate
the RAM corruption possible on some physical C64s.

The **FLI** probe switches among eight screen matrices at $4000–$5FFF
over a single high-resolution bitmap at $6000. Starting on line 52
it writes YSCROLL on cycle 14, after the VIC has sampled its row counter.
This changes colors every scanline while the bitmap advances. The pale
24-pixel stripe on the left is expected. During the three clocks of
bus handover, the VIC gets $FF instead of the screen byte. In modes
using color RAM the low nibble comes from the pending opcode for these
ordinary stores. The last fetch-eligible PAL line is 247.

The opposite timing trick, **line crunch**, cancels a scheduled fetch
after the VIC has entered display state. It can advance the video
counter by 40 while displaying the previous matrix contents.

`python tests/raster.py` checks CPU stalls and matrix data at 54 write timings,
cancellation across the line boundary, and eight complete active images
per demo. Reference hashes use VICE 3.9 x64sc, PAL 6569R3, unfiltered,
with a 320 by 200 crop starting at (32,35) in its 384 by 272 output.
Hash the C64 palette indices in row order, one byte per pixel. The same
crop starts at (32,36) in ntv64. See sections 3.14.3–3.14.6 of the
[VIC-II timing reference](https://www.cebix.net/VIC-Article.txt).

### Extended background color mode

Run `python3 games/ecm.py` and `./monitor/monitor games/ecm.prg`.
Each column shows the same letters on a different background. The top
two bits of the screen code select $D021 through $D024. The remaining
six bits select one of 64 glyphs. In the central stripe the program
turns on multicolor mode, then bitmap mode, then turns multicolor off.
With ECM active, all three combinations produce black pixels on lines
102 through 149. The foreground mask still controls sprite priority
and collisions. See the [VIC-II graphics modes](https://www.cebix.net/VIC-Article.txt),
sections 3.7.3.5 through 3.7.3.8.

The PAL raster test checks every active pixel over eight frames. To
compare on hardware, load the generated PRG with secondary address 1
and enter `SYS 49152`. Reset to exit.

### Sprite crunch and data fetches

Run `./monitor/monitor games/crunch.prg` to compare three copies of
one 64-byte sprite. The cyan saucer is 21 lines tall. The green sprite
uses vertical expansion for 42 lines. The yellow sprite starts expanded,
then the program clears its expansion bit in $D017 on cycle 15 of line
112. This changes the starting byte of its next row from 0 to 1. The
six-bit counter wraps before reaching the normal stopping value, so
the result spans 43 lines. Reset with Command+R or Ctrl+R. Run
`python3 games/crunch.py` to rebuild the demo.

Each PAL sprite slot uses four successive half-clocks to fetch the pointer
and three data bytes. The running monitor loads the three bytes together
into a 24-bit shift register. Counting from dot 0 of the pointer clock,
the sprite holds its last pixel at dot 3, stops at dot 10 and reloads
at dot 12. X matches resume at dot 15. Drawing and collision detection use the
same stream of dots. An X write before the match can move the sprite
or miss the beam. Once output starts, changing X cannot move or replay
that row. The PAL X counter wraps from 503 to 0, so values 504 through
511 never match. Paused BASIC still uses a snapshot of sprite RAM.
The [VIC-II reference](https://www.cebix.net/VIC-Article.txt) describes
the special cycle-15 counter update in rule 7a of the sprite timing section.

`python tests/raster.py` checks writes on cycles 14, 15 and 16, all eight
slots, a screen page change between fetches, counter wrap and
termination. It also compares every sprite pixel of the demo against
the source bytes for eight consecutive frames.

### Mid-scanline color bars

Run `./monitor/monitor games/raster.prg` for an animated example. The demo
turns off the text display, waits for the PAL frame boundary and writes
seven colors to the border register $D020 during each 63-clock line.
The pattern scrolls up one row per frame. Press Command+R or Ctrl+R to
reset. Rebuild the PRG with `python3 games/raster.py`.

The monitor draws up to the beam position before a video register change,
a VIC bank change, a color RAM write or a write to display RAM in the
active bank. A collision register read also draws the preceding pixels
before clearing its latch. The collision is readable one clock after
the shifter produces the overlapping pixels. Acknowledge the separate
interrupt flags by writing $04 for sprite collisions or $02 for
sprite/background collisions to $D019. PAL timing uses eight dots per clock, with
the X coordinate starting at 404, wrapping at 504 and reaching the
40-column picture at 24. A register write affects the eight-dot group
associated with its final CPU clock. The monitor presents complete
frames, including borders, whether or not
the program uses raster IRQs. At READY it shows live memory for editing
and cursor blink.

`python tests/raster.py` checks the horizontal boundaries of color and scroll
changes, overlapping sprites, collision reads, and consecutive demo frames.

### Open borders and graphics fetches

Run `./monitor/monitor games/borders.prg` to see the color bars cross
the left and right edges in the normally closed top border. The blue
background also extends through the bottom border. Press Command+R or
Ctrl+R to reset. Rebuild the demo with `python3 games/borders.py`.

The same script builds eight sprite probes. Run
`./monitor/monitor games/mux71.prg` to see sprite 7 in the open right
border and four more times in the playfield. The first digit selects
sprite 4 through 7. The second selects the left (0) or right (1) edge.
The raster suite compares eight complete frames of each probe with
the shared 384 by 271 pixel area of x64sc 3.9 PAL 6569R3.

The demo changes the row count on line 248 to miss both bottom border
comparisons. It then switches from 40 to 38 columns in PAL cycle 56,
after the narrow closing edge and before the wide one. Restoring 40
columns on cycle 62 keeps the border open into the following line.
The monitor tracks both border flip-flops and draws sprites in exposed
areas. Idle graphics use the VIC bank’s final byte in standard text mode.

The [PAL VIC-II timing diagrams](https://www.cebix.net/VIC-Article.txt)
describe the separate matrix and graphics accesses. On a bad line the
VIC fetches screen and color data into a 40-cell buffer starting at
cycle 15. Graphics fetches start on cycle 16, twelve dots before output.
Text and bitmap bytes already fetched survive later memory writes.
Horizontal fine scroll controls when the next byte enters the shifter.

`python tests/raster.py` checks adjacent clock values around the two horizontal
comparisons, vertical openings, sprites, idle data, glyph and color RAM
writes, and synchronization of the demo across frames. It also checks
each sprite fetch phase, X writes on either side of a match, and the
last blocked and first available X matches during reload.

### Automatic PAL and NTSC selection

Both frontends choose a video standard at startup. The monitor shows
it in the title bar. At the BASIC prompt, `PRINT PEEK(678)` reports 1
for PAL or 0 for NTSC. Selection uses the first applicable rule.

1. An explicit `NTV64_VIC` model wins. Unset it or use `auto` for detection.
2. A personal entry in the text file named by `NTV64_VIDEO_DB` wins over
   the built-in tables.
3. The built-in tables identify the tested PAL release of Raid on Fort
   Knox Deluxe and single-standard cartridge ROMs from MAME. Matching
   uses file size and CRC32. For MAME, the emulator checks ROM banks
   in order, excluding CRT headers and mirrored bytes.
4. The filename can contain `(NTSC)`, `[NTSC]`, `(PAL)` or `[PAL]` in
   any letter case. Directory names are ignored.
5. Unknown files, conflicting tags and startup without a file use PAL.

For example, `./monitor/monitor "My Game (NTSC).prg"` selects NTSC
unless a higher-priority rule applies. Disk swaps leave the running
machine alone. Command+Shift+R on Mac or Ctrl+Shift+R elsewhere changes
standards for this session and performs the same cold reset as Ctrl+R.
Cartridges reboot and disks remain mounted. Reload standalone programs
after a reset. The shortcut does not change your database.

#### Personal video database

Generate entries from your own files, then point either frontend at
the database. The emulator reads it offline without Python.

```sh
python3 video-db.py NTSC "My Game.prg" > "$HOME/ntv64-video.txt"
python3 video-db.py PAL "Another Game.d64" >> "$HOME/ntv64-video.txt"
export NTV64_VIDEO_DB="$HOME/ntv64-video.txt"
```

In PowerShell use `python video-db.py NTSC game.prg | Out-File -Encoding ascii video.txt`
and `$env:NTV64_VIDEO_DB=(Resolve-Path video.txt).Path`. Each row has
the whole file's decimal byte count, hexadecimal CRC32 and uppercase
standard, for example `174848 bc2f66b4 PAL`. The first matching row wins.
Blank lines and lines beginning with # are ignored. Files up to 4 MiB
are fingerprinted. Renames preserve matches. Saving changes to a disk
image can change its checksum.

The [MAME cartridge metadata](https://github.com/mamedev/mame/blob/master/hash/c64_cart.xml)
is CC0-1.0. To regenerate the compiled table from a local XML copy,
run `python3 import-video.py c64_cart.xml > video-carts.hxx` and rebuild.
Only entries explicitly marked PAL or NTSC with a single ROM in the
roml area qualify. Cartridge hardware support still applies. Games tested
on both standards remain eligible for filename selection.

### VIC-II timing options

For NTSC, run `NTV64_VIC=6567R8 ./ntv64` or
`NTV64_VIC=6567R8 ./monitor/monitor`. In PowerShell set
`$env:NTV64_VIC="6567R8"` before launching. This selects 65 clocks per
line, 263 lines per frame, a 1,022,727 Hz machine clock and 60 Hz CIA
mains input. The SID and 1541 synchronization follow the machine clock.
BASIC reports `PEEK(678)` as 0. The monitor keeps the same window size
and pads the lower border. The older 64-clock NTSC chip is unsupported.
The game suite selects the appropriate model for each checkpoint.

Run `python3 tests/raster.py` with local firmware to check NTSC video
against 511 VICE 3.9 x64sc references. Each generated program must match
for three consecutive frames. The reference area is 384 by 200 pixels
starting at (0,23) in an unfiltered 384 by 247 capture. It includes
both side borders. The tests vary sprite priority, multicolor mode,
X expansion, color and border timing. They also move sprites across
the beam, change shared colors and pulse the screen width selector
near the right border. Another 56 cases switch between 24 and 25 rows
and 75 cancel sprite Y expansion during display. Nine cases reuse two sprite
channels at three heights in a single frame. Twelve cases enable
sprites or vertical expansion on clocks 53 through 58. A clock 56
sprite enable misses the expansion test and gives sprite 0 too little
warning to fetch its first byte. The suite also checks 180 timed
INC/DEC writes to YSCROLL, 27 bitmap mode switches, six vertical
delays and one full-screen FLI bitmap with a new matrix on each line.

The firmware-free tests check CIA 2 bank changes during a bitmap fetch
on PAL and NTSC. Switching between banks 1 and 2 exposes one byte
from bank 3. Releasing a single low bank pin through $DD02 delays
the change by one fetch. Stores into zero page and the stack page
also respect bytes already fetched by the VIC.

The sprite DMA tests time writes to sprite pointers, sprite data,
the screen base and both CIA 2 bank registers across all eight slots.
They check 1,536 combinations on PAL and NTSC with single and adjacent
sprites. An INC or DEC can finish one clock later than STA before the
CPU stalls because its last two bus cycles are writes.

The firmware-free raster tests also sweep all eight sprites through
X=256..511 against two sets of four fixed positions. The 73,728 collision
samples cover standard, multicolor and double-width sprites. They
include X=384..391, where the 6567R8 repeats the comparison and DMA
can block either opportunity. Light pen tests cover all 65 clocks.
Another 16,384 reads of $D012 check sprite DMA across the NTSC frame
boundary with Y expansion on and off. Sprite Y values 0 through 6
can match lines 256 through 262 before the counter wraps.
The reuse tests change two active sprites' Y positions before wrap
and compare reads of both the raster and collision registers with VICE.

Collision IRQ tests check the return address on the CPU stack with
execution continuous and with a host return after every instruction.
They vary the overlap position one pixel at a time on PAL and NTSC.
On NTSC they also enable raster and CIA 1 timer interrupts alongside
the collision request to check which instruction gets interrupted.

On PAL and NTSC the CPU can still read the previous raster number on
the first clock of line zero. Tests check both raster registers and
interrupt acknowledgement across that boundary. They also write the
raster target through $D011 and $D012 during display and with rendering
off. A new match sets the interrupt flag even if masked. Changing both
the target and line together while they still match keeps an
acknowledged interrupt cleared.

The NTSC probes start synchronizing at line 249. Each failed pair of
raster reads takes 129 clocks, moving the next attempt one clock earlier
over two lines. This keeps the register changes on the intended scanline
even with only seven lines above raster 255. The cycle 56 test opens
the side border and checks that the final hires bitmap cell supplies
the background color on both sides of the line break.

The default is the MOS 6569. To try the later MOS 8565 timing, run
`NTV64_VIC=8565 ./monitor/monitor games/crunch.prg` from the repo root.
The command-line emulator accepts the same environment variable.

All PAL models use 63 clocks per line and 312 lines per frame. Counting
from dot 0 of a CPU write cycle, sprite priority and horizontal expansion
change at dot 2. Sprite X takes effect at the next clock. Sprite multicolor
mode changes at dot 3 on the 6569 and dot 2 on the 8565. Sprite color
changes reach the display four dots before border color changes.
On the 8565 the first affected dot turns light gray if the pixel
selects the written register, even when writing the same value.

These timing choices follow the
[VICE cycle renderer](https://github.com/VICE-Team/svn-mirror/blob/main/vice/src/viciisc/vicii-draw-cycle.c).
The CPU still groups accesses by instruction. All models share a base palette.

### Light pen and PAL hardware probe

Run `./monitor/monitor games/lightpen.prg` and left-click the screen.
One click schedules a pulse at the next visit to that point, including
when the TV cabinet is hidden. A center click reads X=$5C and Y=$97.
X counts pairs of dots. Y wraps at 256. At the BASIC prompt the clock
is paused, so a click takes effect when emulation resumes.

CIA1 PB4 shares the pen input with joystick 1 fire. A falling edge samples
the beam on the next clock. Only the first trigger per frame latches
$D013/$D014. Holding PB4 low across the frame boundary gives $D1,$00.
Bit 3 in $D019 records the interrupt and $D01A enables its delivery.
Write 8 to $D019 to acknowledge it. The early `NTV64_VIC=6569R1`
model raises this interrupt only on the held-low frame retrigger.
The 8565 PB4 latch reads one X unit earlier than the 6569 for the same
clock. See [VICE light pen timing](https://github.com/VICE-Team/svn-mirror/blob/main/vice/src/viciisc/vicii-lightpen.c).

For a hardware comparison, transfer `games/lightpen.prg` to a PAL C64
disk as LIGHTPEN. Leave joystick port 1 empty for the PB4 test.
Use `LOAD"LIGHTPEN",8,1` then `SYS 49152`. The program drives PB4
itself. Photograph the first two rows and record the VIC chip marking.
Reset to exit. Rebuild with `python3 games/lightpen.py`.

| Reading in hex | X | Y | IRQ bit 3 |
| --- | --- | --- | --- |
| PB4 EDGE | 46 on 6569 and 6569R1, 45 on 8565 | 28 | 08, or 00 on R1 |
| HELD LOW | D1 | 00 | 08 |

The probe synchronizes using two raster reads 62 clocks apart, then
drives PB4 on cycle 30 of line 40. These readings match VICE 3.9 x64sc
on its three PAL models. Physical hardware confirmation is still open.
LIVE keeps
the latest coordinates and leaves any live interrupt flag set until reset.

### Optional PAL display filter

Use `NTV64_PAL=1 ./monitor/monitor games/crunch.prg` to try the filter.
It reduces chroma bandwidth more than luma and averages the color
differences with the preceding scanline, approximating a PAL receiver
delay line. The filter affects the screen only. It does not simulate
the RF carrier, dot crawl, phosphor persistence or light pen sensitivity.
Omit the variable for the original sharp image.

## Undocumented 6510 instructions

The CPU implements 93 undocumented opcodes and the 12 JAM encodings.
JAM stops instruction execution until reset. Unstable instructions use a
deterministic model, including a $EE constant for XAA and immediate LAX.
Results can differ on physical chips.

Run `python tests/opcodes.py` to check 151 documented and 93 undocumented
opcodes against 2,440,000 [NMOS 6502 test cases](https://github.com/SingleStepTests/65x02/tree/2f6980a2d95757486c7bee24355c360e40e2a224/6502/v1).
Pass an optional cache directory as the first argument. The harness compares final
registers, flags, listed memory and total cycles. Individual bus accesses
are outside its scope. Separate tests check each JAM and recovery on reset.

`python tests/scroll.py` also plays a temporary variant of the scrolling shooter.
It checks that LAX and AXS execute repeatedly in the sprite sorting loop
while the player moves and fires. To play that variant yourself, run

```sh
python3 tests/scroll-opcodes.py /tmp/sort.prg
./monitor/monitor /tmp/sort.prg
```
