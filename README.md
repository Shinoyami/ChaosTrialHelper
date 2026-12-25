# Chaos Trial Helper

A POE2Fixer plugin (SDK v6, POE2Fixer 366+) for the Trial of Chaos. When three modifiers are
offered it frames the one that keeps the run easiest and says why. It only reads and draws; it
never clicks or presses anything.

## Install and update

1. In POEFixer open **Plugins > Plugin Manager > Add from GitHub**.
2. Paste `https://github.com/Shinoyami/ChaosTrialHelper`.
3. Enable **Chaos Trial Helper** and set **Your build** in its settings.

New versions then show up in the Plugin Manager. To install by hand, close POEFixer and extract `ChaosTrialHelper.zip` from
[Releases](https://github.com/Shinoyami/ChaosTrialHelper/releases/latest) into the POEFixer folder.

Third-party tools can break the game's terms of use. Use at your own risk.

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

The run window shows only inside the trial, not at the temple entrance. A pick counts when the offer
closes. Which card it was comes from your click, from the card the game highlights (controller), or
from the next offer; if none of them tells, the window asks. *Last pick* corrects a wrong guess. A
repeated modifier raises its rank in the list. The total starts at 4, 7 or 10 rounds by area level and
grows to 20 and 30 when you continue.

Leaving and coming back to the same trial keeps the run; a new trial starts a new one.
`config/run_log.txt` records offers and picks, to find out why one was missed.

## If the offer is not marked

The game's layout for this panel is undocumented, so the plugin looks for it in three ways (text,
game data, hovering each card). If none works: settings > Troubleshooting > *Save report in 5
seconds*, then open the panel. `ui_report.txt` contains all visible game text, chat included.

## Build

Visual Studio 2022+ with C++: open `ChaosTrialHelper.sln`, Release | x64. Use a short folder path
(Windows' 260-character limit). `tests/tests.cpp` covers the logic, `tests/preview.cpp` runs the
DLL on a made-up host.
