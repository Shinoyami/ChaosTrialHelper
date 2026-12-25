// Core logic tests, no game needed:  cl /std:c++20 /EHsc /utf-8 /I..\src tests.cpp
#include "../src/Detector.h"
#include "../src/Tracker.h"
#include <cstdio>
using namespace chaos;
static int failed = 0;
#define CHECK(x) do { if (!(x)) { ++failed; std::printf("FAIL %d: %s\n", __LINE__, #x); } } while (0)
static int M(const char* k) { const int i = ModIndex(k); if (i < 0) { ++failed; std::printf("no mod %s\n", k); } return i; }

struct FakeUi : UiPort {
    struct El { UiNode n; std::vector<uintptr_t> kids; std::string text; Rect r; };
    std::map<uintptr_t, El> els;
    std::map<uintptr_t, std::vector<char>> mem;
    uintptr_t next = 0x20000000000ull;
    uintptr_t Add(uintptr_t parent, Rect r, std::string text = "", bool visible = true) {
        const uintptr_t a = next; next += 0x10000;
        els[a] = {{parent, r.w, r.h, visible, true}, {}, std::move(text), r};
        if (parent) els[parent].kids.push_back(a);
        return a;
    }
    uintptr_t Block(const void* p, size_t n) { const uintptr_t a = next; next += 0x10000; mem[a].assign((const char*)p, (const char*)p + n); return a; }
    uintptr_t Str(const wchar_t* s) { std::vector<wchar_t> b(200); wcscpy_s(b.data(), 200, s); return Block(b.data(), 400); }
    uintptr_t Root() override { return els.begin()->first; }
    UiNode Read(uintptr_t e) override { return els.count(e) ? els[e].n : UiNode{}; }
    std::vector<uintptr_t> Children(uintptr_t e) override { return els[e].kids; }
    std::string Text(uintptr_t e) override { return els[e].text; }
    bool ScreenRect(uintptr_t e, Rect& r) override { r = els[e].r; return true; }
    bool ReadMemory(uintptr_t a, void* out, size_t n) override {
        auto it = mem.upper_bound(a); if (it == mem.begin()) return false; --it;
        if (a + n > it->first + it->second.size()) return false;
        std::memcpy(out, it->second.data() + (a - it->first), n); return true;
    }
};
static Rect Card(int i) { return {600.0f + 220 * i, 400, 180, 180}; }

int main() {
    const Build b; const Weights bias = DefaultWeights(); RunView run;
    const int res = M("Resistant_Monsters"), shade = M("Stalking_Shade"), glob = M("Blood_Globules"), pris = M("Prismatic_Monsters");
    const int chaosM = M("Chaotic_Monsters"), doom = M("Impending_Doom"), petr = M("Petrification_Statues"), mspeed = M("Monster_Speed");
    // catalog
    for (const LocalName& n : kLocalNames) { CHECK(ModIndex(n.key) >= 0); auto m = MatchLine(n.name); CHECK(m && m->mod == ModIndex(n.key)); }
    for (const Synergy& s : kSynergies) { M(s.a); M(s.b); }
    for (const ModDef& m : kMods) for (int r = 1; r < m.ranks; ++r) CHECK(m.danger[r] >= m.danger[r - 1]);
    // names
    auto m = MatchText("[StalkingShade|Stalking Shade] III"); CHECK(m && m->mod == shade && m->rank == 3);
    m = MatchText("<white>{Sombra Perseguidora II}\nblah"); CHECK(m && m->mod == shade && m->rank == 2);
    m = MatchText("\xE0\xB9\x80\xE0\xB8\x87\xE0\xB8\xB2\xE0\xB8\xA2\xE0\xB9\x88\xE0\xB8\xAD\xE0\xB8\x87\xE0\xB8\x95\xE0\xB8\xB2\xE0\xB8\xA1 \xE0\xB8\xA3\xE0\xB8\xB0\xE0\xB8\x94\xE0\xB8\xB1\xE0\xB8\x9A 2"); CHECK(m && m->mod == shade && m->rank == 2);
    CHECK(!MatchText("Chaos Orb")); CHECK(!MatchText("Drought relief")); CHECK(MatchIcon("Art/2DArt/UIImages/InGame/Ultimatum/Icons/LaserPyramid.dds") == M("Pyramid_Beams"));
    // scoring
    run.held[res] = 2; run.picksMade = 2;
    Advice a = Advise({{res, 3}, {M("Shocking_Turrets"), 1}, {doom, 1}}, run, b, bias); CHECK(a.best == 0);          // stack the mild one
    run.held[shade] = 1;
    a = Advise({{shade, 2}, {M("Shocking_Turrets"), 1}, {pris, 1}}, run, b, bias); CHECK(a.best == 2);
    CHECK(Score({shade, 2}, run, b, bias).cost > Score({M("Shocking_Turrets"), 1}, run, b, bias).cost);               // new nuisance beats deadly upgrade
    RunView fresh; CHECK(Score({glob, 1}, fresh, b, bias).cost > Score({pris, 1}, fresh, b, bias).cost);              // same first rank, worse later
    RunView last; last.picksMade = 9; CHECK(Score({glob, 1}, last, b, bias).cost < Score({glob, 1}, fresh, b, bias).cost);
    RunView st = fresh; st.held[petr] = 1; CHECK(Score({shade, 1}, st, b, bias).cost > Score({shade, 1}, fresh, b, bias).cost + 10);
    Build ci; ci.defences.life = 1; ci.defences.energyShield = 9000; a = Advise({{chaosM, 5}, {pris, 1}, {mspeed, 1}}, fresh, ci, bias); CHECK(a.best == 0);
    a = Advise({{chaosM, 1}, {doom, 1}, {petr, 1}}, fresh, b, bias); CHECK(a.allRisky);
    CHECK(Score({res, 2}, run, b, bias).toRank == 3);     // card shows the current rank: still an upgrade
    // the preset keeps the tier list's order
    auto W = [&](const char* k, int r) { return bias[M(k)][r - 1]; };
    const float S[] = {W("Lethal_Rare_Monsters", 1), W("Shielding_Monsters", 1), W("Prismatic_Monsters", 1), W("Blood_Globules", 1), W("Stormcaller_Runes", 2)};
    const float A[] = {W("Unstoppable_Monsters", 1), W("Drought", 1), W("Resistant_Monsters", 1), W("Toxic_Monsters", 2)};
    const float B[] = {W("Burning_Turrets", 1), W("Shocking_Turrets", 1), W("Entangling_Monsters", 1), W("Toxic_Monsters", 3), W("Lessened_Reach", 1), W("Random_Projectiles", 1)};
    const float C[] = {W("Stalking_Shade", 1), W("Heart_Tethers", 1), W("Vaal_Omnitect", 1), W("Occasional_Impotence", 1), W("Stormcaller_Runes", 3), W("Pyramid_Beams", 1), W("Shielding_Monsters", 2), W("Volatile_Fiends", 1), W("Volatile_Fiends", 2), W("Drought", 2), W("Drought", 5)};
    const float D[] = {W("Stalking_Shade", 2), W("Shielding_Monsters", 3), W("Petrification_Statues", 1), W("Impending_Doom", 1), W("Pyramid_Beams", 2), W("Escalating_Damage_Taken", 1), W("Damaged_Defences", 1), W("Chaotic_Monsters", 1), W("Burning_Turrets", 2), W("Heart_Tethers", 2), W("Vaal_Omnitect", 2), W("Blood_Globules", 2), W("Blood_Mist", 1), W("Enraged_Bosses", 1), W("Volatile_Fiends", 3), W("Toxic_Monsters", 4)};
    for (float x : S) for (float y : A) CHECK(x < y);
    for (float x : A) for (float y : B) CHECK(x < y);
    for (float x : B) for (float y : C) CHECK(x < y);
    for (float x : C) for (float y : D) CHECK(x < y);
    // live defences
    const int dmg = M("Damaged_Defences"), deadly = M("Deadly_Monsters");
    Build bare, armour, evasion, shield; bare.defences = {300, 200, 0, 2500}; armour.defences = {20000, 500, 0, 2500}; evasion.defences = {500, 20000, 0, 2500}; shield.defences = {0, 3000, 8000, 1200};
    CHECK(Danger(dmg, 2, bare, bias) < Danger(dmg, 2, armour, bias) && Danger(dmg, 2, armour, bias) < Danger(dmg, 2, shield, bias));
    CHECK(Danger(deadly, 2, evasion, bias) < Danger(deadly, 2, armour, bias)); CHECK(Danger(doom, 1, armour, bias) < Danger(doom, 1, evasion, bias));
    CHECK(Danger(dmg, 2, b, bias) == bias[dmg][1]);       // defences unknown: the plain weight
    Weights mine = bias; mine[pris][0] = 100; CHECK(Advise({{pris, 1}, {doom, 1}, {petr, 1}}, fresh, b, mine).best == 2);
    CHECK(Score({M("Wager_of_Ruin"), 1}, fresh, b, bias).cost >= 100);
    // run tracking
    RunLog log; PickTracker t; const std::vector<Choice> o1{{res, 1}, {shade, 1}, {glob, 1}}, o2{{res, 2}, {pris, 1}, {doom, 1}};
    t.Update(0, true, o1, log); t.Click(0); t.Update(100, true, {}, log); CHECK(log.state.view.picksMade == 0);
    CHECK(t.Update(900, true, {}, log)); CHECK(log.state.view.held[res] == 1 && log.state.view.picksMade == 1);
    t.Update(1000, true, o1, log); CHECK(log.state.view.picksMade == 0 && log.state.view.held[res] == 0);               // closed without confirming
    t.Click(2); t.Click(0); t.Update(1100, false, {}, log); t.Update(5000, true, {}, log); CHECK(log.state.view.picksMade == 0);
    t.Update(5800, true, {}, log); CHECK(log.state.view.held[res] == 1 && log.state.view.held[glob] == 0);
    t.Update(6000, true, o2, log); t.Click(0); t.Update(7000, true, {}, log); t.Update(8000, true, {}, log); CHECK(log.state.view.held[res] == 2);
    t.Update(9000, true, {{res, 5}, {pris, 1}, {doom, 1}}, log); CHECK(log.state.view.held[res] == 4);                   // caught up from the card
    t.Update(9500, true, {}, log); CHECK(t.Update(10500, true, {}, log));                                                // closed, no click seen: counted, asked which
    CHECK(log.state.view.picksMade == 3 && log.state.Unknown() && log.state.view.held[res] == 4);
    CHECK(log.Repick(1) && log.state.view.held[pris] == 1 && log.state.view.picksMade == 3 && !log.state.Unknown());
    CHECK(log.Repick(0) && log.state.view.held[pris] == 0 && log.state.view.held[res] == 5 && log.state.view.picksMade == 3);  // corrected, still one entry
    CHECK(log.Undo() && log.state.view.picksMade == 2 && log.state.view.held[res] == 4);
    {   // the next offer or the game's own list tells which one it was
        RunLog r; r.Pick(o1, -1); CHECK(r.state.Unknown());
        CHECK(r.Sync({{shade, 2}, {pris, 1}, {doom, 1}}) && r.state.view.held[shade] == 1 && r.state.view.picksMade == 1);
        RunLog q; q.Pick(o1, -1); CHECK(!q.Seen({{doom, 1}}) && !q.Seen({{res, 1}, {glob, 1}}) && q.state.Unknown());
        CHECK(q.Seen({{glob, 1}, {doom, 1}}) && q.state.view.held[glob] == 1 && q.state.view.picksMade == 1 && !q.Seen({{res, 1}}));
        RunLog u; u.Pick(o1, 0); u.Pick({{res, 2}, {shade, 1}, {glob, 1}}, 0); int kinds = 0; for (int x : u.state.view.held) kinds += x > 0;
        CHECK(kinds == 1 && u.state.view.held[res] == 2 && u.state.view.picksMade == 2);                                  // an upgrade is the same entry
        // controller: no click at all, only the highlight
        RunLog c; PickTracker p; p.Update(0, true, o1, c); p.Focus(0); p.Focus(2); p.Update(100, true, {}, c); p.Update(900, true, {}, c);
        CHECK(c.state.view.held[glob] == 1 && c.state.view.picksMade == 1);
        p.Update(2000, true, o2, c); p.Click(1); p.Focus(0); p.Update(2100, true, {}, c); p.Update(2900, true, {}, c); CHECK(c.state.view.held[pris] == 1); // a click wins
        p.Update(3000, true, o1, c); p.Forget(); p.Update(3100, true, {}, c); p.Update(9000, true, {}, c); CHECK(c.state.view.picksMade == 2);  // walked out with the offer open
    }
    {   // rounds: 10, continue to 20, continue to 30
        RunLog r; r.Enter("A"); r.SetRounds(80, true); CHECK(r.state.view.length == 10);
        for (int i = 1; i <= 30; ++i) {
            r.SetRounds(80, true); CHECK(r.state.view.length == (i <= 10 ? 10 : i <= 20 ? 20 : 30));
            r.Pick({{i % 2 ? res : pris, 1}, {doom, 1}, {glob, 1}}, 0); r.SetRounds(80, false); CHECK(r.state.view.picksMade == i && r.state.view.length == (i <= 10 ? 10 : i <= 20 ? 20 : 30));
        }
        r.SetRounds(80, true); CHECK(r.state.view.length == 30 && BaseRounds(45) == 4 && BaseRounds(70) == 7);
        // same instance goes on, another one is a new run
        CHECK(!r.Enter("A") && r.state.view.picksMade == 30); CHECK(r.Enter("B") && r.state.Empty() && r.state.instance == "B");
        r.SetRounds(80, false); CHECK(r.state.view.length == 10);
        CHECK(r.Undo() && r.state.view.picksMade == 30 && r.state.instance == "B"); r.Reset(); CHECK(r.state.Empty() && r.state.instance == "B");
        RunView ten; ten.length = 10; RunView thirty; thirty.length = 30; const Choice wd{M("Wager_of_Danger"), 1};
        CHECK(Score(wd, thirty, b, bias).cost == 3 * Score(wd, ten, b, bias).cost && Score(wd, ten, b, bias).cost == 105);
    }
    {   // cards the game leaves on screen after the choice
        OfferGate g; CHECK(!g.Open({}, true, 0, 0) && g.Open(o1, true, 100, 100) && g.Open(o1, true, 130, 130));
        CHECK(!g.Open(o1, true, 170, 100) && !g.Open(o1, true, 100, 100));                                                // over, also when walking back past it
        CHECK(g.Open(o2, true, 100, 100) && !g.Open(o2, true, 100, 161) && !g.Open({}, true, 0, 0) && g.Open(o2, true, 100, 161));
        CHECK(g.Open(o1, false, 0, 0) && g.Open(o1, true, 500, 500) && g.Open(o1, true, 510, 500));                       // position known late
        RunLog r; PickTracker p; OfferGate w; auto frame = [&](int64_t t, float x) { p.Update(t, true, w.Open(o1, true, x, 0) ? o1 : std::vector<Choice>{}, r); };
        frame(0, 0); p.Click(1); CHECK(p.Clicked()); frame(5000, 10); CHECK(r.state.view.picksMade == 0); frame(6000, 80); frame(7000, 90);
        CHECK(r.state.view.picksMade == 1 && r.state.view.held[shade] == 1 && !p.Clicked()); frame(9000, 0); frame(12000, 0); CHECK(r.state.view.picksMade == 1);
    }
    CHECK(IsTrialArea("G3_10") && !IsTrialArea("G3_10_Airlock") && !IsTrialArea("G3_town") && IsTrialEntrance("G3_10_Airlock") && !IsTrialEntrance("G3_10"));
    {   // the highlighted card
        FakeUi ui; const auto root = ui.Add(0, {0, 0, 1920, 1080}); std::vector<uintptr_t> cards, glow;
        for (int i = 0; i < 3; ++i) { cards.push_back(ui.Add(root, Card(i))); ui.Add(cards[i], Card(i)); glow.push_back(ui.Add(cards[i], Card(i), "", i == 0)); }
        FocusFinder f; auto look = [&] { std::vector<FocusFinder::Look> l; for (auto c : cards) l.push_back(FocusFinder::LookOf(ui, c)); f.Update(l); return f.Update(l); };
        CHECK(look() == -1);                                                              // nothing moved yet: could be how it always looks
        auto move = [&](int to) { for (int i = 0; i < 3; ++i) ui.els[glow[i]].n.visible = i == to; return look(); };
        CHECK(move(1) == 1 && move(2) == 2 && move(0) == 0 && move(-1) == 0);             // focus went to the confirm button: last one stays
        f.Reset(); move(-1); ui.els[cards[2]].n.flags = 8; CHECK(look() == 2);            // only a flag differs
        ui.Add(cards[1], Card(1)); f.Reset(); CHECK(look() == -1 && look() == -1);        // a card that is simply built differently
    }
    log.Pick({{M("Wager_of_the_Present"), 1}}, 0); CHECK(log.state.view.held[res] == 5);
    // detection: text
    for (int variant = 0; variant < 2; ++variant) {
        FakeUi ui; const auto root = ui.Add(0, {0, 0, 1920, 1080}); const auto hud = ui.Add(root, {0, 0, 300, 40});
        for (int i = 0; i < 3; ++i) ui.Add(hud, {10.0f + 40 * i, 5, 32, 32}, i == 0 ? "Drought" : i == 1 ? "Blood Mist" : "Toxic Monsters");
        const auto panel = ui.Add(root, {500, 200, 900, 700}); const auto row = ui.Add(panel, {600, 400, 640, 180});
        const char* names[] = {"Stalking Shade II", "Resistant Monsters", "Impending Doom"}; std::vector<uintptr_t> cards;
        for (int i = 0; i < 3; ++i) { cards.push_back(ui.Add(row, Card(i))); ui.Add(cards.back(), {Card(i).x, 580, 100.0f + i * 20, 20}, names[i]); }
        if (variant) ui.Add(panel, {600, 700, 300, 30}, "Stalking Shade II");
        Ranks held{}; held[M("Drought")] = held[M("Blood_Mist")] = held[M("Toxic_Monsters")] = 1;
        Detector d; Offer o = d.Scan(ui, held, true, -1, -1);
        CHECK(o.Known() && o.cards.size() == 3); if (o.Known()) { CHECK(o.cards[0].choice.mod == shade && o.cards[0].choice.rank == 2 && o.cards[2].choice.mod == doom); CHECK(o.cards[0].element == cards[0]); }
        ui.els[cards[1]].r.x += 7; ui.els[cards[1]].r.y -= 3; CHECK(Detector::Follow(ui, o, 1920, 1080) && o.cards[1].rect.x == Card(1).x + 7 && o.cards[1].rect.y == Card(1).y - 3);
        ui.els[cards[2]].r.x = 5000; CHECK(!Detector::Follow(ui, o, 1920, 1080)); ui.els[cards[2]].r = Card(2); CHECK(Detector::Follow(ui, o, 1920, 1080));
        ui.els[cards[0]].n.visible = false; CHECK(!Detector::Follow(ui, o, 1920, 1080)); ui.els[cards[0]].n.visible = true;
        ui.els[panel].n.visible = false; CHECK(!Detector::Follow(ui, o, 1920, 1080));
        CHECK(d.Scan(ui, held, true, -1, -1).cards.empty());      // only the bar of held modifiers is left
    }
    // detection: data rows (packed after a bool), and hover
    {
        FakeUi ui; const auto root = ui.Add(0, {0, 0, 1920, 1080}); const auto panel = ui.Add(root, {500, 200, 900, 700}); const auto row = ui.Add(panel, {600, 400, 640, 180});
        std::vector<uintptr_t> cards; for (int i = 0; i < 3; ++i) cards.push_back(ui.Add(row, Card(i)));
        Detector d; CHECK(d.Scan(ui, {}, true, -1, -1).cards.empty());
        for (int i = 0; i < 3; ++i) {
            const auto tip = ui.Add(root, {0, 0, 300, 100}, i == 0 ? "Drought II\nMonsters..." : i == 1 ? "Blood Mist" : "Lethal Rare Monsters\n60% increased Rare Monsters");
            Offer o = d.Scan(ui, {}, true, Card(i).x + 5, 450); CHECK(o.cards.size() == 3 && o.Known() == (i == 2));
            if (i == 2) CHECK(o.cards[0].choice.rank == 2 && o.cards[2].choice.rank == 2);
            ui.els[tip].n.visible = false;
        }
        d.Forget();
        const wchar_t* icon[] = {L"Art/2DArt/UIImages/InGame/Ultimatum/Icons/LaserPyramid.dds", L"Art/2DArt/UIImages/InGame/Ultimatum/Icons/BloodFog.dds", L"Art/2DArt/UIImages/InGame/Ultimatum/Icons/LimitedFlasks.dds"};
        const wchar_t* name[] = {L"Pyramid Beams II", L"Blood Mist", L"Seca IV"}; uintptr_t refs[6] = {};
        for (int i = 0; i < 3; ++i) { char r[128] = {}; const uintptr_t s1 = ui.Str(L"SomeInternalId"), s2 = ui.Str(icon[i]), s3 = ui.Str(name[i]); std::memcpy(r, &s1, 8); std::memcpy(r + 9, &s2, 8); std::memcpy(r + 17, &s3, 8); refs[i * 2] = ui.Block(r, 128); refs[i * 2 + 1] = 0x20000000000ull; }
        const uintptr_t list = ui.Block(refs, 48); std::vector<uintptr_t> el(512); el[70] = list; el[71] = list + 48; el[72] = list + 64; ui.mem[panel].assign((char*)el.data(), (char*)el.data() + 4096);
        Offer o = d.Scan(ui, {}, false, -1, -1); CHECK(o.Known() && std::string(o.method) == "data");
        if (o.Known()) CHECK(o.cards[0].choice.rank == 2 && o.cards[1].choice.mod == M("Blood_Mist") && o.cards[2].choice.mod == M("Drought") && o.cards[2].choice.rank == 4);
    }
    std::printf(failed ? "%d failed\n" : "all passed\n", failed);
    return failed != 0;
}
