# Games and demos

[Back to ntv64](../README.md) · Run commands from the repository root.

## Play The Queen’s Footsteps, Part 1

This illustrated adventure by Davide Bucci was ported to StoryTllr64
by Marco Giorgini. The [GPLv3 game and source](https://github.com/MGProduction/The-Queen-s-Footsteps/tree/03bcd10baa787b6e46145829b5493ac0b7342638)
are available upstream. The download script checks the SHA-256 digest
of the unmodified D64. The disk is kept outside Git.

```sh
python games/get-queen.py
./monitor/monitor games/queensfootsteps.d64 '*'
```

At the title press **F9** once to switch from joystick controls to
text entry. Tap **Space** at each ellipsis to advance the introduction.
At the hotel room prompt try **TAKE BROCHURE**, **SOUTH**, **SOUTH**,
**NORTH**, **NORTH**, then **INVENTORY**. Press Return after each command.
Type **SAVE** at the game prompt to save or replace your progress.
To restore, launch the same disk, switch to text input, advance to
the prompt, type **LOAD** and press **Y** when asked to confirm.

Run `python tests/queen.py` to exercise that sequence. It fetches the disk if
missing. The engine loads ADVCARTRIDGE through KERNAL LOAD and opens
individual room pictures as PRG streams. The test checks room titles,
the retained inventory item and the logical file count after returning.
It saves twice on a temporary disk and launches a second process to
verify the latest room and inventory. Your own saves are untouched.

## Try the keyboard matrix

Run `./monitor/monitor keyboard.bas` and press **F12** or **Command+K**
on a Mac. Hold keys to see the corresponding switches on the 8 by 8
grid. Press **Escape** to end the demo and toggle direct input off again
to type at the BASIC prompt. The window title indicates direct input.

Use direct input for programs that scan CIA1. It temporarily takes over
the joystick keys and suspends normal text entry. F12 returns to the
previous mode. F9 changes joystick mode and exits direct input. The
monitor clears held keys on a mode change, reset or loss of focus.

Letters, digits, Return, Space, both Shift keys, comma, period, minus,
semicolon and slash use their named keys. Other bindings follow this table.

| Host key | C64 switch |
| --- | --- |
| Backspace or Delete / Insert | DEL / Shift+DEL |
| Right / Down | Cursor right / down |
| Left / Up | Shift+cursor right / down |
| F1, F3, F5, F7 | Native function keys |
| F2, F4, F6, F8 | Shift plus the preceding odd function key |
| Escape / Home | RUN/STOP / HOME |
| Alt or Option / Caps Lock | Commodore / Shift Lock |
| Tab or Ctrl | CTRL (use Tab to avoid monitor shortcuts) |
| Backtick / Page Up | Left arrow symbol / up arrow symbol |
| Left bracket / right bracket | @ / * |
| Backslash / apostrophe | £ / colon |
| Equals / End | + / = |

CIA1 ports A and B support scanning in both directions through the data
direction registers. Multiple closed switches can produce phantom keys
as on a physical matrix. Shift Lock shares left Shift. Clicking RESTORE
triggers a separate non-maskable interrupt. The terminal version
continues to use line input.

Run `python tests/keyboard.py` to exercise every matrix position through the
emulated CPU and SDL event handler, then check the BASIC demo.
| Ctrl+Q or Command+Q | Quit |

## Play Snake

Run `./monitor/monitor games/snake64.prg` in a graphical session. The snake
starts moving right after a short introduction. Press **Return** to pause
or resume, **Z** to turn left, and **/** to turn right relative to the
snake. Eat the colored targets to grow. After a collision wait two seconds
and press Space for a new round. Esc interrupts BASIC. Use the monitor
for games because terminal output does not show direct screen RAM writes.

The test program is David R. Van Wagner's
[Snake for Commodore](https://github.com/davervw/c-snake/tree/1610eb5a053f4147376370e5461276e732005335),
an unchanged C64 PRG distributed under the [MIT license](../games/Snake-LICENSE.txt).
Run `python tests/snake.py` for an automated round offscreen. The test sends events to the monitor input handler
and checks the screen and color RAM for movement, pause, growth, collision
and restart.

Both frontends can load tokenized BASIC PRGs at $0801, including
files that start with a zero at $0800 before the first BASIC line.
They check the chain of BASIC line pointers, load the program after ROM
initialization, set the BASIC variable pointers and enter RUN. Standalone PRGs that fit entirely in $C000–$CFFF are loaded at their
header address and started with SYS at that address. The monitor enables
keyboard joystick controls automatically for these programs and for BASIC PRGs that start
with SYS and include a binary payload. F9 toggles
them for other games or returns the keyboard to text entry.

Some games start during `LOAD` by overwriting the KERNAL return
address. The launcher accepts a program starting in page one if it
covers $01F8–$01F9 and the saved address plus one points inside the
loaded bytes. It feeds the selected PRG through the ROM's device 8
load path. This works for standalone PRGs and named D64 entries.
Other autostart mechanisms may still need a custom loader.

## Additional game tests

Run `python tests/extras.py` to fetch and test all thirty games. The script
downloads the original game files at pinned Git revisions,
verifies their SHA-256 digests and caches them in `games/extras/`.
The suite runs Black Jack, Briscola, The Uni Games, Motron and Raid
with both the host loader and the 1541 ROM. It also checks Mineshaft Gap
when its optional D64 is present. The latter test saves a bunker to a
temporary disk copy and checks its map in a new process. To fetch the thirty games separately, use `python3 games/get-extras.py`.

The suite runs the full PAL set first, then repeats Ping Pong, Hammurabi,
Ghost Hour, Hangman XL, Tiny Bubbles and Panik Boom on the NTSC 6567R8.
It also repeats Space Firehawk, Stercore XD, Death Weapon and Dead Test
when their files are present. Input timing differs between models. For
example, Stercore XD alternates the player sprite while the shield is
active. The NTSC test checks the blink before steering to the same X
position as the PAL test.

Use PAL for the pinned Raid on Fort Knox Deluxe disk. With a 1541 ROM
its loader stalled on NTSC in both ntv64 and VICE 3.9 x64sc.

The suite also checks these optional standalone games from
[Dr. Mortal Wombat](https://drmortalwombat.itch.io/). Put the original PRGs
in `games/extras/`. They run without the 1541 option. For example, run
`./monitor/monitor games/extras/minotrace.prg` and use F and W/A/S/D.
The tests send joystick input and check the VIC screen address, enabled
sprites and rendered colors at the indicated scene.

| Game | PRG | Scene |
| --- | --- | --- |
| [Ball and Chain](https://drmortalwombat.itch.io/ball-and-chain) | `ballnchain.prg` | Score table |
| [Beltrunner](https://drmortalwombat.itch.io/beltrunner) | `beltrunner.prg` | Ship shop |
| [Corescape](https://drmortalwombat.itch.io/corescape) | `corescape.prg` | Scrolling playfield |
| [Gates of the Ancient](https://drmortalwombat.itch.io/gates-of-the-ancient) | `goftancient.prg` | Cockpit |
| [Metal Mayhem](https://drmortalwombat.itch.io/metal-mayhem) | `metalmayhem.prg` | Split-screen arena |
| [Minotrace](https://drmortalwombat.itch.io/minotrace) | `minotrace.prg` | Maze turn |
| [Overload](https://drmortalwombat.itch.io/overload) | `overload.prg` | Reactor controls |
| [Plekthora](https://drmortalwombat.itch.io/plekthora) | `plekthora.prg` | First wave |
| [Portal Buster](https://drmortalwombat.itch.io/portal-buster) | `portalbuster.prg` | Ship and portals |
| [Shallow Domains](https://drmortalwombat.itch.io/shallow-domains) | `shalldom.prg` | Hex map |

Seven more optional PRGs use the same directory. Extract the PRG from
each ZIP and rename files as shown. For keyboard prompts in Broken Crown
and Light Cycle Duel Deluxe, press F12, then Space. Press F12 again to
return to joystick controls. Kosmodrom starts with about nine seconds
of black screen.

| Game | PRG | Tested behavior |
| --- | --- | --- |
| [Broken Crown](https://barracudabits.itch.io/broken-crown) | `bcjoywadx.prg` | Move east on the overworld |
| [Light Cycle Duel Deluxe 1.3](https://fuzzybad.itch.io/c64-light-cycle-duel-deluxe) | `lightcycle.prg` | Start a match and draw two colored trails |
| [Kosmodrom Christmas Preview](https://b4sh3cl1ps3.itch.io/kosmodromzv) | `kosmodrom.prg` | Score six points and lose a life |
| [Brick's Revenge](https://amazinglyawfulgames.itch.io/bricks-revenge) | `bricks.prg` | Move the paddle during play |
| [The Konia Project](https://back2the8bit.itch.io/the-konia-project) | `konia.prg` | Start a phone minigame |
| [Pogo Bot 1.2](https://lukkal-software.itch.io/pogobot) | `pogobot1.2.prg` | Bounce in Meadow with paired sprites |
| [Space Firehawk](https://senkel64.itch.io/space-firehawk) | `sfirehawk64.prg` | Increase the score from 10 to 20 |

Launch a game with `./monitor/monitor games/extras/mm.prg`, replacing
`mm.prg` with another PRG below. The tests send SDL key events or
type BASIC input and inspect each running game without changing its code.

| Game | File | Controls and checks |
| --- | --- | --- |
| [MultiMan](https://github.com/reineckm/c64MultiMan) | mm.prg | Arrow keys move and jump. Checks the $0800 load, two aligned sprites and landing. |
| [Ping Pong](https://github.com/domsim1/Ping-Pong-C64) | pong.prg | F serves, W/S move the paddle. Checks rendering and a bounce beyond X=255. |
| [C64Wolf](https://github.com/nicolabrogelli/C64Wolf) | wolf.prg | WASD moves the wolf. Checks movement in four directions. |
| [Ray's Pills](https://github.com/juliannemosca/rays-pills) | rays-pills.prg | Space starts and shoots. Checks a hit, score and remaining pills. |
| [Hangman XL](https://github.com/jaydarkseed757/c64-hangman) | hangman-xl-packed.prg | Press F12 or Command+K to type letters in direct keyboard mode. Checks decompression under BASIC ROM, losing a round and restarting. |
| [DEFUSE 64](https://github.com/JoshLeonard/defuse64) | defuse64.prg | F starts and confirms the briefing. Return selects a module and Backspace exits. Checks the countdown and screen at $C000. |
| [Ghost Hour](https://github.com/borje/ghosthour) | ghosthour.prg | Press F on the title and story screens. A/D walk and W jumps. Checks movement and the candle sprite. |
| [Dreadcastle](https://github.com/codeEbooks/Dreadcastle_C64) | dreadcastle-1.2.prg | F starts. W+F turns Oscar into a bat, W flaps and S+F changes him back. Checks both transformations and flight. |
| [Cryptmorrow](https://github.com/codeEbooks/Cryptmorrow_C64) | cryptmorrow-1.0.1.prg | Press and release F to start. WASD moves and F attacks. Checks the strike direction and weapon retraction. |
| [Parking Ticket](https://github.com/ruerob/parking_ticket_c64) | parking.prg | Tap F to advance through the instructions. Checks the switch to the parking grid and the first point. |
| [Laser Invaders](https://github.com/TedDallas/laserinvaders) | laserinvaders.d64 | F starts, WASD steers. Checks a disk launch, scoring and a lost life. Use the disk entry below. |
| [Hammurabi](https://github.com/ByronStout/Hammurabi64) | hammurabi.prg | Press a key to begin. Type numbers and press Return. Checks land, food and seed decisions through the year two report. |
| [Tiny Bubbles](https://github.com/SPixs/TinyBubbles) | TinyBubbles.d64 | A/D aim and F shoots. Checks stack autostart, raster interrupts, SID noise and scoring. |
| [Hearts ’n Bones](https://github.com/vandabbin/hearts-n-bones) | hearts.d64 | Command+K or F12 enables direct keys. Space continues and F1 starts play. Checks serial startup and tile reveal. |
| [C64maze](https://github.com/DarwinNE/C64maze) | c64maze.prg | P opens the map. T/F/G/V navigate. Checks the bitmap map and corridor view. |
| [C64 Circuits](https://github.com/sidchoudhuri/c64circuits) | c64circuits.prg | R reveals, X blocks a cell and Return checks the solution. |
| [Tenlander](https://github.com/rosdec/lander64) | tenlander.prg | Toggle F9 for joystick input. W fires the engine. Checks fuel use and the return to BASIC after a crash. |
| [Balloon Flight](https://github.com/stefanpn/balloonflight) | balloonflight.prg | Tap F to launch and gain altitude. Checks lift and game over. |
| [Black Jack](https://github.com/carloBarazzetta/CARD_Games_C64) | blackjack.d64 | G starts play. Checks the multi-stage loader, player registration and bet confirmation. |
| [Briscola](https://github.com/carloBarazzetta/CARD_Games_C64) | briscola.d64 | P starts play. Checks the English loader through the first deal. |
| [The Uni Games](https://github.com/ricardoquesada/c64-the-uni-games) | unigames.d64 | Space continues from the splash screen. F selects. Checks both runners and all eight sprites. |
| [Motron](https://github.com/mokrates/c64-tron) | motron.d64 | Enter two names, then F9 for joysticks and Space to start. Checks trails and scoring. |
| [Ronino](https://github.com/simopa/RONINO) | ronino.prg | Use arrows and Space. Checks the first move and the computer's reply. |
| [Gladsheim](https://github.com/troydtaylor/gladsheim) | gladsheim.d64 | F12 for direct keys, N for a new party, Return for defaults. V saves and L loads. Tests two saves and a restore on a temporary copy. |
| [Raid on Fort Knox Deluxe](https://github.com/arekbr/Raid-on-fort-Knox-deluxe--C64-PAL-Release) | raid.d64 | F starts play. WASD steers. Checks BOOT's KERNAL fallback, maze and both border displays. |
| [Panik Boom](https://github.com/FabrizioRadica/C64PanikBoom_RogueLike) | panik_boom.prg | F starts and shoots. WASD moves. Checks ammunition and a hit. |
| [Snek64](https://github.com/jmarucha/snek64) | snek64.prg | F starts. WASD steers. Checks the switch from the sprite menu to the playfield and a wall collision. |
| [Crow Boy demo](https://github.com/de-mux/c64-crowboy-demo) | crowboy.prg | F starts, A/D run and W jumps. Checks background scrolling, jumping and landing. |
| [Back to Nature](https://github.com/gborp/back-to-nature-c64-remake) | nature.prg | Press a key and answer the prompts. Checks the transition from the demo to the selected skill level. |
| [C-Rex Offline](https://github.com/wertstahl/C-Rex-Offline-C64) | rex.prg | Wait for the intro, then press F to start and W to jump. Checks a jump, collision and score. |

Start a disk game with its entry name or quote the wildcard to select the first PRG.

```sh
./monitor/monitor games/extras/laserinvaders.d64 LASERINVADERS
./monitor/monitor games/extras/TinyBubbles.d64 '*'
./monitor/monitor games/extras/hearts.d64 '*'
./monitor/monitor games/extras/gladsheim.d64 '*'
./monitor/monitor games/extras/raid.d64 '*'
```

## Play Zwei hoch 11

Run `./monitor/monitor games/t2048.prg`. Press F1 to start. On a Mac
you may need to hold Fn or Globe while pressing a function key. Leave
keyboard mode selected. Use W/A/S/D to shift up/left/down/right, U to
undo, and K then Y to quit to BASIC. F5 on the title screen toggles
sound. The game checks for a high-score file on device 8. The emulator
reports the drive as absent, so scores do not persist between sessions.

[Martin Grap's game](https://github.com/rmsk2/c64_2048/tree/69a45d444857333f6325651ceed976b6a4790f28)
is [MIT licensed](../games/T2048-LICENSE.txt). The PRG was assembled
from that revision with `acme -l t2048.txt t2048.a` and renamed from
`t2048` to `t2048.prg`. Two BASIC lines set the device number and
execute SYS 2076. The game itself runs as 6502 machine code.

Run `python tests/t2048.py` to exercise the title effect, sound option, timer,
moves, undo, game over, restart and exit.
The test uses the symbol addresses from the pinned build and sends
keyboard events through the monitor handler.

## Try the bitmap intro

Run `./monitor/monitor games/bitmap.prg`. Tap **Space** on the multicolor
sunset to see the high-resolution wireframe landscape. Tap it again to
load the scrolling shooter title and once more to start playing.

The [intro](../games/bitmap/intro.asm) displays the sunset in VIC bank 1
using screen RAM, color RAM and the shared background color. It then
switches to bank 2 and displays the landscape from RAM under BASIC ROM.
It returns to bank 0 and jumps to the original shooter at $0810. The
game code comes from [Jared Evans](../games/Scroll-LICENSE.txt) and is
identical to the payload of `games/scroll.prg`.

To build the PRG from a local scroll.prg, install ACME and run
`./games/bitmap/build.sh` with Python 3 available. Run `python tests/bitmap.py`
to verify both rendered pictures and the transition to gameplay.

## Play the scrolling shooter

Run `./monitor/monitor games/scroll.prg`. Press **Space** to start.
Use **I** for up, **J** for left, **K** for down and **L** for right.
Tap **Space** to shoot or hold it and release for a charged beam.
The default joystick mode maps Space to joystick 1 fire and passes
I/J/K/L through the matrix. Direct keyboard mode also works.

The tested PRG was built from Jared Evans's
[scroll.asm](https://github.com/jaredevans/c64-shmup/blob/bc6130711cffd17d169c917a5a09feac213ced6a/scroll.asm)
with `acme -f cbm -o scroll.prg scroll.asm` under the
[MIT license](../games/Scroll-LICENSE.txt). This revision has sound effects
and predates the bitmap splash screen and background music.

Run `python tests/scroll.py` to test character decoding and sprite collisions,
then check that the score label stays fixed as the playfield moves through
all eight horizontal offsets and switches screen buffers. The test also
steers the ship in all four directions and fires.

## Play Space Shooter with Bunkers

Run `./monitor/monitor games/space-shooter.prg`. Press **F** to start
and hold it to fire. Use **A** and **D** to steer left and right.

The tested [Space Shooter with Bunkers](https://github.com/lvcabral/spaceshooter/tree/426a2d978dfa7a1d83ea27be83b6c07680ef5990)
is the unchanged [MIT-licensed PRG](../games/Space-Shooter-LICENSE.txt)
from before the game added sprite multiplexing. It uses five multicolor
sprites and three single-color sprites together. Its trailing padding
loads into physical RAM under BASIC ROM.

Run `python tests/shooter.py` to check color decoding, expansion, transparency
and collisions, then start the game, check the ship colors on screen,
steer in both directions and score a hit.

## Play the 15-sprite version

Run `./monitor/monitor games/space-shooter-15.prg`. The controls are
the same. This [later Space Shooter build](https://github.com/lvcabral/spaceshooter/tree/acd5da364ba985faee4046b1b83cb182860ede9a)
uses Cadaver's sprite multiplexer to display 14 aliens and a player ship
with eight hardware sprites. The [same MIT license](../games/Space-Shooter-LICENSE.txt)
applies. The second run in `python tests/shooter.py` checks for four rows of
aliens and the ship in one frame, then waits for a scoring hit.

## Play Rocket Lander

Run `./monitor/monitor games/rocketlnd.prg`. This two-player game uses
both joystick ports. On one keyboard, hold **W and Up Arrow together**
to start. The two ships overlap for a few seconds before takeoff.

| Action | Pilot 1 (green, port 2) | Pilot 2 (blue, port 1) |
| --- | --- | --- |
| Start another round | W | Up Arrow |
| Start with scores reset | S | Down Arrow |
| Thrust | F | Space |
| Steer while thrusting | A / D | Left / Right Arrow |

To try a landing solo, start both ships, wait for movement, then hold F
and Space together for about one second. Let go and drift into the right
wall to stop horizontal movement over the one-point pad. Once both ships
land, the instructions reappear. Use Ctrl+R or Command+R for a cold reset.

[William J Koontz's Rocket Lander](https://github.com/wjkoontz/rocket-lander-c64/tree/3946939e1899b0888a7c0efa940f626a434dfbed)
is the unchanged upstream PRG ([MIT license](../games/Rocket-Lander-LICENSE.txt)).
It starts at $C000 without a BASIC launcher. Run `python tests/rocket.py` for
an automated round. It sends key events to the monitor and checks both
ships, steering, thrust, the SID gate, fuel consumption, landing, scores
and restart.
