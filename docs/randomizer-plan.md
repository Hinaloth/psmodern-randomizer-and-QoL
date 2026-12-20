# Randomizer plan - Optional item randomizer (randomizer branch)

**Tier B. Status: in progress, started 2026-12-02.** The randomizer is opt-in
and off by default. With it off, nothing is patched or hooked, and the run is
identical to the original.

## Goal

A new game can be started from a **seed**. The seed moves the game's items
between the places that give them: dungeon chests, boss rewards, story gifts,
the two buried items and the shops. Logic guarantees that every seed can be
finished. The goal is unchanged: the ending.

The randomizer is internal: seeds are generated and played inside PSModern,
with nothing else to install.

## Design decisions

1. **The seed patches the session's copy of the ROM image.** The C++ reads
   every operand and table through the bus. That makes chest contents, boss
   rewards, gift operands and shop stock data: patching them needs no new
   routine and keeps the lockstep valid, because the oracle runs the same
   copy. The copy keeps its source's identity (`rando::image_digest`). The
   player's file is never written.
2. **Locations** (US Rev-A, read from the image at load and checked
   instruction by instruction):
   - 60 item chests and 6 fight rewards (bank-3 object table `03:AF5C`)
   - 14 story gifts and 2 buried items (`ld a,n` sites, each patched together
     with the item check that names the same item)
   - 69 shop slots in 25 stock lists (`03:B70D`)
   - optionally the 44 reachable money chests

   The FLASH and SECRETS slots stay fixed.
3. **Shops.** *Stock shuffle* (the default) makes shop slots part of the
   shuffle as repeatable offers, with prices following the item: its original
   shop price, else twice its sale price, else 500. Slots as one-time
   locations belong to a later online version, where each purchase must send
   its check once (maintainer, 2026-12-04); the internal randomizer sells
   its stock as repeatable offers.
4. **Logic.**
   - Dungeon interiors are computed from the layouts and every entrance record,
     with locked doors, magic doors and pitfalls.
   - Towns, gifts and story chests follow the maintainer's logic sheet
     ("items - location - logic", 2026-12-02). Where the sheet and the
     walkthroughs differ, the stricter rule is kept.
   - A logic-only mark counts the second Laconian Pot the Laerma tree needs.
   - The Governor's letter can be skipped once Noah joins, so it only holds
     items the ending does not need.
   - Companions join in order through the session in every seed. With
     *Progressive companions* (off by default) they are items in the pool.
     Dr. Luveno's ship stays where it is.
   - *NPC checks* (off by default): Suelo and four hint people hold
     items, and the hint people tell where an important item went.
5. **Fill.** Assumed fill with PSModern's own xoshiro256** generator (no
   library distribution), so a seed is the same on every platform. Every seed
   is checked for beatability before use.
6. **Saves.** A seed plays from its own folder,
   `PSModern/randomizer/<seed>-<shops>-<money>/`, with its own shared save,
   options, automap and `spoiler.txt`. The ordinary saves are never opened. A
   seed cannot be continued on the wrong data, and no per-slot seed record is
   needed. The folder also keeps the placement of the seed's first start
   (`placement.txt`, locations by stable number): a later build whose logic
   differs plays the seed as it started instead of generating it again.

## Stable numbers

Locations and items have stable numbers (`Location::id`: 1000h + object
record, 2000h + gift, 2100h + search, 2200h + person, 2300h + join,
3000h + shop×4 + slot; items by their cartridge number). The engine only sees
patched data, and the session delivers whatever a location holds at the
exploration wait. A placement made elsewhere than the generator can use the
same catalog, patch and session.

## Tasks

- [x] Catalog, logic, generator, spoiler log, image patch (`src/rando/`).
- [x] `--randomizer <seed>[-<stock|off>-<0|1>[-<0|1>-<0|1>[-1]]]` on `psmodern`; the per-seed
      save folder; `--randomizer` on `psmodern_replay`.
- [x] Tests: `rando_unit`, `rom_US_rando` (catalog, logic on the original
      placement, 20,800 seeds per cartridge) and the seeded object probes in
      `dungeon_objects_tests`.
- [x] How-it-works chapter [The randomizer](how-it-works/randomizer.md) and the
      player guide section.
- [x] The session: deliveries at the exploration wait, companions in order
      through `00:16F1`, the save-tail state, notices; Progressive companions
      and NPC checks with hints as options.
- [x] Event items and story gifts named in a note (the game's text and
      windows untouched; 2026-12-05, replacing the chest's "YOU FOUND"
      steps); hints repeat on every telling and wait for a button.
- Deferred to the online version (maintainer, 2026-12-04): shop slots as
  one-time locations, so each purchase sends its check once.
- Deferred (maintainer, 2026-12-04): a declined chest item kept for later
  (with the Lost & Found at Alis's home, for a later online version).
- [x] Starting a seed from the start screen: RANDOMIZER under PLAY, with a
      typed or random seed and the settings.
- [x] The Brazilian cartridge (2026-12-04): `rom_BR_rando` (catalog checked
      instruction by instruction, every setting over 400 seeds),
      `rom_rando_both` (both catalogs agree location by location, one seed
      places alike), `rom_BR_rando_session` (Original and Enhanced) and a
      seeded lockstep run of the Brazilian `first-dungeon` with every option.

## Acceptance

- With no seed, every existing test passes unchanged.
- The catalog matches the image on the US and Brazilian cartridges.
- Every generated seed is beatable under the logic, and the same seed and
  settings give the same placement on every platform.
- A seeded run passes the lockstep on the patched image.
- The maintainer plays one seed from start to Lassic.
