# Audio examples and tests

[Back to ntv64](../README.md) · Run commands from the repository root.

## SID sound

Run `./monitor/monitor sound.bas` or `./ntv64 sound.bas`. The example cycles
through triangle, sawtooth, pulse and noise using all three voices.
At READY. type RUN to repeat it. Try a sustained tone in direct mode:

```basic
S=54272:POKE S+24,8:POKE S,69:POKE S+1,29
POKE S+5,35:POKE S+6,166:POKE S+4,17
```

Enter `POKE S+4,16` to release the note or `POKE 54296,0` to silence all
voices. As on hardware, returning to READY. does not close a voice's gate.

Both frontends use SDL2 for 48 kHz mono playback. The first nonzero SID
write opens the default audio device. A missing device produces a warning
and BASIC continues silently. Set `NTV64_MUTE=1` to skip opening the device.
In Ubuntu under WSLg, leave the WSLg PulseAudio connection enabled. A Lima
VM with only X11 forwarding needs separate audio routing for audible sound.

The [SID register map](https://www.c64-wiki.com/wiki/SID) starts at $D400.
The model uses a PAL clock of 985248 Hz, three oscillators, pulse width,
noise, gate and ADSR, oscillator sync, ring modulation, a multimode resonant
filter and master volume. Writes and reads of POTX, POTY, OSC3 or ENV3
set the internal bus value returned by write-only and unused registers.
Bus decay is not modeled. OSC3 and ENV3 advance to the CPU read cycle. The
6581 model includes saw MSB feedback, noise tap writeback and temporary
OSC3 retention after waveform deselection. The analog filter, combined
waveform levels and discharge times are approximate. Analog chip
variation is outside this model.

Writes to the volume register alone produce sound, as on a 6581 whose
mixer does not idle at zero. Programs use this to play 4-bit samples for
speech and drums. The offset comes from reSID's 6581 model. Expect the
same side effect as the hardware, a click when the volume changes abruptly.

The pulse comparator takes one clock to reach the output. A rising
edge on accumulator bit 19 advances the noise register two clocks later.
Combined triangle, saw and pulse selections $30, $50, $60 and $70
use a shared 16 KiB lookup table generated on first use. The model
uses clusters of high phase bits for triangle plus saw and weighted
neighboring bits for pulse pairs. It was calibrated against the eight
bits readable through OSC3. The lower four DAC bits are set to zero
for these combinations.

[SID tests](../tests/sid.cxx) compare 15 register traces, all 4,096 phase
positions for each combination, 10 frequency and pulse-width sweeps
and 990 envelope retriggers with checksums from standalone reSID
(libsidplayfp 2.16.0, 6581 mode). The sweeps check OSC3 on every clock
and include sync and ring modulation. No external SID library is
needed to run the tests. Filter tests check the response near the pulse
fundamental and sweep all 16 resonance settings. They do not measure
the analog response of a physical chip.
