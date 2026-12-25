# Chaos Trial Helper

A POE2Fixer plugin (SDK v6, POE2Fixer 366+) for the Trial of Chaos. When three modifiers are
offered it frames the one that keeps the run easiest and says why. It only reads and draws; it
never clicks or presses anything.

## Install

Download the zip from the repository's Releases page, extract it into the `Plugins` folder next to the POE2Fixer executable and
enable it in the Plugins tab. Set **Your build** in its settings.

## How a card is scored (lower is safer)

- what the pick **adds**: danger at the new rank minus danger at the rank you already have;
- plus a share of the new rank's danger, because high ranks compound;
- plus how badly the next rank would hurt, scaled by the rounds left;
- plus bad pairs with your active modifiers (Stalking Shade with Petrification Statues, ...).

So it stacks mild modifiers (Resistant, Prismatic) and keeps away from ones that turn deadly.
Wagers are scored from the modifiers you hold.

**Weights** in the settings lists the danger of every modifier at every rank (0 harmless, 100 avoid).
The preset is ready to use; *Reset to preset* brings it back.

Your armour, evasion, Energy Shield and life are read live and applied on top: Damaged Defences
weighs more the more you rely on them, Chaos Inoculation ignores Chaotic and Toxic Monsters, evasion
softens hit-based modifiers and armour softens physical hazards. Resistances are not read; tick the
box under **Your build** if yours are capped.

Preset: Sportskeeda's tier list; modifiers it leaves out are placed from Maxroll's notes
(marked `*` in `src/Catalog.h`). Ranks and names in 11 client languages: poe2db.tw.

## Your run

The card you clicked last is recorded when the panel closes. If the same offer comes back, the pick
is taken back. In the run window you can correct ranks, undo, or start a new run.

## If the offer is not marked

The game's layout for this panel is undocumented, so the plugin looks for it in three ways (text,
game data, hovering each card). If none works: settings > Troubleshooting > *Save report in 5
seconds*, then open the panel. `ui_report.txt` contains all visible game text, chat included.

## Build

Visual Studio 2022+ with C++: open `ChaosTrialHelper.sln`, Release | x64. Use a short folder path
(Windows' 260-character limit). `tests/tests.cpp` covers the logic, `tests/preview.cpp` runs the
DLL on a made-up host.
