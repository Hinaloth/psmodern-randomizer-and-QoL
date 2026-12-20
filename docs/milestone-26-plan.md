# Milestone 26 plan - Battle rewards and save times

**Status: completed and accepted, Tier A, 2026-12-20.** The implementation
and acceptance are recorded together in **Close milestone 26 with battle reward rates and save times**.

## Scope and decisions

The maintainer selected two contributions from
[neohyuga](https://github.com/neohyuga/psmodern). Issue #20 uses the reward
changes from `319d8ae` relative to `d0db8af`. Issue #21 adapts the save
time proposal from `83bd908` relative to `dbad627`.

- Experience can be 100, 150, 200, 300 or 400 percent. Battle meseta follows
  it by default or stays fixed at 100, 200, 400 or 800 percent. The rates
  activate together at the safe dispatcher boundary or reset. Original
  rates, rounding, saturation and the one-level rule are preserved.
- `--meseta-rate` overrides only battle money. Recording keeps original
  behavior. Formats 1–6 imply linked rates. A fixed meseta rate or 150 or
  300 percent EXP in any committed, pending or backup record requires
  format 7. Version 1.10.2 refuses those preferences but can load the save.
- At `00:1D2D` the host observes the used flag addressed by HL and hashes
  the 1,024 bytes actually saved. A separate `.sav.times` file matches each
  timestamp to its slot and saved bytes. The 8 KiB cartridge file is unchanged.
  Both interfaces record saves during ordinary play. Only Enhanced displays
  local dates and times in Save and Continue. See [Saves](player-controls.md#saves).
- The time follows the frame snapshot and is published after the save.
  Failures leave the save intact. A later save or explicit flush retries
  metadata, including after a stop with clean cartridge RAM.

## Results

Independent plan and implementation reviews completed. The final Windows
build passed all 485 normal checks and 378 playthrough checks without skips.
US and Brazilian tests cover the full reward range, delayed activation,
real saves, cancellation, overwrite, restart and display. Other tests cover
identical slot contents, malformed metadata, failed writes, retries and
downgrade. Render checks cover all in-game languages.

The maintainer tested reward selection and save time readability on Windows
and accepted both on 2026-12-20. The test profile's slot and timestamp matched.
