# PSModern

English | [Português (Brasil)](README.pt-BR.md)

[![CI](https://github.com/carbiecarbie/psmodern/actions/workflows/ci.yml/badge.svg?branch=main)](https://github.com/carbiecarbie/psmodern/actions/workflows/ci.yml?query=branch%3Amain)
[![Latest release](https://img.shields.io/github/v/release/carbiecarbie/psmodern)](https://github.com/carbiecarbie/psmodern/releases)
[![License: GPL-3.0-or-later](https://img.shields.io/github/license/carbiecarbie/psmodern)](LICENSE)

<a href="https://recomplauncher.com"><picture><source media="(prefers-color-scheme: dark)" srcset="https://recomplauncher.com/assets/press/launcher/badge-light.svg"><img alt="Get it on RecompLauncher" src="https://recomplauncher.com/assets/press/launcher/badge-dark.svg" height="48"></picture></a>

> [!IMPORTANT]
> PSModern is an unofficial fan project and includes **no game data**. You need
> your own dump of the Sega Master System **Phantasy Star** cartridge (US Rev-A
> or the Brazilian Tec Toy release).

**PSModern** is an open-source C++ reimplementation of **Phantasy Star** (Sega
Master System, 1987/88) for **Windows, macOS, and Android** with cross-platform
saves. **The entire game is playable from start to finish** in English or
Portuguese, with the same picture, sound, rules, and timing as the original
cartridge — plus optional quality-of-life features that all start off.

| Start screen | Options | Widescreen |
| --- | --- | --- |
| ![PSModern start screen](docs/images/start-screen.png) | ![In-game Options categories in the RPG-style window](docs/images/options.png) | ![A town in the 344x192 16:9 widescreen view](docs/images/widescreen.png) |

<p align="center">
  <img src="docs/images/enhanced-battle.png" width="512" alt="Alis choosing a battle command against Medusa, with HP and MP shown for all four party members"><br>
  <em>Fighting Medusa with the optional Enhanced interface.</em>
</p>

## Rebuilt in C++, no Z80 emulator

PSModern started by running the original cartridge on a virtual Z80 and
rewriting its routines in C++ one by one, checking every change against the
original. That work is complete: **PSModern runs pure C++ and contains no Z80
interpreter.** Your ROM is used only as a data source for graphics, maps, text,
and music.

The Z80 still lives in the test suite as a referee, running beside the C++ code
to verify state and cycle timing instruction by instruction. Along the way, we
documented [how the game works inside][how-it-works] in plain language.

## Optional features

With every option off, PSModern plays identically to the original cartridge.
Turn on only what you want from the in-game **Options** menu (`Escape` or
controller `Y` while exploring):

- **Adjustable encounters & rewards:** scale random encounters (`0%` to `200%`)
  and battle EXP (`100%` to `400%`). Battle meseta follows EXP by default
  or can be set separately from `100%` to `800%`. Setting **25% encounters** and
  **400% EXP / Meseta** gives a pace similar to the Nintendo Switch SEGA AGES
  easy mode. Story and fixed fights never change.
- **Dungeon automap:** press `M` (or controller `X`) inside a dungeon to view
  the parts of the current floor you have explored, saved alongside each slot.
  Choose Side in Gameplay to keep the floor in view while walking in widescreen.
- **Widescreen:** widens the world map, towns, and spaceship flights to
  up to `344x192` using the cartridge's own map data and tiles (on Windows and
  macOS it shows 320 to 344 columns to suit the shape of your screen, so 16:10
  screens are filled too). Battles, menus, and
  dungeons stay centered in their original `256x192` frame. Choose `ON` for
  sharp integer scaling or `FILL` to use more of the screen with light
  smoothing.
- Choose **CRT TV** under **Picture and sound → Picture filter** to give the
  picture the phosphor grille and light spread of a colour TV tube. One
  switch works with Original, Enhanced and all widescreen settings.
- **Fast-forward (`1x` / `2x` / `4x`):** press `Tab` (or `RB`) to speed up
  gameplay while keeping music and sound effects at normal tempo and pitch.
- **Enhanced interface (experimental, untested):** optional UI mode
  (**Gameplay → Game windows → Enhanced**) with a proportional font, spell costs and
  effects, shop equipment comparisons, bag count, and EXP to the next level,
  using the same saves. This feature is experimental and has not been tested
  yet — switch back to `ORIGINAL` at any time.
- **Live language switching:** switch between English and Portuguese during
  exploration without restarting (when both ROMs are added), sharing one save
  file across all languages.
- **Original Japanese text:** select **Language → Cartridge → Japanese (ROM)**
  with both the US Rev-A and Japanese dumps registered. The game uses the US
  release's rules and reads the original Japanese text and font from your dump.
- **SMS Power! scripts:** import the official
  [v2.6.1 source release][sms-power-release] to unlock eight of its scripts on
  either playable cartridge, sharing the same saves: **SMS POWER!** (localized
  English), **SMS LITERAL** (literal English), **SMS FRANCAIS**,
  **SMS FR. ETENDU** (French with added lore), **SMS PORTUGUES**,
  **SMS ESPANOL**, **SMS CATALA** and **SMS DEUTSCH**. All of them use the
  experimental **Enhanced** interface. Its own help lines and short labels
  during play follow the script's language. The project wrote the French,
  Spanish, Catalan and German ones itself; no native speaker has reviewed them
  yet, and corrections are welcome.
- **Japanese FM soundtrack:** if you also own the Japanese cartridge, switch
  between `PSG` and `FM` under **Picture and sound → Music and effects** to hear its FM music
  and sound effects.
- **Full control remapping:** keyboard and gamepad work together, and every key
  and button can be remapped from the in-game **Controls** screen.
- **More quality-of-life switches:** under **Quality of life**, **Door keys** opens a locked or magic door with a button
  press when its key is in the bag, **Menu cursor** lets menus remember where
  you left their cursor, and **Hover button** boards the Hovercraft, once you
  have it, with just a button press when you face the sea, and gets off when
  you face land. **Revealed map** shows the whole floor of the dungeon you are
  in on the automap, **Fake walls** marks the game's hidden passages on the
  automap with hatching until you walk through them, and **Pitfalls** shows
  pitfalls before you fall in (with Revealed map, every one in the dungeon).

Options are sorted into pages so you can find them quicker:

<p align="center">
  <img src="docs/images/options-pages.png" alt="The Quality of life page on Pitfalls, the Gameplay page with the automap on Button, and the Picture and sound page in Portuguese">
</p>

## Item randomizer

**RANDOMIZER**, under **PLAY** on the start screen, starts a game where the
items have moved between dungeon chests, boss rewards, story gifts, the two
buried items and the shops. Every seed can be finished. Type or draw a seed and
choose what moves: shop stock, money chests, companions as items, people who
give an item and a hint, cheap key items, empty chests and experience as an
item. Notes at the bottom of the screen name what you receive. Each seed
keeps its own saves and a spoiler list ([details][randomizer]).

<p align="center">
  <img src="docs/images/randomizer.png" alt="The start screen with Randomizer under Play, and the randomizer screen with a seed and its settings">
</p>

## How to install and play

### What you need

An uncompressed `.sms` dump of your own cartridge (unzipped). PSModern checks
the file and refuses unsupported dumps with an explanation.

| Release | SHA-1 |
| --- | --- |
| US Rev-A | `07fcf297be4f4c9d92cd3f119a7ac48467e06838` |
| Brazilian (Tec Toy) | `fd8dad6acb6fa75dc8e9bbaea2a7e9fd486fc2dd` |

Optional add-ons:

- **Japanese text and FM sound:** register your Japanese cartridge (SHA-1
  `c9a40ddd217c58dddcd6b5c0fe66c3a50d3e68e4`) via **ADD ROM** on the start
  screen. Text requires US Rev-A. FM is a separate option on either playable
  cartridge. See the [language](docs/player-controls.md#language) and
  [sound](docs/player-controls.md#sound) settings.
- **SMS Power! scripts:** open **SMS POWER! TRANSLATION** on the start
  screen and choose **Download and install**. For manual installation, import
  **Source code (zip)** from the [official v2.6.1 release][sms-power-release]. Choose
  a script under **Language → SMS Power!** and confirm **Apply language**. English scripts imported with an earlier release
  keep working; import the ZIP again to add the other six.

### Windows

1. Download `PSModern-<version>-windows-x64.zip` from the
   [Releases page][releases] and extract it into its own folder.
2. Double-click `psmodern.exe`.

> [!NOTE]
> Because `psmodern.exe` is not digitally signed, Windows SmartScreen may show
> an "unknown publisher" warning. Click **More info** and then **Run anyway**.

### macOS (Apple silicon and Intel, macOS 11+)

1. Download `PSModern-<version>-macos-universal.zip` from the
   [Releases page][releases], open it, and drag `PSModern.app` to Applications.
2. Launch `PSModern.app`.

> [!NOTE]
> The app is not notarized by Apple, so macOS blocks the first launch.
> Control-click `PSModern.app`, choose **Open**, then **Open** again. On
> macOS 15 or later, try to open it once, then click **Open Anyway** in
> **System Settings > Privacy & Security**.

### Android (ARM, Android 7.0+)

1. Download `PSModern-<version>-android-arm.apk` from the
   [Releases page][releases] on your phone and install it (you may need to allow
   **Install unknown apps** for your browser or file manager).
2. Open **PSModern**. Both portrait and landscape touch layouts and physical
   gamepads are supported.

### First launch

On first launch, use **Choose ROM file** to select your uncompressed
`.sms` file. PSModern remembers it from then on (Android keeps an internal
copy). Pick **Play** (tap **1** on Android) on the start screen, or use
**Add ROM**, **Language**, and **Controls** to customize your setup.

### Saves

Saves use the original cartridge `.sav` format (compatible with Master System
emulators) alongside a `.bak` backup and small companion files for options,
dungeon maps and save times. Enhanced shows the last save date and time per
slot. Thanks to [neohyuga](https://github.com/neohyuga/psmodern) for the
battle reward and save time contributions. All languages and platforms share the same save format.

To move saves between Windows, macOS, and Android, close PSModern on both
devices, back up the destination folder, and copy the files inside `shared/`:

- **Windows:** `%APPDATA%\PSModern\shared`
- **macOS:** `~/Library/Application Support/PSModern/shared`
- **Android:** `Android/data/org.psmodern.game/files/shared/`

## Quick controls

Keyboard and the first connected controller work at the same time. Everything
can be customized on the **Controls** screen (from the start screen or Options).

| Action | Keyboard | Controller |
| --- | --- | --- |
| Move | Arrow keys | D-pad or left stick |
| Button 1 / Button 2 | `Z` / `X` | `A` / `B` (positional) |
| Pause / Reset | `Enter` / `Backspace` | `Start` / `Back` |
| Power cycle | `F5` | - |
| Fast-forward (`1x`/`2x`/`4x`) | `Tab` | `RB` (right shoulder) |
| Options menu | `Escape` | `Y` |
| Dungeon map (when Automap is on) | `M` | `X` |
| Fullscreen | `Alt+Enter` | - |

On a Mac keyboard, `Enter`, `Backspace`, and `Alt` are `Return`, `Delete`, and
`Option`.

You can also launch from the command line (on macOS, use
`PSModern.app/Contents/MacOS/PSModern`):

```sh
psmodern.exe "path/to/your-game.sms" --encounter-rate 25 --experience-rate 400
```

See the [Player guide & controls][controls] for full details on remapping,
options, the enhanced interface, automap rules, widescreen, saves, and
command-line flags.

## Building from source

Windows builds use the [pinned MSYS2 UCRT64 toolchain][dependencies]. From a
UCRT64 shell:

```sh
cmake -S . -B build-rel -G Ninja -DCMAKE_BUILD_TYPE=RelWithDebInfo
cmake --build build-rel
ctest --test-dir build-rel --output-on-failure
./build-rel/psmodern.exe "path/to/your-game.sms"
```

- **macOS:** with Xcode Command Line Tools, CMake, and Ninja,
  `tools/package-macos.sh <output-folder>` builds SDL2 and the universal
  `PSModern.app`; see [macOS build](docs/dependencies.md#macos-build) for
  development builds and tests.
- **Android:** follow the
  [Android build guide](docs/dependencies.md#android-family-build) to build the
  APK yourself.

Tests that need a ROM skip automatically if none is configured. See
[Development][development] for ROM test paths, recordings, and lockstep
verification.

## Documentation

- [How the game works inside][how-it-works] — plain-language chapters covering
  the Master System hardware, controls, random numbers, party, sound, dungeons,
  text, world map, menus, battles, interactions, scenes, and interrupts.
- [Player guide & controls][controls] — controls, options, enhanced interface,
  automap, widescreen, saves, and CLI flags.
- [Project status][status] & [Roadmap][roadmap] — current architecture,
  verification summary, and future ideas.
- [Project history][history] — milestone-by-milestone log.
- [Original quirks][quirks] — original cartridge oddities kept on purpose and
  differences between the US and Brazilian versions.
- [Design][design] — goals and architectural decisions.

## Credits, disclaimer, and license

**SMS Power! translation credits:** Maxim (project lead and programming), Z80
Gaiden (programming), Paul Jensen (translation and editing), Satsu (additional
translation), Popfan (literal script revisions), and Frank Cifaldi (localized
script editor). French: ichigobankai, Wil76, Elz and Vingazole, with Cleeem
for the extended French script. Brazilian Portuguese: ajkmetiuk. Spanish:
kusfo. Catalan: kusfo and RetroAND. German: Popfan. The card after the ending
and the **SMS POWER! TRANSLATION** screen name the chosen script's
translators.

PSModern is unofficial and is not affiliated with or endorsed by SEGA or Tec
Toy. Phantasy Star is a trademark of SEGA.

Licensed under the GNU General Public License v3.0 or later
([GPL-3.0-or-later](LICENSE)). Bundled runtime libraries and their licenses are
listed in the release zip's `THIRD-PARTY.txt`.

[releases]: https://github.com/carbiecarbie/psmodern/releases
[sms-power-release]: https://github.com/maxim-zhao/psrp/releases/tag/v2.6.1
[how-it-works]: docs/how-it-works/README.md
[controls]: docs/player-controls.md
[randomizer]: docs/player-controls.md#randomizer
[status]: docs/project-status.md
[roadmap]: docs/roadmap.md
[history]: docs/project-history.md
[quirks]: docs/original-quirks.md
[design]: docs/design.md
[dependencies]: docs/dependencies.md
[development]: docs/development.md
