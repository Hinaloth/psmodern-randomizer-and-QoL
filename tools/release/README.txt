PSModern - Phantasy Star (Sega Master System), rebuilt in C++

PSModern is an unofficial, open-source C++ reimplementation of Phantasy Star
for the Sega Master System. The entire game is playable from start to finish
in pure C++ with no Z80 emulator; graphics, maps, text, and music are read from
your own cartridge dump. It is not affiliated with or endorsed by SEGA or Tec
Toy, and no game data is included.

WHAT YOU NEED

An uncompressed .sms dump of your own cartridge (unzipped) from one of these
two releases:

  US Rev-A          SHA-1 07fcf297be4f4c9d92cd3f119a7ac48467e06838
  Brazil (Tec Toy)  SHA-1 fd8dad6acb6fa75dc8e9bbaea2a7e9fd486fc2dd

Any other file is refused with an explanation.

Optional: with your own Japanese cartridge dump
(SHA-1 c9a40ddd217c58dddcd6b5c0fe66c3a50d3e68e4) added through ADD ROM, you
can play the US Rev-A game with original Japanese text or use the Japanese
FM music and sound effects with either playable version. Select the text
under Language > Cartridge > Japanese (ROM) and the sound in Options.

HOW TO START

1. Extract this folder anywhere you like.
2. Double-click psmodern.exe.
3. On first launch, use Choose ROM file to select your .sms file. PSModern
   remembers it automatically.
4. Select Play on the start screen. Use Add ROM to add the other language, and
   Language or Controls to adjust your setup.

Windows SmartScreen may warn about an unknown publisher because the executable
is not digitally signed. Click "More info", then "Run anyway".

DEFAULT CONTROLS

Keyboard and the first connected controller work together. Every key and button
can be changed on the in-game Controls screen (from the start screen or
Options).

  Action               Keyboard        Controller
  Move                 Arrow keys      D-pad or left stick
  Button 1 / Button 2  Z / X           A / B (positional)
  Pause / Reset        Enter / Bksp    Start / Back
  Power cycle          F5              -
  Fast-forward         Tab             RB (right shoulder)
  Options menu         Escape          Y
  Dungeon map          M               X
  Fullscreen           Alt+Enter       - (Alt+Enter is fixed)

The start screen always responds to the default navigation keys so Controls
stays reachable. Fast-forward cycles 1x -> 2x -> 4x -> 1x while keeping music
and sound effects at normal tempo.

OPTIONS

Press Escape (or Y on a controller) while exploring a town, the world map, or a
dungeon. Open a category with Z/A. On a settings page, use Left/Right to change
a value and choose Save and go back. X/B discards edits and returns to the
category list. From there, X/B returns to the game.

  Language and translations
    Choose Cartridge or SMS Power! with Left/Right and preview a choice.
    Apply language saves it. In-game text changes on returning to play.
    Install or update SMS Power! from the Language screen on the start screen.
  Picture and sound
    Choose widescreen scaling, the CRT TV filter, or PSG/FM audio.
    FM requires the Japanese cartridge ROM.
  Gameplay
    Set encounters, experience and meseta, Automap, or the game windows.
    For the Automap, press M (or X) in a dungeon.
  Controls
    Open keyboard and gamepad remapping.

100% is the original game. Recommended pace: 25% Encounters, 400% EXP / Meseta
(similar to the Nintendo Switch SEGA AGES easy mode).

SAVES & COMMAND LINE

Save through the game's own menu as on the cartridge. Files live in
%APPDATA%\PSModern\shared: one cartridge-compatible .sav shared by both
languages, small companions for options, maps and slot times, and a .bak backup
made before the first write of each session. Only one PSModern window can use
a save at a time. To forget remembered ROMs, delete %APPDATA%\PSModern\roms.txt.

Command-line launch (session overrides):

  psmodern.exe "game.sms" [--encounter-rate N] [--experience-rate N] [--meseta-rate N]
  psmodern.exe --version

Battle meseta follows EXP (100/150/200/300/400%) unless you set
--meseta-rate to 100, 200, 400 or 800. Enhanced displays the last save
time for each slot. Copy the .sav.times file with the save to keep it.

LICENSE

GNU General Public License v3.0 or later (see LICENSE.txt and THIRD-PARTY.txt).
Source and full documentation: https://github.com/carbiecarbie/psmodern
