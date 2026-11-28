<p align="center"><img src="art/banner.png" alt="MiSTer Tasty" width="100%"></p>

# MiSTer Tasty

[![CI](https://github.com/mcfbytes/Tasty_MiSTer/actions/workflows/ci.yml/badge.svg?branch=main)](https://github.com/mcfbytes/Tasty_MiSTer/actions/workflows/ci.yml)
[![Latest release](https://img.shields.io/github/v/release/mcfbytes/Tasty_MiSTer?label=release)](https://github.com/mcfbytes/Tasty_MiSTer/releases/latest)
[![Downloads](https://img.shields.io/github/downloads/mcfbytes/Tasty_MiSTer/total?label=downloads)](https://github.com/mcfbytes/Tasty_MiSTer/releases)
[![License: GPL-3.0](https://img.shields.io/badge/license-GPL--3.0-blue)](LICENSE)
[![Platform: MiSTer FPGA](https://img.shields.io/badge/platform-MiSTer%20FPGA%20%C2%B7%20DE10--Nano-orange)](https://github.com/MiSTer-devel/Wiki_MiSTer/wiki)
[![C++23](https://img.shields.io/badge/C%2B%2B-23-00599C?logo=cplusplus&logoColor=white)](src)
[![Ask DeepWiki](art/badges/deepwiki.svg)](https://deepwiki.com/mcfbytes/Tasty_MiSTer)

**Tool-assisted replays on real MiSTer FPGA cores.**

MiSTer Tasty plays published TAS movies back on a MiSTer, right from the DE10-Nano's own ARM side, with no replay
bot on the controller port and no extra hardware. Each input is fed to the core on the frame the movie asks for.
Watch a run play out on the real gateware, or use it to check a core's timing against the emulator it was
recorded on.

The command-line tool is `tasty`.

> **Status (v0.6.7):** early and hungry. NES runs play frame-exact on a DE10-Nano, some SNES runs play to the end, and the
> other systems are experimental.

## <img src="art/icons/cloche-48.png" width="24" alt=""> On the menu

- [Try it](#-try-it)
- [What it plays](#-what-it-plays)
  - [Known-good runs](#-known-good-runs)
  - [Candidates](#-candidates)
  - [Known to desync](#-known-to-desync)
  - [The SNES and `--lead`](#-the-snes-and---lead)
  - [What a movie needs](#-what-a-movie-needs)
- [Command line](#-command-line)
- [Build](#-build)
- [The art](#-the-art)
- [For core developers: find the first different frame](#-for-core-developers-find-the-first-different-frame)
- [Credits and licence](#-credits-and-licence)

## <img src="art/icons/taco-48.png" width="24" alt=""> Try it

**Install.** On the MiSTer (SSH in as `root`), one line installs `tasty` and the Tasty menu script into `Scripts`:

```sh
curl -fsSL https://raw.githubusercontent.com/mcfbytes/Tasty_MiSTer/main/install.sh | sh
```

Then pick **Scripts → Tasty** on the MiSTer: it lists the runs your own ROMs can play, in three lists (the
[known-good runs](#-known-good-runs), the [candidates](#-candidates), and the runs [known to desync](#-known-to-desync),
there to watch how far they get), and plays the one you pick. Run
the install again any time to update `tasty` and the catalogue. [`install.sh`](install.sh) is short; read it before you
pipe it to a shell.

**Or install and play a random run you can play**, in one go:

```sh
curl -fsSL https://raw.githubusercontent.com/mcfbytes/Tasty_MiSTer/main/test-tasty.sh | sh
```

Neither ever downloads a ROM. Tasty looks for your own dumps under `games/` (on the SD card, a USB drive or a network
share), loose or zipped, confirms each one by checksum, and only then downloads the movie from TASVideos (the AI runs
come from their authors' GitHub releases, at a fixed commit). A zip is looked inside only when its name holds the
game's title. Tasty remembers each ROM it has confirmed, so later visits only check that the file is unchanged instead
of searching again (**Rescan my ROMs** searches from scratch), and each movie is downloaded once, checked against its
SHA-1 and kept in `tasty/movies/`. The binary is also on the
[releases page](https://github.com/mcfbytes/Tasty_MiSTer/releases/latest), and `tasty play <movie> --rom <file>` plays
any movie by hand (see [Command line](#-command-line)).

**What you'll see:** the MiSTer menu goes away (`tasty` needs the FPGA to itself, so it stops the running MiSTer
binary), a short Tasty Kun splash, then the core boots and the run plays. If
your NES core settings differ from the movie's, `tasty` prints each one it uses for this run, such as
`RAM Clear: using $00 for this run (your setting: No)`; your saved settings are not touched. 30 seconds after the
last input it restarts `/media/fat/MiSTer` and you are back at the menu. `--linger <seconds>` changes that wait,
`--stay` keeps the core running, and `tasty stop` ends early. A dropped SSH session no longer stops a run;
`tasty stop` or Ctrl-C ends it and returns to the menu. `--no-splash` skips the logo. Your saves are left
alone too: on the NES, SNES and Genesis the game powers on with no save loaded, as the movie expects, and the file
in `saves/` is never opened.

`tasty check` confirms your ROM matches a movie before you start.

**Recommended kernel settings.** `tasty` locks its memory in RAM and feeds the core from a real-time thread. With
the kernel's default settings, memory compaction can still move those locked pages, which stalls the thread for long
enough to desync a run. It is rare, but it has been measured: a 21 ms stall, more than a whole frame. To turn this
off on every boot, add these two lines to `/media/fat/linux/user-startup.sh` and reboot. If the file does not exist,
create it with `#!/bin/sh` as its first line.

```sh
sysctl -w vm.compact_unevictable_allowed=0
sysctl -w vm.compaction_proactiveness=0
```

Run the same two lines over SSH to apply them now without rebooting. To undo, delete the lines and reboot; the kernel
defaults are 1 and 20. Compaction itself keeps working: it just leaves locked memory alone and no longer runs in the
background. Stock MiSTer is unaffected either way, because the stock MiSTer binary does not lock its memory.

The kernel's writeback workers, which flush written files out to their disk or share, can also run on that thread's
CPU (CPU 1). While one is running there, input delivery waits, during playback and recording alike. Recording to a
network share (CIFS/SMB) made this measurable: stalls of 25-39 ms, more than a frame, and a desynced run. Keeping
writeback on CPU 0 removed them. This is a sysfs setting, not a sysctl, so add this line to the same
`/media/fat/linux/user-startup.sh`:

```sh
echo 1 > /sys/bus/workqueue/devices/writeback/cpumask
```

The value is a CPU mask: `1` is CPU 0 only, `3` (the default) is both. Writes to the SD card or a USB drive still
happen, just on CPU 0. To undo, delete the line and reboot.

## <img src="art/icons/pizza-48.png" width="24" alt=""> What it plays

| system | core | movie formats | status |
|---|---|---|---|
| NES | NES | `.fm2` (FCEUX), `.bk2` (BizHawk NesHawk) | **works**: see the known-good runs below |
| SNES | SNES | `.lsmv` (lsnes), `.bk2` (BizHawk) | **works for some movies**: five play to the end (below). The SNES is sensitive to exactly when in the frame input arrives, so some movies need a `--lead` other than the default |
| Genesis / Mega Drive | MegaDrive | `.gmv` (Gens), `.bk2` (BizHawk) | **experimental**: starts and replays cleanly, but no movie stays in sync yet. Gens loads graphics faster than a real console, so Gens movies drift at each load; console verification replayed them one input per pad read, which tasty does not do yet |
| PlayStation | PSX | `.bk2` (BizHawk) | **not working yet**: discs load (`.cue`/`.bin` or `.chd`), but CD timing on the core differs from the emulator and playback desyncs |

### <img src="art/icons/cake-48.png" width="24" alt=""> Known-good runs

Played to the end, in sync, on a DE10-Nano with the stock cores. The last column is anything beyond
`tasty play <movie> --rom <file>` the run needed; "none" means the defaults just work:

| system | game | movie | length | ROM (No-Intro) | needed |
|---|---|---|---|---|---|
| NES | Super Mario Bros. | ["warps" by klmz](https://tasvideos.org/1330M) | 4:57 | `Super Mario Bros. (World).nes` | none |
| NES | Super Mario Bros. | ["warps" by HappyLee](https://tasvideos.org/1715M) | 4:57 | `Super Mario Bros. (World).nes` | none |
| NES | Mike Tyson's Punch-Out!! | [by adelikat](https://tasvideos.org/1695M) | 17:47 | `Mike Tyson's Punch-Out!! (Japan, USA) (En) (Rev 1).nes` | none |
| NES | Mike Tyson's Punch-Out!! | [by McHazard](https://tasvideos.org/4226M), BizHawk | 17:38 | `Mike Tyson's Punch-Out!! (Japan, USA) (En) (Rev 1).nes` | none; Tyson's third knockdown (a TKO) lands just after the last input |
| NES | Tetris | ["playaround" by Baxter](https://tasvideos.org/1502M) | 2:17 | `Tetris (USA).nes` | none |
| NES | Tetris | ["maximum score" by r57shell & Archanfel](https://tasvideos.org/4853M) | 2:53 | `Tetris (USA).nes` | none; 999999 lands just after the last input, so add `--stay` to see it |
| NES | Castlevania | [by Challenger & eien86](https://tasvideos.org/4840M), console-verified | 10:12 | `Castlevania (USA).nes` | none |
| NES | Zelda II: The Adventure of Link | ["warp glitch" by TASeditor, Arc, Inzult & EZGames69](https://tasvideos.org/4234M) | 5:32 | `Zelda II - The Adventure of Link (USA).nes` | none; `--stay` to watch the ending and credits |
| NES | Ghosts'n Goblins | [by DreamYao](https://tasvideos.org/4469M) | 8:04 | `Ghosts'n Goblins (USA).nes` | none; `--stay` to watch the ending |
| NES | Galaga: Demons of Death | [by eien86](https://tasvideos.org/5557M) | 8:17 | `Galaga - Demons of Death (USA).nes` | none |
| NES | Mighty Final Fight | [by Xipo](https://tasvideos.org/3538M) | 8:06 | `Mighty Final Fight (USA).nes` | none |
| NES | Rush'n Attack | ["1 player" by peco_de_guile & aiqiyou](https://tasvideos.org/4884M) | 9:39 | `Rush'n Attack (USA).nes` | none; `--stay` to watch the ending and credits |
| NES | Star Wars: The Empire Strikes Back | [by link_7777](https://tasvideos.org/6397M) | 10:42 | `Star Wars - The Empire Strikes Back (USA).nes` | none |
| NES | Pac-Man (Tengen) | [by eien86](https://tasvideos.org/5231M) | 12:02 | `Pac-Man (USA) (Tengen).nes` | none |
| NES | Prince of Persia | [by eien86](https://tasvideos.org/4651M) | 15:20 | `Prince of Persia (USA).nes` | none; the princess is reached just after the last input |
| NES | Adventure Island 3 | [by J.Y](https://tasvideos.org/4462M) | 18:20 | `Adventure Island 3 (USA).nes` | none |
| NES | Battletoads | ["AI beats Battletoads" by bearsgaming-ui](https://github.com/bearsgaming-ui/AIBeatsBattletoads2) | 11:54 | `Battletoads (USA).nes` | none; play `battletoads_ai_11m54s_NesHawk.bk2` to Professor T. Bird's ending (the QuickNES file does not sync on the MiSTer core) |
| SNES | Super Punch-Out!! | [by adelikat](https://tasvideos.org/4933M) | 15:52 | `Super Punch-Out!! (USA).sfc` | none |
| SNES | Super Mario All-Stars: Super Mario Bros. | [by Niftski & HappyLee](https://tasvideos.org/6744M) | 5:03 | `Super Mario Collection (Japan).sfc` | `--lead -1` |
| SNES | Contra III: The Alien Wars | ["2 players" by Mr_K & EZGames69](https://tasvideos.org/4363M) | 12:37 | `Contra III - The Alien Wars (USA).sfc` | none; `--stay` to watch the ending |
| SNES | Beethoven: The Ultimate Canine Caper! | [by TASeditor](https://tasvideos.org/4688M) | 4:24 | `Beethoven - The Ultimate Canine Caper! (USA).sfc` | none; `--stay` to watch the credits |
| SNES | The Chessmaster | ["Newcomer 1" by thegugafá & Walgrey](https://tasvideos.org/7176M) | 0:20 | `Chessmaster, The (USA).sfc` | none |

### <img src="art/icons/dumpling-48.png" width="24" alt=""> Candidates

Runs that stay in sync as far as anyone has watched but have not yet been played to the end. None right now: every
run in the catalogue has been played either to the end or to where it goes wrong. The Tasty menu keeps a list for
them, and new catalogue entries start there.

### <img src="art/icons/toast-48.png" width="24" alt=""> Known to desync

A TAS is tuned to the frame its emulator accepted each input on, so wherever that emulator's timing differs from the
hardware, a faithful core goes its own way; console-verified movies are the best bet.

| system | game | movie | how far it gets |
|---|---|---|---|
| NES | Super Mario Bros. 3 | ["warps" by Lord_Tom, Maru & Tompa](https://tasvideos.org/3922M), console-verified | about nine minutes, then one frame behind during World 8's tank fight (see "For core developers") |
| NES | Rockman / Mega Man | [2601M](https://tasvideos.org/2601M) | desyncs |
| NES | Mega Man 2 | [by Shinryuu](https://tasvideos.org/4410M) | about a minute in |
| NES | Mega Man 3 | [by Pike & Tiancaiwhr](https://tasvideos.org/2439M) | about four minutes in |
| NES | Kiwi Kraze | [4438M](https://tasvideos.org/4438M) | desyncs |
| NES | Castlevania | ["pacifist minimalist" by Challenger & eien86](https://tasvideos.org/5034M) | near the end of stage 17 |
| NES | Castlevania III | ["Grant path, warp glitch" 7006M](https://tasvideos.org/7006M) | early: game over within three minutes |
| NES | Contra | ["AI beats Contra" by bearsgaming-ui](https://github.com/bearsgaming-ui/AI-Beats-Contra), BizHawk NesHawk | frame-exact at the start (the medals appear on frame 594, as in BizHawk), then goes wrong around the end of stage 1, about 75 seconds in, where the movie's lag frames cluster |
| NES | Ninja Gaiden | ["AI beats Ninja Gaiden" by bearsgaming-ui](https://github.com/bearsgaming-ui/AIPlaysNinjaGaiden), BizHawk NesHawk | out of step by Act 4: at 4:40 the Start that skips a cutscene in BizHawk lands in play and pauses the game |
| NES | The Legend of Zelda | ["AI beats Zelda" by bearsgaming-ui](https://github.com/bearsgaming-ui/AIBeatsZelda), BizHawk QuickNES | within the first minute: Link never picks up the sword |
| NES | Battletoads | ["AI beats Battletoads", first run (12:23)](https://github.com/bearsgaming-ui/AIBeatsBattletoads), BizHawk QuickNES | never gets past the title screen; play the NesHawk run above instead |
| SNES | Super Mario All-Stars: The Lost Levels | ["warpless, Mario" by HappyLee](https://tasvideos.org/3456M), console-verified, `--lead -1` | Worlds 1 to 5, about 14 minutes, then goes wrong in World 6 |
| SNES | The Magical Quest Starring Mickey Mouse | [by Tompa](https://tasvideos.org/4486M) | five worlds without a life lost, about 13:30 of 14:48, then Mickey loses a life in 6-2 and the movie ends before Pete |
| SNES | Mega Man X / Rockman X | [3151M](https://tasvideos.org/3151M), ["100%" 3197M](https://tasvideos.org/3197M), ["X-Buster only" 6658M](https://tasvideos.org/6658M) | the intro and Chill Penguin, then all three go wrong just after that boss, identically with and without the emulator's power-on RAM |
| SNES | Disney's Aladdin | ["capeless" 3375M](https://tasvideos.org/3375M), `--lead -1` | stage 1, the Cave of Wonders and the carpet ride, then the lava escape goes wrong |
| SNES | Super Mario World | [3019M](https://tasvideos.org/3019M), console-verified | through Yoshi's Island 3, then desyncs in Yoshi's Island 4, about 2:00 in |
| SNES | Super Mario World | [4144M](https://tasvideos.org/4144M), console-verified | desyncs in Yoshi's Island 3, about 1:14 in, with lsnes's power-on WRAM and sound RAM matched |
| SNES | Super Star Wars | [2722M](https://tasvideos.org/2722M) | goes wrong within the first few minutes |
| SNES | The Lion King | [6987M](https://tasvideos.org/6987M) | goes wrong within the first few minutes |
| SNES | Super Metroid | [3653M](https://tasvideos.org/3653M) | goes wrong within the first few minutes |
| Genesis | Marble Madness | [939M](https://tasvideos.org/939M) | replays cleanly, doesn't reach gameplay yet |
| PlayStation | Tekken 3 | BizHawk `.bk2` | loads and plays; CD timing desyncs |

### <img src="art/icons/egg-48.png" width="24" alt=""> The SNES and `--lead`

tasty picks a default for each movie format (FCEUX `.fm2` -3, BizHawk NES -2, BizHawk SNES -2
for its older `BSNES` core and -1 for `BSNESv115+`). On the SNES the right value varies from movie to movie: Super
Mario All-Stars needs `-1`, Super Punch-Out!! and Contra III need the default, and Rockman X
[6658M](https://tasvideos.org/6658M) (`BSNESv115+`) needs `-2`. If a SNES movie goes wrong in its first minute (Start
never takes, or the attract demo plays), try `-1` and `-2` before giving up on it.

### <img src="art/icons/bento-48.png" width="24" alt=""> What a movie needs

- It starts from power-on (movies that start from a savestate or saved game are refused), with standard pads: no
  Zapper, Four Score, multitap, Famicom Disk System, DualShock analog or mid-movie resets. Super Mario World's "game end
  glitch" movies ([3989M](https://tasvideos.org/3989M), [2380M](https://tasvideos.org/2380M)) are refused for that
  reason: the code they inject arrives through two multitaps.
- Your own ROM or disc image that matches the movie's checksum (`tasty check` tells you).
- The core settings the movie was recorded with (NES: NTSC and RAM Clear $00; SNES: NTSC, and Initial WRAM 55 for an
  lsnes movie; Genesis: 6 Buttons Mode and the region). You don't change anything: tasty sets them in memory for
  the run, prints each one it changed, and leaves your saved settings alone. `--strict` refuses instead. PSX needs the same BIOS as the movie; that is a file,
  not a setting, and tasty names the one it needs.
- On the SNES, RAM the game reads before writing it. The core fills RAM with one of four fixed patterns at power-on.
  lsnes fills WRAM with `55`, which the core can match, and its sound RAM with `00`, which it cannot. BizHawk's
  older `BSNES` core (`Core BSNES` in a `.bk2`'s header) and its newer `BSNESv115+` core fill RAM from
  pseudo-random sequences that no core setting reproduces. tasty can send that exact power-on RAM to a SNES core
  that accepts one; the stock core does not yet (proposed in
  [SNES_MiSTer#512](https://github.com/MiSTer-devel/SNES_MiSTer/pull/512)), so tasty says so once and the game
  starts from the core's own fill. Many movies don't depend on it: Super Punch-Out!! and Contra III play in sync either
  way, and Mega Man X plays frame-identically with and without it.

## <img src="art/icons/ramen-48.png" width="24" alt=""> Command line

```text
tasty play <movie> [options]      load the core and ROM, then replay the movie
tasty info <movie>                system name and whether tasty plays it
tasty check <movie> --rom <file>  does this ROM match the movie's checksum?
tasty status                      what is playing or recording
tasty stop                        stop playback and return to the menu
tasty rec start|stop [options]    record whatever is on screen, no movie needed
```

**Playback**

| option | meaning |
|---|---|
| `--rom <file>` | the ROM to boot; without it, tasty searches `/media/fat/games` for one that matches the movie's checksum |
| `--core <rbf>` | the core to load (default: the one for the movie's system) |
| `--lead <frames>` | shift the whole movie by N frames |
| `--phase <us>` | when in the frame the pad changes, in microseconds after vsync (default: half a frame) |
| `--stop-at <frame>` | play movie frames 0 to N-1, then end there |
| `--loop` | play the movie again each time it ends, until `tasty stop` (not with `--record`) |
| `--ram-init zero\|ff\|random` | NES RAM Clear for this run; other cores refuse it |
| `--save <file>` | start the game's battery save as a copy of this file; without it the save starts empty. Your own saves are never opened or written |
| `--linger <seconds>` | wait after the last input before returning to the menu (default `30`) |
| `--stay` | never return on its own; the core keeps running until `tasty stop` |
| `--strict` | refuse when a core setting differs from the movie's, instead of setting it for this run |
| `--no-splash` | skip the logo before the core load |
| `--vsync-adjust 0\|1` | scaler mode forced for the session (disk INI is left alone) |

While a movie plays, tasty mutes every controller so a stray press can't change the run, and runs the session with
`direct_video` off (`--strict` refuses instead).

**Recording** — works with `tasty play` and `tasty rec start`

| option | meaning |
|---|---|
| `--record <dir>` or `<name>.avi` | record to this directory; a `.avi` name sets the file stem |
| `--hashes-only` | hash log only, no video (an AVI always writes the hash log beside it) |
| `--codec cscd\|zmbv` | `cscd` (default) or lossless `zmbv`, which `ffmpeg` reads |
| `--motion auto\|off\|small\|full` | ZMBV motion search: `auto` (default) tunes itself to the CPU; `off` is fastest; `full` is the most thorough |
| `--scale auto\|native\|half` | `auto` (default) halves the picture if the encoder can't keep up, and says so; `native` stays full size; `half` starts halved |
| `--every <n>` | one AVI frame per n frames (1..600); the hash log keeps every frame |
| `--from <frame>` `--to <frame>` | with `tasty play`: the movie-frame slice kept in the AVI (`from` inclusive, `to` exclusive) |
| `--segment <size>` | roll the AVI at this size, 16M..2G (default 1G) |

Recordings are the core's own pixels, as it hands them to the scaler: native resolution, no filters, in plain AVI that
`ffmpeg` reads directly:

```sh
tasty play smb3.fm2 --record /media/fat/recordings --hashes
ffmpeg -i smb3_000.avi -c:v libx264 -crf 16 -pix_fmt yuv420p smb3.mp4
```

Recordings go under `/media/` (the SD card or a USB drive); any other path is refused before anything starts.
`tasty rec stop` ends a recording; a `tasty rec start` session then returns to the menu, as `tasty stop` does.

Recording is best effort. If the encoder can't keep up, `--scale auto` first halves the picture and says so; past
that, a frame is repeated and counted. The replay never waits for the recording.

`info` prints the movie system and whether tasty plays it. Frame count and rerecords are planned.

## <img src="art/icons/sushi-48.png" width="24" alt=""> Build

Host (x86-64 tests):

```sh
cmake --preset host
cmake --build --preset host
ctest --preset host
```

You need CMake 3.21, Ninja, g++ 15, zlib, and (optional) libminizip and liblzo2. Host tests do not
need libchdr; the static armhf binary builds it from the same commit the MiSTer image uses, so PSX
`.chd` discs work.

The release binary is fully static: no shared libraries, no dynamic loader. It is built with a Bootlin
`armv7-eabihf` glibc GCC 15 toolchain (`armv7-eabihf--glibc--stable-2026.08-1`, glibc 2.44). glibc is linked in
whole, so the binary runs on any image whatever its own libc. Set `TASTY_TOOLCHAIN_ROOT` to that toolchain and
`TASTY_STATIC_DEPS` to a prefix for the static dependencies. `build-static-deps.py` fetches and builds zlib-ng
(compat), lzo, minizip and libchdr (and the fonts) there, and `build-static-slint.sh` builds the static Slint
archive, a build dependency (it needs a Rust toolchain; the script pins the version). Then:

```sh
python3 src/tools/build-static-deps.py
src/tools/build-static-slint.sh
cmake --preset armhf-static
cmake --build --preset armhf-static
"$TASTY_TOOLCHAIN_ROOT"/bin/arm-buildroot-linux-gnueabihf-strip -o tasty build/armhf-static/src/firmware/MiSTer
file tasty
```

A static aarch64 build is published beside it as `tasty-aarch64`. It is built the same way with Bootlin's
`aarch64--glibc--stable-2026.08-1` toolchain and the `aarch64-static` preset.

GitHub Actions builds the host tests on every push and uploads static armhf and aarch64 artifacts. A tag release job is
written; publishing is manual.

## <img src="art/icons/icecream-48.png" width="24" alt=""> The art

Meet Tasty Kun: MiSTer Kun, sticking his tongue out.

| | | |
|:-:|:-:|:-:|
| <img src="art/tasty-kun.png" width="200" alt="Tasty Kun"> | <img src="art/tasty-kun-donut.png" width="200" alt="Tasty Kun with a donut"> | <img src="art/tasty-kun-pizza.png" width="200" alt="Tasty Kun with pizza"> |
| **Plain** | **Donut** | **Pizza** |
| <img src="art/tasty-kun-onigiri.png" width="200" alt="Tasty Kun with onigiri"> | <img src="art/tasty-kun-icecream.png" width="200" alt="Tasty Kun with ice cream"> | <img src="art/tasty-kun-sushi.png" width="200" alt="Tasty Kun with sushi"> |
| **Onigiri** | **Ice cream** | **Sushi** |
| <img src="art/tasty-kun-taco.png" width="200" alt="Tasty Kun with a taco"> | <img src="art/tasty-kun-ramen.png" width="200" alt="Tasty Kun with ramen"> | <img src="art/tasty-kun-holubtsi.png" width="200" alt="Tasty Kun with holubtsi"> |
| **Taco** | **Ramen** | **Holubtsi** |

There is a pixel version too: <img src="art/tasty-kun-8bit-32x32.png" width="32" alt="8-bit Tasty Kun"> at 32x32
([big](art/tasty-kun-8bit.png)). Every variant comes as SVG and PNG in [`art/`](art/), along with the
[banner](art/banner.png) and the [social preview](art/social-preview.png). Heading icons live in [`art/icons/`](art/icons/): Tasty Kun's eight foods, plus a cake that turned out
perfectly, a dumpling still steaming, toast that went its own way, an egg timed to the frame, a bento with
everything packed, and a cloche for the menu (SVG sources in [`art/icons/src/`](art/icons/src/)).

## <img src="art/icons/donut-48.png" width="24" alt=""> For core developers: find the first different frame

`tasty-compare` runs on a **desktop Linux PC**, not on the DE10-Nano. Copy the
recording off the SD card (or record to a network share) and compare there.
Dependencies and emulator dumpers: [`tools/compare/README.md`](tools/compare/README.md).

```sh
# 1. On the MiSTer: play and record hashes + AVI
tasty play klmz3-smb.fm2 --rom "Super Mario Bros. (World).nes" \
  --record /media/fat/recordings --hashes

# 2. On the PC: dump FCEUX from power-on (your ROM, same movie)
TASTY_DUMP_DIR=./emu-dump fceux --sound 0 --playmov klmz3-smb.fm2 \
  --loadlua tools/compare/fceux-dump.lua "Super Mario Bros. (World).nes"

# 3. On the PC: first different movie frame, CSV, and side-by-side PNGs
tools/compare/tasty-compare --mister recordings/klmz3-smb.frames.tsv \
  --emu emu-dump --system nes --auto-offset --out ./compare-out
```

Exit `0` means every aligned movie frame matched. Exit `1` prints the first
different movie frame (and the core frame) and writes `frames.csv` plus
`frame-NNNNNN-{mister,emu,diff,sheet}.png` (MiSTer | emulator | heatmap).
`--hashes-only` compares two `*.frames.tsv` files with no video (two MiSTer
runs or two core builds). Per-frame majority leftover is palette-free.
`tools/compare/tasty-compare --check-deps` lists what the machine is missing.

Worked example (TASVideos [3922M](https://tasvideos.org/3922M) “warps” by
Lord_Tom, Maru and Tompa): NES core NTSC, RAM Clear `$00`. Record on the
MiSTer, dump FCEUX on the PC, then:

```sh
tools/compare/tasty-compare --mister recordings/smb3-warps.frames.tsv \
  --emu emu-smb3 --system nes --auto-offset --out ./compare-out
```

Expected: offset +1 from movie 33878, first unique picture 33905. Full
steps: [`tools/compare/README.md`](tools/compare/README.md).

## <img src="art/icons/holubtsi-48.png" width="24" alt=""> Credits and licence

- MiSTer Kun was created by [HeWhoisRed](https://github.com/Hewhoisred) as a gift to the MiSTer community and
  remastered by [baxysquare](https://github.com/baxysquare/mister_kun). The artwork here is derived from that
  remaster and shared on the same terms: use it and remix it freely, and credit the original creator where you can.
- The code is released under the [GNU General Public License v3.0](LICENSE).
- The release binary links third-party code statically; see [THIRD-PARTY-NOTICES.md](THIRD-PARTY-NOTICES.md) and [`licenses/`](licenses/).
- MiSTer Tasty is an independent community project, not affiliated with the MiSTer FPGA project.
