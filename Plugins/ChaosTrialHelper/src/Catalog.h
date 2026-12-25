// The Trial of Chaos modifiers and how dangerous each rank is (0 harmless .. 100 ends the run).
//
// Ranks and icon names: poe2db.tw. Danger follows the Sportskeeda tier list
// (S about 5-10, A 14-24, B 30-40, C 45-60, D 70-100); modifiers that list leaves out
// (marked *) are placed from Maxroll's notes.
#pragma once
#include <cstddef>

namespace chaos {

inline constexpr int kMaxRanks = 5;

enum class Wager { None, Present, Rarity, Rerolling, Ruin, Mystery, Upgrades, Danger, Future, Chaos };

struct ModDef {
    const char* key;               // stable id (settings, run file, LocalNames)
    const char* name;              // English name
    const char* icon;              // Art/2DArt/UIImages/InGame/Ultimatum/Icons/<icon>
    int ranks;
    float danger[kMaxRanks];
    Wager wager = Wager::None;
};

inline constexpr ModDef kMods[] = {
    {"Lethal_Rare_Monsters", "Lethal Rare Monsters", "LethalRareMonsters", 3, {5, 9, 16}},
    {"Shielding_Monsters", "Shielding Monsters", "ShieldingMonsters", 5, {7, 50, 70, 76, 82}},
    {"Prismatic_Monsters", "Prismatic Monsters", "RandomChaoticTouch", 5, {8, 12, 16, 21, 27}},
    {"Blood_Globules", "Blood Globules", "BloodOrbs", 2, {8, 70}},
    {"Stormcaller_Runes", "Stormcaller Runes", "StormcallerRunes", 3, {6, 11, 52}},
    {"Unstoppable_Monsters", "Unstoppable Monsters", "UnstoppableMonsters", 3, {14, 19, 25}},
    {"Drought", "Drought", "LimitedFlasks", 5, {18, 45, 50, 55, 62}},
    {"Resistant_Monsters", "Resistant Monsters", "ResistantMonsters", 5, {15, 19, 24, 29, 35}},
    {"Toxic_Monsters", "Toxic Monsters", "ToxicMonsters", 5, {16, 22, 36, 72, 82}},
    {"Burning_Turrets", "Burning Turrets", "ProjectileTurretsFire", 3, {35, 72, 84}},
    {"Shocking_Turrets", "Shocking Turrets", "ProjectileTurretsLightning", 3, {35, 72, 84}},
    {"Entangling_Monsters", "Entangling Monsters", "EntanglingMonsters", 1, {35}},
    {"Lessened_Reach", "Lessened Reach", "LessenedReach", 5, {30, 38, 48, 58, 68}},
    {"Random_Projectiles", "Random Projectiles", "ScatteredProjectiles", 1, {38}},
    {"Stalking_Shade", "Stalking Shade", "StalkingShade", 3, {50, 85, 97}},
    {"Heart_Tethers", "Heart Tethers", "SpawnsHeart", 3, {55, 74, 86}},
    {"Vaal_Omnitect", "Vaal Omnitect", "OmnitechBoss", 3, {55, 78, 90}},
    {"Occasional_Impotence", "Occasional Impotence", "OccasionalImpotence", 1, {52}},
    {"Pyramid_Beams", "Pyramid Beams", "LaserPyramid", 2, {52, 75}},
    {"Volatile_Fiends", "Volatile Fiends", "MonstersSpawnVolatile", 5, {50, 58, 74, 84, 92}},
    {"Petrification_Statues", "Petrification Statues", "PetrificationStatues", 3, {76, 86, 95}},
    {"Impending_Doom", "Impending Doom", "ExpandingDonut", 2, {80, 92}},
    {"Escalating_Damage_Taken", "Escalating Damage Taken", "EscalatingDamageTaken", 3, {72, 80, 90}},
    {"Damaged_Defences", "Damaged Defences", "DamagedDefences", 5, {75, 82, 88, 94, 100}},
    {"Chaotic_Monsters", "Chaotic Monsters", "ChaoticTouch", 5, {70, 76, 83, 90, 96}},
    {"Enraged_Bosses", "Enraged Bosses", "OverwhelmingMonsters", 3, {78, 88, 98}},
    {"Blood_Mist", "Blood Mist", "BloodFog", 1, {80}},
    {"Reduced_Recovery", "Reduced Recovery", "ReducedRecovery", 5, {60, 75, 88, 95, 100}},        // *
    {"Time_Paradox", "Time Paradox", "BuffsExpireFaster", 3, {30, 50, 75}},                       // *
    {"Reduced_Resistances", "Reduced Resistances", "ReducedResistances", 5, {30, 45, 70, 85, 98}},// *
    {"Monster_Speed", "Monster Speed", "EscalatingMonsterSpeed", 3, {45, 58, 72}},                // *
    {"Deadly_Monsters", "Deadly Monsters", "DeadlyMonsters", 5, {35, 48, 60, 70, 80}},            // *
    {"Temple_Traps", "Temple Traps", "SiphonedCharges", 2, {30, 45}},                             // *

    // Wagers have no ranks: this is a base weight, Engine.h adds what they do to the run so far.
    {"Wager_of_the_Present", "Wager of the Present", nullptr, 1, {0}, Wager::Present},
    {"Wager_of_Rarity", "Wager of Rarity", nullptr, 1, {0}, Wager::Rarity},
    {"Wager_of_Rerolling", "Wager of Rerolling", nullptr, 1, {0}, Wager::Rerolling},
    {"Wager_of_Ruin", "Wager of Ruin", nullptr, 1, {100}, Wager::Ruin},
    {"Wager_of_Mystery", "Wager of Mystery", nullptr, 1, {0}, Wager::Mystery},
    {"Wager_of_Upgrades", "Wager of Upgrades", nullptr, 1, {0}, Wager::Upgrades},
    {"Wager_of_Danger", "Wager of Danger", nullptr, 1, {0}, Wager::Danger},
    {"Wager_of_the_Future", "Wager of the Future", nullptr, 1, {0}, Wager::Future},
    {"Wager_of_Chaos", "Wager of Chaos", nullptr, 1, {0}, Wager::Chaos},
};
inline constexpr int kModCount = static_cast<int>(sizeof(kMods) / sizeof(kMods[0]));

constexpr bool SameText(const char* a, const char* b) {
    while (*a && *a == *b) { ++a; ++b; }
    return *a == *b;
}
constexpr int ModIndex(const char* key) {
    for (int i = 0; i < kModCount; ++i)
        if (SameText(kMods[i].key, key)) return i;
    return -1;
}

// Two modifiers that are worse together than apart: extra danger while both are active.
struct Synergy { const char* a; const char* b; float extra; const char* why; };
inline constexpr Synergy kSynergies[] = {
    // Named by Maxroll / AllThingsHow.
    {"Monster_Speed", "Enraged_Bosses", 10, "bosses get faster and stronger"},
    {"Monster_Speed", "Escalating_Damage_Taken", 10, "more hits while damage taken climbs"},
    {"Enraged_Bosses", "Escalating_Damage_Taken", 12, "longer boss fights while damage taken climbs"},
    {"Stalking_Shade", "Petrification_Statues", 14, "the shade pushes you into statue gazes"},
    {"Time_Paradox", "Toxic_Monsters", 8, "bleed and poison last longer"},
    {"Time_Paradox", "Heart_Tethers", 10, "stun and extra damage taken last longer"},
    {"Time_Paradox", "Petrification_Statues", 10, "petrify lasts longer"},
    {"Vaal_Omnitect", "Impending_Doom", 12, "both cover the arena in boss fights"},
    {"Burning_Turrets", "Petrification_Statues", 10, "petrified in the line of fire"},
    {"Shocking_Turrets", "Petrification_Statues", 10, "petrified in the line of fire"},
    // Follow from the effects themselves.
    {"Burning_Turrets", "Shocking_Turrets", 8, "twice the projectiles"},
    {"Stalking_Shade", "Heart_Tethers", 12, "slowed while the shade chases you"},
    {"Pyramid_Beams", "Heart_Tethers", 8, "slowed inside the beams"},
    {"Reduced_Recovery", "Toxic_Monsters", 8, "damage over time with little recovery"},
    {"Reduced_Recovery", "Damaged_Defences", 10, "less mitigation and less recovery"},
    {"Reduced_Recovery", "Drought", 8, "fewer flasks and less recovery"},
    {"Reduced_Resistances", "Prismatic_Monsters", 8, "extra elemental damage on lower resistances"},
    {"Reduced_Resistances", "Stormcaller_Runes", 6, "lightning on lower resistances"},
    {"Reduced_Resistances", "Burning_Turrets", 6, "fire on lower resistances"},
    {"Reduced_Resistances", "Shocking_Turrets", 6, "lightning on lower resistances"},
    {"Shielding_Monsters", "Resistant_Monsters", 5, "monsters take much longer to kill"},
};

}  // namespace chaos
