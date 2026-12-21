# How it works: the randomizer

The randomizer is an optional way to play. A seed moves the
game's items between the places that give them, and a set of rules makes sure
the game can still be finished. Nothing here changes the original game: with
no seed, PSModern plays the cartridge exactly.

## The game reads its items from the cartridge

**ROM static.** Almost every place that gives an item names it in the
cartridge's data, not in its code:

- A dungeon chest is a seven-byte record in bank `03` (`03:AF5C`): floor,
  cell, the address of its "done" byte, a type, and two data bytes. An item
  chest keeps the item in the first data byte and its trap in the second; a
  money chest keeps a two-byte amount. A fixed fight keeps its monster in the
  first data byte and the item it leaves in the second. The object check
  (`01:6963`) copies these into `$C2DF` (item), `$C2E0` (trap) and `$C2DD`
  (money), and the chest routine (`00:290A`) hands them out.
- A story gift loads its item with one instruction, `ld a,n`, into the current
  item (`$C2C4`) before the inventory addition (`00:279F`). Fourteen such
  places give items: Nekise in Camineet (`01:4908`), the third secret in Scion
  (`00:2C6C`), the passport office (`01:4B37`), Myau's trade (`01:4C5F`), the
  Governor (`01:4CC0`), the gas shield, cake and crystal sellers (`01:4FCC`,
  `01:514B`, `01:532B`), the torch trade (`01:541C`), Tajima (`01:54C8`),
  Dr. Mad (`01:4A36`), Hapsby and the hovercraft in Bortevo (`01:5546`,
  `01:5576`) and the Laerma tree (`00:257D`).
- The two buried items are `ld a,n` instructions in the search command
  (`00:2890`, `00:28AC`).
- A shop's stock is a ten-byte list in bank `03` (`03:B70D`): a count, then up
  to three items with their prices. A town scene picks the list with the low
  five bits of its scene byte (`$C2DB`).

**ROM static.** Several gifts check whether the party already carries the item
before handing it over, with an inventory search (`00:282E`) on the same item.
Five of them name the item a second time for that check: Nekise (`01:4910`),
the Governor (`01:4CA6`, `01:4CC9`), Tajima's comparison with Noah's armour
(`01:543C`) and Dr. Mad (`01:4A29`).

## A seed changes the game's copy of the cartridge

**Maintainer decision (2026-12-02).** PSModern's C++ reads every instruction's
operand and every table through the memory bus, as the original does. A seed
is therefore applied to the session's own copy of the cartridge image: the
placed item is written into the chest records, the gift and search operands
(both the gift and its check), and the shop lists with a matching price.
Nothing else is changed, the player's file is never written, and the game runs
the same verified code. The copy keeps the identity of the cartridge it came
from, so every feature that chooses by cartridge still recognises it.

**ROM run.** The dungeon object probes (`dungeon_objects_tests`) run the
rewritten object check against the original program on three seeds' images,
with money chests turned into item chests and back: about 150,000 calls
matched, and every chest held what its seed placed.

## Where items may go: the logic

**Maintainer decision (2026-12-02).** What each town, dungeon and event needs
follows the maintainer's logic sheet. Among its rules:
- The Road Pass opens the spaceport. Noah's (Lutz's) recruitment and the Road
  Pass open Gothic, Loar, Abion and Bortevo; so does the Hovercraft alone, by water.
- Dr. Luveno's ship (the Dungeon Key for his hideout, and Hapsby) opens the rest
  of Motavia and Dezoris; the spaceport and the Hovercraft open them too.
  Sopia also needs the Gas Shield.
- The Compass chest appears only after Odin is cured.
- The Dungeon Key chest appears only after Eppi's elder has spoken.
- Eppi, in the forest, is reached with the Compass or by Land Rover
  (maintainer's play-test, 2026-12-04): its shop, its elder and the Dungeon
  Key chest that the elder opens.
- The Laerma nuts need a Laconian Pot besides the one Myau's trade takes.

**ROM static, maintainer's play-test (2026-12-15).** The way to Gothic is the
manhole in location 5 (tile `4Ch`), which opens only once `$C506` is non-zero
(`01:7938`). Only Noah's recruitment sets it (`01:5197`), after taking the
Governor's Letter, whether or not Noah then joins (a seed joins the next
companion in order). With Progressive Companions, Noah can come from anywhere
while the manhole stays shut, so the gate is the event's own needs (the Road
Pass, the Passport and the Letter; Maharu Cave is reached with the first two),
not Noah in the party. The Hovercraft reaches the same lands by water
(maintainer's play-test, 2026-12-15), so either way opens them, and the
Hovercraft needs nothing else (maintainer, 2026-12-21): a seed may lead
through the Road Pass and the manhole, or through the Hovercraft, and both
stay open. The same goes for the lost island's tower and Drasgow's dungeon,
which only the Hovercraft reaches. On Motavia the Hovercraft also goes round
the sea from Paseo: the Road Pass, the Passport and the Hovercraft reach
Uzo, Casba, Casba Cave and Tajim's Cave, and from Uzo Dezoris, without
Luveno's ship (maintainer, 2026-12-21). Sopia needs the Gas Shield either
way; the Mirror Shield buried on the lake's island needs Sopia's leader too,
since the dig checks his story byte (`$C509`, `00:28A2`), and the Hovercraft.

**Maintainer decision (2026-12-14).** Taking Luveno's ship before the Land
Rover cuts Paseo's side of Motavia off (Paseo, its shops, the passageway to its
palace, Maharu Cave) until the Land Rover or the Hovercraft, which reaches it by
water. The logic cannot say "the Passport, but only before the ship", so the
Land Rover is never placed on that side (`paseo_side`): an early ship then only
delays it. What the Land Rover's own
location needs may still lie there; visiting Paseo before taking the ship
avoids that.

**Maintainer decision (2026-12-04).** Buying is gated by money, which the
logic cannot count: most of it comes from fights. A shop slot counts only once
the whole party is together, since more members meet more enemies at once.
The option *Cheap key items* sets the price of every item the logic needs
(`Catalog::progression`) to 1 meseta in a shop, and drops that gate. The
settings text gains a sixth field, `-1`, only with that option on, so the
save folders of earlier seeds keep their names.

**Maintainer decision (2026-12-04).** Empty chests have three settings.
*Vanilla* leaves them out of the shuffle. *Shuffled* adds them to it: their
"nothing" goes into item chests only, so another chest may end up empty.
*Filled* gives each one an everyday item drawn with the seed's random numbers
(Cola, Burger, Flash, Escaper, Transer; the first two three times as likely,
Flash twice). The settings text gains a seventh field, `-shuffled` or
`-filled`, after the sixth (`-0` when cheap key items are off). A seed's
`placement.txt` written before this option has no line for the empty chests,
and they stay as the original has them.

**ROM static.** An empty item chest is a chest record (kind `01h`) holding
item 0; its trap is the record's next byte (`record+6`), tested at `00:2901`
before the contents. The patch writes the new item and keeps the trap, so a
trapped empty chest that now holds an item is still trapped, and a chest given
"nothing" keeps its own trap.

Where the sheet and published walkthroughs differ, the stricter rule is kept. A
stricter rule only narrows the shuffle; it can never make a seed unwinnable.

**ROM static.** Inside the dungeons nothing is written by hand. The randomizer
walks the floor layouts from every entrance record of every area (kind `0Ah`,
the lists named by the area records at `00:0DF1`):
- Stairs join a floor to the next.
- A pitfall drops to the floor below.
- Plain doors and fake walls let the party through.
- Locked doors need the Dungeon Key.
- Magic doors need the Miracle Key or Noah's spell.
- Myau's spell lets the party walk over a pitfall.

So each chest, fight and dungeon event gets exactly the keys its own
floor plan asks for. The walk reaches all 95 item chests (35 of them empty in the original), all six fight
rewards and every dungeon gift. A cell that holds two records is counted once,
because the object check stops at the first.

**Maintainer decision.** The Governor gives nothing once Noah has joined
(`01:4C9F`). A Letter found elsewhere makes that possible, so the Governor
only ever holds items the ending does not need.

**Maintainer decision (2026-12-15).** In a seed, every item the logic counts
is kept: the patch sets its sale price to zero (bank 3, the word `00:2CCF` reads)
and its "cannot drop" bit (bit 2 of `01:7FAB`). The original lets the Cake, the
Passport, the Gas Shield, the Polymaterial, the Laconian Sword, Axe and Shield,
and the Crystal be dropped or sold (the Ice Digger sold), and a seed has one
copy of each, wherever it lies. The shops then refuse a second copy while the
party carries one (`refused_purchase`). A spare copy would hold a bag slot for
good, so the second Passport (Paseo's Second-Hand Shop) becomes a Burger when
that slot is shuffled; the Laconian Pot keeps its two.

**ROM static.** A gift or buried item asks `00:282E` whether the party
already carries its item before giving it; carried, the game gives nothing.
Most spots spend nothing first and can be tried again, though the cake seller,
the gas shield seller and the Passport office take the money before they ask.
Two are done for good first. The buried flute's spot is shut until Uzo's
villager tells of it (story byte `$C507` set to 1), and its search marks it
searched (`FFh`, `00:288A`) before the check. Laerma's tree asks for the
Laconian Pot, which stays in the bag, and takes the torch used on it
(`00:2571`) before the check. The catalog keeps every such check's return
address (`carry_checks`; the two searches share `00:28B7` and tell themselves
apart by the location number in `$C309`) and marks those two spots
(`spent_first`). In a seed the host answers "not carried" at those two spots,
so the item comes even when the party has one already
(`Session::give_anyway`): the flute's spot still opens once, after the
villager, and gives whatever it holds that one time.

**Maintainer decision (2026-12-14).** Palma's Passport office sells nothing
once Luveno's ship is the party's (maintainer's play-test), so it too only
ever holds items the ending does not need.

## Filling a seed

**Maintainer decision.** The generator uses its own 64-bit random numbers and
no library distribution, so a seed gives the same game on every platform. The
items the rules mention are placed first. Each one goes where the party could
reach while carrying every such item not yet placed (an "assumed fill"). The
rest fill the remaining places, money only into chests. A finished seed is
checked once more from an empty inventory before it is used. The FLASH slots
stay on sale so every dark dungeon has a light, and the SECRETS slot stays
because its third purchase is the Road Pass gift.

**ROM run.** The randomizer tests generate 400 seeds for each of 52
combinations of the settings (20,800 in all) on each cartridge, US and
Brazilian. Every seed is beatable,
repeatable, and moves the original contents without adding or losing any
(with *Filled*, adds exactly one everyday item per empty chest).
Under the same rules the original placement is beatable too, the check that
the rules ask nothing the original game does not need.

## Places in the spoiler and the hints

**ROM static.** Small dungeons share floors, each in its own part of the
16×16 grid: internal floors 16 to 19 hold Iala Cave and Naula Cave, floor 2
holds Camineet's Warehouse and the Passageway to Dr. Mad's House, and floors
8 to 10 hold parts of both Medusa's Tower and Baya Malay. The location table
(00:0DC1) has 44 dungeon entrances.

**Maintainer decision (2026-12-04).** A dungeon location is named by the place
of the entrance that reaches it (the dungeon walk runs once per entrance), with
the names of the maintainer's logic sheet, after the Phantasy Star Cave, and
the US cartridge's spelling (TAJIM). Its floor is the map window's label
(`floor B3`, `floor 2`, computed per stack, so Baya Malay's floors continue
Medusa's Tower's numbers). A shop is named by what it first sold: a food shop
(Cola, Burger), an armory (anything equipped, the upper nibble of `01:7FAB`),
a vehicle shop (the Land Rover), or a second-hand shop. `rom_*_rando` checks
that every entrance has a place and that every entrance reaching a location
agrees. The spoiler is rewritten at every start from the kept placement.

## Story bytes, companions and the session

**ROM static.** Some events record themselves in a story byte the first
time they happen:
- Suelo, the healer in Camineet, sets `$C501` (`01:48E6`), then restores the party
  for free (`00:2A6D`).
- The villagers of Uzo and Casba set `$C507` and `$C508`, and Sopia's leader
  sets `$C509`.
- Eppi's elder clears `$C604`, the done flag of the Dungeon Key chest, so
  that chest appears. He asks first (`0056h`, `01:4B9D`); on a yes he clears
  it only when the bag holds no Dungeon Key (`01:4BAB`-`4BB5`), then tells
  his story (`0058h`, `01:4BB7`), with or without the key.

**Maintainer decision (2026-12-06).** In a seed the warehouse chest holds
something else and the Dungeon Key may already be in the bag, so the host
decides the elder's event. Reported through `01:575A`, his question keeps the
value of `$C604`; the telling that follows a yes clears it the first time,
whatever the bag holds (his NPC check is then given), and on any later talk
puts the kept value back, so an opened chest never comes back. A no shows
another message and changes nothing. A seed that had the key when the elder
was first asked gets both at the next yes.

The maintainer found these by watching the save while playing; the writes
confirm them.

**ROM static.** Each companion joins through one call of the record-enable
routine `00:16F1`, followed by a store of the party size:
- Myau at `01:4C53`, in the Laconian Pot trade.
- Odin at `00:246D`, in the Alsulin's use; this also clears `$C600` (the
  Compass chest) and sets `$C50A`.
- Noah at `01:519A`, which also sets `$C506`.

`00:16F1` writes only through IY and then refreshes the four records. Its
refresh (`00:17BA`) leaves bank 3 in the upper slot. The party size is a
count of records from the first, so in the original the joins can only
happen in that order. In a seed the Alsulin or the Letter can come early;
the original stores would then count records that were never enabled.

**Maintainer decision (2026-12-02).** In every seed, the image points each
join's IY at a scratch record and its party-size store at a marker in the
save's tail. The four events that asked the party size whether their
companion had joined ask the marker instead: Myau's trade `01:4C0D`, the
Governor `01:4C9F`, and Noah's two events `01:515F` and `01:516F`. The
session then joins companions in order, Myau, Odin, Noah, whichever event
or item brings them. It writes the original join's gear and the party size,
and the host calls `00:16F1` for the record at the free-exploration wait,
as it opens Options there. The bank found at the wait is put back when the
call returns. Dr. Mad's and Tajima's checks still read the real party.

Until 2026-12-04 the generator left its placements marked as not a seed's,
so the patch never wrote these operands and the joins ran as in the
original. Generated placements are now marked, a placement kept in a seed's
folder is always taken as a seed's, and `rando_unit` checks the written
operands. A seeded lockstep run of `first-dungeon` with both options passes
on the retargeted image.

Such a seed could leave a party with a gap: Odin's or Noah's event sets a
party size that counts the companions before him whether they came or not.
A companion who has joined keeps a level (offset 5 of his record), dead or
alive; a slot never joined is empty. When the session finds a gap, the
companions present become the first ones in order: the later records are
cleared, the party size counts the members in order, and the owed companions
join through the join routine. A party in order is never touched.

**ROM static.** Scion's secret is a shop row selling item `40h` (SECRETS),
whose name no other screen shows. Buying it twice gets two refusals
(messages `0142h`, `0144h`, counted in `$C2EC`); the third purchase charges
and gives the item of `ld a,33h` at `00:2C6C` (the Road Pass), with
`0146h`. **Maintainer decision (2026-12-04).** In a seed, item `40h`'s
8-byte name entry takes the name of the item that purchase gives, copied
from the cartridge's own table (ALLY for a companion), so the shop lists
what it sells. The refusals and the price are the original's, except with
*Cheap key items*: when it gives an item the logic needs, its row costs 1
meseta. The Drasgow seller's and the passport office's prices are written in
their code and their words, which a seed leaves as they are.

**Maintainer decision (2026-12-04).** The retranslation names items from its
own table. A seed amends its copy the same way (`app/rando_translation.cpp`):
item `3Fh` is "Ally" and item `40h` takes the entry of the item Scion's secret
gives. Dialogue is never rewritten, in any language: a line that names an
original item (the Drasgow seller's gas shield, a gift's words) keeps it.

**Maintainer decision.** Two options, both off by default:
- *Progressive companions.* The three companions become items in the pool,
  and the three join events hold seed items. A companion found in a chest or
  fight arrives as the item numbered `3Fh`, which no location, shop or routine
  uses; the seed renames it ALLY (ALIADO). The session takes it out of the bag
  and the next companion joins. A companion is never placed in a shop or a
  gift, which could give it twice.
- *NPC checks.* Suelo, the two villagers, Sopia's leader and Eppi's elder
  each hold one item, adding filler to the pool. The four who tell of
  something also give a hint: where a seed put one item the ending needs.

**ROM static.** Each telling is one branch ending `ld hl,message; jp 575A`:
Uzo's villager `013Eh` at `01:4F2E`, Casba's villager `0174h` at `01:4F6B`,
Sopia's leader `01F4h` at `01:50A0` (after her fee, charged again on every
visit as in the original) and Eppi's elder `0058h` at `01:4BB7`. None of the
four checks its story byte first, so the branch runs on every visit with that
answer. The catalog reads each message number from that code.

**Maintainer decision (2026-12-03).** The host reports each message that
starts at `01:575A`. A hint person's telling queues their hint again, so a
player can go back and hear it. The hint shows after the person's window
closes and stays until a fresh press of button 1 or 2, which the game does
not receive; a blinking arrow marks it. The timed notices (joins, money)
wait while the game runs one of the session's calls.

**Maintainer decision (2026-12-06).** Every note behaves as a hint does: it
stays, with the blinking arrow, until a press of button 1 or 2 that starts
after it has been up for half a second (30 frames; the game does not see
that press), or for 30 seconds (1,800 frames), and then the next queued note
takes its place.

**ROM static.** A chest gives its item with `00:293F`: `ld hl,B592` (bank 12,
"YOU FOUND ]." where `]` is the name of the item in `$C2C4`), `call 31CF`
(opens the dialogue window if `$C2D3` is clear, prints, waits),
`call 279F` (puts `$C2C4` in the bag and plays sound `B3h`),
`ld a,D0h; ld ($C900),a`, then `jp 3464` (closes the window).

**Maintainer decision (2026-12-05).** An item an event gives (an NPC
check) goes into the bag from the exploration wait, `$C900` gets the chest's
pickup sound (read from the running cartridge's `00:2949`, after the session
checks the chest's code at `00:293F`), and a note says "Received <item>". No
window of the game opens and the game's text is never changed: the person's
words still name the original item, the note names the real one. Money gets
the same note. Until 2026-12-05 the session called the chest's own "YOU
FOUND" steps (`00:31CF`, `00:279F`, `00:3464`) for this; borrowing the
game's window cost a fix for the pad bytes and one for the Enhanced text box,
so the note replaced it.

**ROM static.** Sixteen places call or jump to `00:279F`. The chest
(`00:2945`) and a buried item (`00:28BF`) print "YOU FOUND" first; the shop
(`00:2C1F`) prints "THANK YOU". The other thirteen are story gifts: the person
speaks (naming the original item), writes `$C2C4` and adds the item with no
line of its own. Dr. Mad's reward goes through a fight and the chest instead.

**Maintainer decision (2026-12-06).** XP as Item, a setting: nineteen
experience bundles (one of 10,000, two of 5,000, three of 1,000, five of 500,
eight of 50) take the places of nineteen everyday fillers (Cola, Burger,
Flash, Escaper, Transer, or 100 meseta and less), chosen with the seed's
random numbers, and go into chests only. The settings text then writes every
field, the empty chests' one included (`vanilla` too), and ends with `-xp`;
a bundle's amount is a sixth number on its `placement.txt` line, written only
when nonzero, so older files read as before. The spoiler names it `N XP`.

**Maintainer decision (2026-12-15).** XP as Item has a third value, Max: four
more bundles of 10,000 (twenty-three in all, 65,900), enough for every member
to reach level 30 and the experience counter's ceiling (65,535) from the
bundles alone. Its settings text ends with `-xpmax`.

**ROM static.** Items 3Dh (M SYSTEM) and 3Fh are never given in the original.
A chest holding experience is patched to hold 3Dh, renamed EXP in the seed's
image (both languages; the retranslation's name too), so the chest's own
"YOU FOUND" names it. Each chest record names its done-flag byte (`record+2`),
which the chest's code sets to FFh when it is opened.

**ROM static.** Each character's level rows are in bank 3, eight bytes a
level; `00:17BF` loads them, four `ld iy,record; ld de,table` pairs ten bytes
apart (Alis `B8A7h`, Myau `B997h`, Odin `BA87h`, Noah `BB77h` on both
cartridges). Bytes 4 and 5 of row L are the experience level L needs (the
award at `00:1754` reads the row past the current level). `00:17BA`
refreshes every record whose processing flag is set from its level's row,
leaving current HP and MP alone. The join (`00:16F1`) sets level 1 and calls
the refresh, and never writes the experience bytes (`record+3`, `+4`).

**Maintainer decision (2026-12-06).** The session takes every EXP out of the
bag. For each XP chest whose done flag is FFh and whose bit in `$C6F8`–`$C6FB`
is clear, it sets the bit and adds the amount (capped at 65,535) to every
record in the party and alive (processing flag set, level not 0), and to each
companion who has not joined (level 0): banked, the level left at 0, so the
session still takes the companion as not joined. Then every active member
below level 30 whose experience reaches the next rows' thresholds gets all
those levels at once, and the host calls `00:17BA` for the stats. A banked
companion catches up at the first exploration wait after his join. Notes say
"Received N XP" and "<name> reached level L"; the names come from the
translation's players or the cartridge's table at `00:31BB`. A dead member
gets nothing, as after a battle.

**ROM run.** The randomizer tests check, on each cartridge, that a closed
chest pays nothing, an opened one pays once, 10,000 takes Alis to 21 and Myau
to 20, Odin's banked 10,000 gives him 19 after his join, Noah's stays banked
at level 0, and a dead member gets nothing. The ROM session test marks the
10,000 chest opened and puts EXP in the bag in a real session: the bundle is
paid and noted, Alis, Myau and Odin reach 21, 20 and 19, the game's refresh
takes Alis's maximum HP from 25 to 187, Noah banks his share, and the party
stays on the map, on both cartridges and in both interfaces.

**Maintainer decision (2026-12-05).** In a seed a shop refuses a second
copy of an item the game never lets go: a second one would hold a bag slot
for good. The mark is the game's own, bit 2 of the item's byte at `01:7FAB`,
which the drop routine tests (`00:2763`, `and 04h`) before its "cannot give
up" line; the Passport, the Cake and the Magic Lamp, among others, lack it
and are sold again. A second Laconian Pot is sold (Myau's trade takes one,
the Laerma tree needs another); a third is not.

**ROM static.** `00:2BE6` takes the shop list's answer: `bit 4,c` (button
1), `pop bc`, and `jr nz` to the goodbye at `00:2C2D` (`WELL, COME AGAIN.`,
the list and money windows closed, `jp 3464`); otherwise HL is the chosen
row (item, price) and the count and money checks follow before any money is
taken. In a seed `00:2BE6` is an observed entry. When the session refuses the
row's item (`Session::refused_purchase`), the host sets bit 4 of C before
the segment runs, so the sale becomes leaving the list in the game's own
code, and the session's notice (`You already have <item>.`) is shown. The
ROM session test stages a whole visit from the map (`00:2BC0` with the
shop's number in `C2DB`), answers yes, picks a Land Rover the bag already
holds, and checks the notice, the money, the bag and the return to the map,
on both cartridges and in both interfaces.

**Maintainer decision (2026-12-05).** In a seed, `00:279F` is an observed
entry. When it is entered from anything but the chest (return `00:2948`), a
buried item (`00:28C2`) or the shop list (`00:2C22`), which name the item in
the game's own words, the host queues a note naming `$C2C4`
(`Session::received`): a story gift, a dungeon seller (the gas shield, the
cake, the passport office). The add then runs untouched. There is no note for
the companion placeholder (its join has its own) or when the bag is full
(`00:279F` adds nothing at 24 items). `01:575A` is observed too, for the
hints.

**Maintainer decision (2026-12-04).** The machine does not show a redirected
entry to the host hook, so the host shows each routine it calls (a
companion's join) to the Enhanced interface's window and text watchers
itself.

**Maintainer decision.** What the session has given lives in the 39 bytes
after the last done flag, `$C6D9`–`$C6FF`. No instruction names them, and a
new game leaves them zero. The save copies the 1,024 bytes from `$C300`, so
they follow the slot. The tail holds:
- `$C6E0`: the scratch record.
- `$C6F0`–`$C6F2`: the join markers.
- `$C6F3`: the companions joined.
- `$C6F4`: one bit per delivered event.

An item waits while the bag is full.

**ROM run.** `rando_session_tests` plays the first-dungeon recording through the
real frame driver on a seed with both options on:
- It sets Myau's join marker once the party walks Camineet. Myau joins at
  level one with full HP from the game's refresh.
- Then it puts the placeholder in the bag. Odin joins with the original
  join's gear, and the placeholder leaves the bag.
- Then it sets Suelo's byte. Her item lands in the bag with no window of the
  game opening, and a note names it once the joins' notes have shown.
- It reports Uzo's villager's telling. The hint shows once the party walks
  again, is still up 400 frames later, and leaves at one press that opens
  no window. The driver has reported the game's own messages from `01:575A`.
- With the party standing at the frame wait (`00:0055`, which reloads what it
  uses), it points the CPU at `00:279F` with an item, as a gift with a closed
  window does. The game adds it with no window, and a note names it.
- Once the recording has been through two of Camineet's houses and stands on
  the map, the party stands still: the recording never saw what the seed
  changes. Nothing the session does starts a conversation (the host puts the
  pad bytes `$C204`/`$C205` back after its calls, as after a host menu).
- The test runs on each cartridge's `first-dungeon` (US and Brazilian).
- The whole run is made in Original and in Enhanced. In Enhanced the
  interface's text box is empty 60 frames after each item lands.
- The bank register matches its shadow, and the recording plays to its end.

A seeded lockstep run with both options passes on the patched image.

## What a seed does not change

**ROM static.** A seed writes only the bytes the catalog names: item and type
bytes of chest records, the reward byte of fight records, gift and search
operands, shop items and prices, the join operands and party-size reads
above, and the placeholder's name (every changed byte of several seeds was
checked against that list before the joins were added). Random encounters are chosen from the map region
or the dungeon floor and an area byte (`$C2E5`, written only when an area
loads, `01:75E8` and `01:7792`), never from items or story progress. A seed
leaves them as they are; it only lets the party reach some places earlier.

**Maintainer decision (design 5.5).** The Brazilian cartridge has the same
code (one operand differs), items, shops, encounter tables and maps as the US
one. A seed builds a catalog from each cartridge of the session and patches
both with the same placement, and refuses to start if the two catalogues
differ.

## Known gaps

- **Unknown.** A chest whose item the player declines at the full-inventory
  swap is lost, as in the original. With a key item that would end the seed.
  Deferred by the maintainer (2026-12-04).
