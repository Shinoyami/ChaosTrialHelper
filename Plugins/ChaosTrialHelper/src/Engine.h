// Scores the offered modifiers: the lowest cost is the pick that keeps the run easiest.
//
// A modifier stays for the whole run and picking it again raises its rank, so what matters is
// what a pick ADDS to the run, not how bad its card looks alone:
//
//   cost = danger(new rank) - danger(rank you already have)      what this pick adds
//        + kSeverity * danger(new rank)                          high ranks compound
//        + kGrowth * rounds left * (next rank - new rank)        it may be forced up later
//        + synergies with what you already have
//
// So upgrading something mild (Resistant Monsters II -> III) beats collecting a new nuisance,
// while a harmless first rank that turns nasty (Blood Globules II) is held against it.
// Pure logic: no SDK calls.
#pragma once
#include "Catalog.h"
#include <algorithm>
#include <array>
#include <string>
#include <vector>

namespace chaos {

// The character's live defences.
struct Defences {
    int armour = 0, evasion = 0, energyShield = 0, life = 0;
    bool Known() const { return life > 0; }
    bool ChaosInoculation() const { return life == 1; }
    // Shares from 0 to 1. The 4000 floor keeps a few points of armour from counting as "an armour build".
    float Armour() const { return Share(armour, armour + evasion); }
    float Evasion() const { return Share(evasion, armour + evasion); }
    float Shield() const { return Share(energyShield, energyShield + life); }
private:
    static float Share(int part, int whole) { return part <= 0 ? 0.0f : static_cast<float>(part) / static_cast<float>((std::max)(whole, 4000)); }
};

struct Build {
    Defences defences;               // read from the character
    bool projectiles = true;         // damage relies on projectiles
    bool melee = false;
    bool physical = false;           // damage is mostly physical
    bool stunOrSlow = false;         // relies on stunning / slowing monsters
    bool cappedRes = false;          // elemental resistances at the cap with some to spare
    bool killsBossesFast = false;
};

using Ranks = std::array<int, kModCount>;     // rank held per modifier, 0 = not active
using Weights = std::array<std::array<float, kMaxRanks>, kModCount>;   // danger per modifier and rank

// The recommended preset: Catalog.h.
inline Weights DefaultWeights() {
    Weights w{};
    for (int i = 0; i < kModCount; ++i)
        for (int r = 0; r < kMaxRanks; ++r) w[i][r] = kMods[i].danger[r];
    return w;
}

// 4, 7 or 10 rounds by area level. Continuing adds 10 more, up to 30.
inline int BaseRounds(int areaLevel) { return areaLevel < 60 ? 4 : areaLevel < 75 ? 7 : 10; }
inline int TotalRounds(int base, int reached) {
    while (reached > base && base < 30) base = (std::min)(30, base + 10);
    return base;
}

struct RunView {
    Ranks held{};
    int picksMade = 0;
    int length = 10;                 // rounds in this trial
    bool futureWager = false;        // offers come one rank higher
    int RoundsLeft() const { return (std::max)(0, length - picksMade - 1); }
};

struct Choice {
    int mod = -1;
    int rank = 1;                    // the rank on the card
    bool upgradesAll = true;         // Wager of Chaos: "all" (true) or "2" (false)
};

struct Verdict {
    float cost = 0.0f;
    int fromRank = 0, toRank = 1;
    std::vector<std::string> reasons;
};

inline constexpr float kSeverity = 0.35f;
inline constexpr float kGrowth = 0.10f;
inline constexpr float kRiskyCost = 70.0f;    // every offer above this: consider leaving

inline float Clamp(float v, float lo, float hi) { return v < lo ? lo : v > hi ? hi : v; }

inline float Danger(int mod, int rank, const Build& b, const Weights& weights) {
    if (mod < 0 || mod >= kModCount || rank <= 0 || kMods[mod].wager != Wager::None) return 0.0f;
    const ModDef& m = kMods[mod];
    const float weight = weights[mod][(std::min)(rank, m.ranks) - 1];
    float d = weight;
    auto is = [&](const char* key) { return SameText(m.key, key); };

    const Defences& def = b.defences;
    if (def.Known()) {
        const float armour = def.Armour(), evasion = def.Evasion(), shield = def.Shield();
        const bool ci = def.ChaosInoculation();
        // Less of what you barely have costs little; an Energy Shield build loses its whole pool.
        if (is("Damaged_Defences")) d *= 0.55f + 0.55f * (std::min)(1.0f, (armour + evasion) * 0.6f + shield * 0.9f);
        if (is("Chaotic_Monsters")) d = ci ? 0.0f : d * (1.0f + 0.2f * shield);     // chaos hits Energy Shield harder
        if (is("Toxic_Monsters")) d = ci ? 1.0f : d * (1.0f - 0.2f * evasion);      // needs a hit
        if (is("Entangling_Monsters")) d *= 1.0f - 0.2f * evasion;                  // needs a hit
        if (is("Monster_Speed")) d *= 1.0f - 0.1f * evasion;
        if (is("Deadly_Monsters")) d *= 1.0f - 0.2f * evasion + 0.1f * armour;      // armour does least against big hits
        if (is("Blood_Globules") || is("Temple_Traps") || is("Impending_Doom")) d *= 1.0f - 0.2f * armour;   // physical
    }
    if (is("Random_Projectiles") && !b.projectiles) d = 2.0f;
    if (is("Lessened_Reach") && b.melee && !b.projectiles) d *= 0.4f;
    if (is("Vaal_Omnitect") && b.melee) d += 8.0f;
    if (is("Resistant_Monsters") && b.physical) d = 2.0f + rank * 0.5f;
    if (is("Unstoppable_Monsters") && b.stunOrSlow) d *= 2.5f;
    if (is("Enraged_Bosses") && b.killsBossesFast) d -= 35.0f;
    if (b.cappedRes && (is("Stormcaller_Runes") || is("Burning_Turrets") || is("Shocking_Turrets") ||
                        is("Prismatic_Monsters") || is("Reduced_Resistances"))) d *= 0.7f;
    return Clamp(d, 0.0f, 120.0f);
}

// The user set this weight to 100 themselves: never the pick while anything else is offered.
inline bool Avoided(int mod, int rank, const Weights& weights) {
    const int r = (std::max)(1, (std::min)(rank, kMods[mod].ranks)) - 1;
    return weights[mod][r] >= 100.0f && kMods[mod].danger[r] < 100.0f;
}
inline constexpr float kAvoidCost = 200.0f;

// What raising `mod` by one rank adds. 0 when it is not active or already at its last rank.
inline float UpgradeCost(int mod, int rank, const Build& b, const Weights& weights) {
    if (rank <= 0 || rank >= kMods[mod].ranks) return 0.0f;
    const float next = Danger(mod, rank + 1, b, weights);
    return (std::max)(0.0f, next - Danger(mod, rank, b, weights)) + kSeverity * next;
}

inline const char* Roman(int rank) {
    static const char* const r[] = {"-", "I", "II", "III", "IV", "V"};
    return r[rank < 0 ? 0 : rank > 5 ? 5 : rank];
}

inline Verdict ScoreWager(const Choice& c, const RunView& run, const Build& b, const Weights& weights, float lootWeight) {
    float all = 0.0f;
    int upgradable = 0;
    for (int i = 0; i < kModCount; ++i) {
        const float u = UpgradeCost(i, run.held[i], b, weights);
        if (run.held[i] > 0 && run.held[i] < kMods[i].ranks) { all += u; ++upgradable; }
    }
    const float mean = upgradable ? all / upgradable : 0.0f;
    const float left = static_cast<float>(run.RoundsLeft());
    Verdict v;
    auto upgradesTwo = [&] {
        v.cost = mean * (std::min)(2, upgradable);
        v.reasons.push_back("upgrades 2 of your modifiers at random");
    };
    switch (kMods[c.mod].wager) {
    case Wager::Present:
        v.cost = all; v.reasons.push_back("every modifier you have goes up a rank"); break;
    case Wager::Rarity:
        v.cost = lootWeight * run.picksMade;
        v.reasons.push_back(run.picksMade ? "adds no danger, but destroys your pending rewards"
                                          : "adds no danger and there is nothing to lose yet");
        break;
    case Wager::Rerolling: upgradesTwo(); break;
    case Wager::Ruin:
        v.reasons.push_back("starts you at 5 Ruin; the run fails at 7"); break;
    case Wager::Mystery:
        v.cost = 12.0f * left; v.reasons.push_back("hides every later offer, so nothing can be advised"); break;
    case Wager::Upgrades:
        v.cost = mean * left; v.reasons.push_back("every later pick also upgrades an older modifier"); break;
    case Wager::Danger: {
        int bosses = 0;                       // at rounds 4, 7 and 10, then again in every further ten
        for (int round = run.picksMade + 2; round <= run.length; ++round)
            if (const int r = round % 10; r == 4 || r == 7 || r == 0) ++bosses;
        v.cost = 35.0f * bosses; v.reasons.push_back("boss rooms offer modifiers at their highest rank"); break;
    }
    case Wager::Future:
        v.cost = 10.0f * left; v.reasons.push_back("every later offer comes one rank higher"); break;
    case Wager::Chaos:
        if (c.upgradesAll) { v.cost = all; v.reasons.push_back("every modifier you have goes up a rank"); }
        else upgradesTwo();
        break;
    default: break;
    }
    v.cost += weights[c.mod][0];
    if (Avoided(c.mod, 1, weights)) { v.cost += kAvoidCost; v.reasons.insert(v.reasons.begin(), "you set it to avoid"); }
    return v;
}

inline Verdict Score(const Choice& c, const RunView& run, const Build& b, const Weights& weights, float lootWeight = 6.0f) {
    if (c.mod < 0 || c.mod >= kModCount) return {};
    const ModDef& m = kMods[c.mod];
    if (m.wager != Wager::None) return ScoreWager(c, run, b, weights, lootWeight);

    Verdict v;
    v.fromRank = run.held[c.mod];
    // Whether the card shows the rank you have or the one you would get, a repeat goes up.
    v.toRank = (std::min)(m.ranks, (std::max)(c.rank, v.fromRank + 1));
    const float before = Danger(c.mod, v.fromRank, b, weights);
    const float after = Danger(c.mod, v.toRank, b, weights);
    v.cost = (std::max)(0.0f, after - before) + kSeverity * after;

    if (v.fromRank > 0)
        v.reasons.push_back(std::string("upgrades ") + Roman(v.fromRank) + " to " + Roman(v.toRank) +
                            (after - before <= 8.0f ? ", a small step" : ", a big step"));
    const float preset = weights[c.mod][v.toRank - 1];
    if (after >= 3.0f && after <= preset * 0.85f) v.reasons.push_back("milder for your build");
    if (after >= preset * 1.08f && preset > 0.0f) v.reasons.push_back("worse for your build");
    if (after < 3.0f) v.reasons.push_back("barely affects your build");
    else if (after >= 70.0f) v.reasons.push_back("run-ending at this rank");

    if (v.toRank < m.ranks) {
        const float step = (std::max)(0.0f, Danger(c.mod, v.toRank + 1, b, weights) - after);
        v.cost += kGrowth * step * Clamp(run.RoundsLeft() / 9.0f, 0.0f, 1.0f);
        if (step >= 18.0f && run.RoundsLeft() > 0)
            v.reasons.push_back(std::string("gets much worse at rank ") + Roman(v.toRank + 1));
    }
    for (const Synergy& s : kSynergies) {
        const bool isA = SameText(s.a, m.key);
        if (!isA && !SameText(s.b, m.key)) continue;
        const int other = ModIndex(isA ? s.b : s.a);
        if (run.held[other] <= 0) continue;
        if (Danger(other, run.held[other], b, weights) < 3.0f || after < 3.0f) continue;   // the build ignores one
        v.cost += v.fromRank > 0 ? s.extra * 0.4f : s.extra;
        v.reasons.push_back(std::string("bad with ") + kMods[other].name + ": " + s.why);
    }
    if (Avoided(c.mod, v.toRank, weights)) { v.cost += kAvoidCost; v.reasons.insert(v.reasons.begin(), "you set it to avoid"); }
    return v;
}

struct Advice {
    std::vector<Verdict> verdicts;   // same order as the offers
    int best = -1;
    bool allRisky = false;
};

inline Advice Advise(const std::vector<Choice>& offers, const RunView& run, const Build& b, const Weights& weights,
                     float lootWeight = 6.0f) {
    Advice a;
    for (const Choice& c : offers) a.verdicts.push_back(Score(c, run, b, weights, lootWeight));
    for (int i = 0; i < static_cast<int>(offers.size()); ++i)
        if (offers[i].mod >= 0 && (a.best < 0 || a.verdicts[i].cost < a.verdicts[a.best].cost)) a.best = i;
    a.allRisky = a.best >= 0 && a.verdicts[a.best].cost >= kRiskyCost;
    return a;
}

}  // namespace chaos
