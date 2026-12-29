# SyncNES

The **Nintendo Entertainment System** as a Synchronet external program (door):
cartridges played over the BBS, rendered to the terminal as sixel graphics with
the console's own audio streamed to SyncTERM.

This directory (`xtrn/syncnes/`) is the installed door — the `syncretro` binary,
the FCEUmm core, the lobby, `syncretro.ini`, and your cartridges. The **source**
lives in `src/doors/syncretro/` of the Synchronet source tree.

**One door, many consoles.** SyncNES is not its own program: it is the SyncRetro
door pointed at a different [libretro](https://www.libretro.com/) core. The same
binary runs `xtrn/syncivision` (Intellivision) from the same source, and a third
console is an install directory rather than a new program. What makes *this* one
an NES is `syncretro.ini` — it names the console, its core, its key bindings and
what a cartridge looks like, and both halves of the door read it.

## Building the door binary

On **Windows**, there is nothing to build: installing the door downloads
`syncretro.exe` if it is missing. To replace it with the current build later, run
`jsexec ../xtrn/syncnes/get-binary.js -update`. On **other systems**, build and
deploy it as below before installing the door; the install stops without it.

The `syncretro` binary is not produced by the normal Synchronet build; build it
separately, then deploy it here.

- A checkout of the **Synchronet source tree** — the build compiles against the
  in-tree `xpdev` and `termgfx` libraries, so a binary-only install is not enough.
- **CMake** 3.13+ and a C compiler (**GCC**/**Clang**, or **MSVC** on Windows).

```
cd src/doors/syncretro
./build.sh                 # Windows: build.bat
jsexec deploy.js           # installs the binary into EVERY console install dir
```

`deploy.js` finds each SyncRetro console (any `xtrn/*/lobby.js` that drives the
shared lobby) and puts the binary where that console's lobby looks for it, so
adding a console never means editing the deploy step.

## Installing into Synchronet

SyncNES ships an `install-xtrn.ini`, so the bundled installer registers it for
you — no manual SCFG entry needed:

- **From the BBS, as a sysop** — run **Auto-install New External Programs** (the
  `xtrn-setup` module), find **Nintendo Entertainment System**, install it.
- **Command line** — `jsexec install-xtrn ../xtrn/syncnes`.
- **Terminal sysop command** — `;exec ?install-xtrn ../xtrn/syncnes`.

`syncretro.ini` ships with the package, so there is nothing to seed. The
installer offers (prompted) to download the **FCEUmm** core, which is GPLv2 and
freely redistributable, from the libretro buildbot. Decline it if you have no
outbound internet and drop the core in by hand; you can also run it later:
`jsexec ../xtrn/syncnes/getcore.js`.

`xtrn.ini` is not re-read automatically — `touch ctrl/recycle.term` afterwards.

## Cartridges

**SyncNES ships no cartridges.** They are copyrighted content you supply. Drop
them into `roms/` and they appear in the lobby on the next entry.

- **Extensions**: `.nes`, `.unf`, `.unif`. Add others in `[roms] ext`.
- **Archives do not work.** A `.zip` is invisible to the lobby, and would be
  unreadable by the core anyway — it opens the ROM file itself. Extract them.
- **No BIOS is needed.** Unlike the Intellivision, an NES boots from the
  cartridge alone. The one exception is Famicom Disk System (`.fds`) images,
  which need `disksys.rom` in this directory; if you have it, drop it here and
  add `fds` to `[roms] ext`.
- Identical files under different names are collapsed to one entry, and multiple
  dumps of the same game (`[!]`, `[a1]`, …) collapse to the best-ranked dump.
  Hide anything you don't want with `[roms] exclude`.

## Free games, out of the box

The installer offers (prompted) to download **20 freely-licensed homebrew games**
(about 1.5 MB), so the door has something to play before you supply a single
cartridge — `jsexec ../xtrn/syncnes/getroms.js` runs it later.

**Every one of them was published by its author under a free licence.** That is a
per-game fact, checked by hand, not a property of where the file was found: the
great majority of NES homebrew states no licence at all — which means ordinary
copyright — and is deliberately *not* on the list. Being downloadable is not a
licence. Each ROM is pinned by URL, size and MD5 and verified after download, so
a file that changed upstream is rejected rather than quietly installed.

**The four CC BY-NC-SA titles are non-commercial.** A hobby BBS is squarely fine;
if you charge for access to your board, remove them from `getroms.js`.

With thanks to the authors:

| Game | Author | Licence |
|---|---|---|
| 31 in 1 Real Game! | Mojon Twins | LGPL-3.0 |
| Jet Paco - Space Agent! | Mojon Twins | LGPL-3.0 |
| Lala the Magical | Mojon Twins | LGPL-3.0 |
| Sgt. Helmet Training Day | Mojon Twins | LGPL-3.0 |
| Sir Ababol Remastered | Mojon Twins | LGPL-3.0 |
| Wo Xiang Niao Niao | Mojon Twins | LGPL-3.0 |
| Yun | Mojon Twins | LGPL-3.0 |
| Bootee | Mojon Twins | CC BY-NC-SA 3.0 |
| Cheril the Goddess | Mojon Twins | CC BY-NC-SA 3.0 |
| Miedow | Mojon Twins | CC BY-NC-SA 3.0 |
| Super Uwol | Mojon Twins | CC BY-NC-SA 3.0 |
| Falling | Tragicmuffin | MIT |
| F-FF | Pubby | MIT |
| Lunar Limit | Wendell Scott | MIT |
| RALPH 4 | Michael Chaney | MIT |
| Star Evil | Pubby | MIT |
| Double Action Blaster Guys | NovaSquirrel | GPL-3.0 |
| Concentration Room | Damian Yerrick | GPL-3.0 |
| Nova the Squirrel | NovaSquirrel | GPL-3.0 (code) / CC BY-NC-SA 4.0 (art) |
| Thwaite | Damian Yerrick | GPL-3.0 |

The Mojon Twins' games and several others are fetched from the
[retrobrews](https://github.com/retrobrews/nes-games) collection, which
distributes each author's licence text beside the ROM; Nova the Squirrel and
Thwaite come from their authors' own release pages.

## Playing

The lobby lists the cartridges, keeps a play-activity board (who played what,
when, for how long), and launches the door. In-game:

| Key | |
|---|---|
| `W A S D`, arrows, numpad | D-pad |
| `Z` / `X` | B / A |
| `Enter` / `Backspace` | Start / Select |
| `Tab` | swap the two controller ports (for a game that reads port 2) |
| `+` / `-` | volume (at 0 the door sends no audio at all) |
| `?` | the key list |
| `Space` | pause |
| `Ctrl-S` / `Ctrl-R` / `Ctrl-Q` | stats overlay / reset the console / quit |

A **SyncTERM**-class terminal gets graphics and sound; the door degrades rather
than failing on a terminal without them.

## Your game resumes where you left off

Leaving a cartridge — quitting, hanging up, or a dropped connection — saves
it. Play it again and it picks up right there instead of starting over.
`Ctrl-R` still resets the console for a fresh start whenever you want one.

A cartridge holding a saved game carries a `*` beside its number in the
picker — `  1*│ Astrosmash` — so you can see at a glance where you left
one. The footer spells the mark out too.

## Configuration

`syncretro.ini` ships with the door and holds every setting, fully commented
in-file — including what this console *is* (name, core, key bindings, what a
cartridge looks like), which both the lobby and the native binary read from it.
**It is ours: an upgrade replaces it.** Put your own settings in
`syncretro.local.ini` beside it, which is read second and wins key by key, so it
need hold only what you changed and upstream's new defaults keep arriving
underneath it.

> **Upgrading from a release before this one:** rename your
> `syncretro.ini` to `syncretro.local.ini` **before** pulling. It keeps working
> unchanged — a full config as an overlay simply wins on every key — and you can
> trim it to just your differences whenever you like.

- **`[video] aspect`** — the shape the picture is drawn at. A console's pixels
  are not square: the NES's 256×240 framebuffer was shown on a 4:3 television.
  `core` (default) uses what FCEUmm asks for (1.219, the 8:7 pixel-aspect
  convention, which is what every other libretro frontend does); `4:3` is what a
  television actually showed; `square` is the raw framebuffer, which looks a
  quarter too narrow. The door logs the value it settled on at startup.
- **`[audio]`** — the core's sound, streamed as Opus chunks. The sample rate is
  the core's own (48 kHz here), so there is nothing to set. `volume` is only the
  level a player *starts* at; he changes it with `+`/`-` in-game.
- **`[roms]`** — `dir` (default `roms`), `ext`, and `exclude` (case-insensitive
  substrings of filenames to hide).
- **`[lobby] enter_sound`** — a one-shot sound played when a player enters the
  lobby, on a SyncTERM that can decode audio files (silent on any other
  terminal). A WAV/OGG/FLAC/VOC file you supply, or a wildcard to pick from at
  random. Nothing ships: unlike SyncDOOM, where you can pull a sound out of your
  own WAD, a cartridge has nothing to extract — a console's audio is generated by
  its sound chip as the game runs, so it is nowhere in the ROM as data. Prefer
  OGG or WAV, and keep it short: the file is uploaded to the terminal on every
  entry, so a few KB is the right size.
- **`[lobby] music`** / `music_volume` — background music, looped while the player
  is in the picker and stopped while a game runs. A file or wildcard you supply;
  nothing ships. The terminal keeps the file, so it is sent only once.
- **`[lobby] header` / `footer`** — optional art for the picker. Drop a
  `lobby_header.ans` (or `.msg`) in this door's directory and it is drawn above
  the cartridge list on every page, in place of the built-in title line; a
  `lobby_footer.*` is drawn below it. The extension is picked to suit each
  caller's terminal, the way Synchronet picks among a menu file's `.rip` /
  `.ans` / `.msg` / `.asc` variants. Nothing to configure unless you want to
  point the keys at a different file, or blank one to ignore art that is
  already there. Keep it
  short — every row of art is a row fewer for cartridges.
- **`[text]`** — every string the lobby displays, if you want to re-word,
  re-color or translate it. Write these keys with a **colon** (`title : ...`)
  rather than an `=`, which is what lets the value carry `\1h`-style color codes
  and keep a trailing space. Each key's default is listed in the ini.

Per-user save data (SRAM) is written under `data/user/<num>/nes/`, which
Synchronet auto-cleans with the user account.

## Legal

The libretro API is permissive and the **FCEUmm** core is GPLv2 — both are free
to redistribute. The homebrew above is free too, each under the licence its own
author chose, and `getroms.js` *fetches* it from the authors' distribution points
rather than this repository shipping it.

**Commercial cartridges are none of those things, and none are shipped.**
Sourcing legally-owned copies is the sysop's responsibility. This door's own code
is GPL-2.0.
