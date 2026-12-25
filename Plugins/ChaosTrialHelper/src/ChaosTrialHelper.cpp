// Chaos Trial Helper: marks the safest modifier in the Trial of Chaos offer.
//
// A worker thread reads the game UI and publishes what it saw; DrawUI only follows clicks,
// scores the offer and draws. The plugin never sends input to the game.
#include "../../../POEFixer/plugin_sdk/PluginSDK.h"
#include "../../../POEFixer/plugin_sdk/PluginInfoWindow.h"
#include "../../../POEFixer/plugin_sdk/PluginUi.h"
#include "Detector.h"
#include "Settings.h"
#include "Tracker.h"
#include <imgui.h>
#include <Windows.h>
#include <atomic>
#include <cstdio>
#include <fstream>
#include <mutex>
#include <thread>

namespace chaos {
namespace {

std::string Lower(std::string s) {
    for (char& c : s) if (c >= 'A' && c <= 'Z') c = static_cast<char>(c + 32);
    return s;
}

class SdkPort final : public UiPort {
public:
    explicit SdkPort(const PluginSDK::Context* c) : m_ctx(c) {}
    uintptr_t Root() override { return m_ctx->Ui.GetGameUiRoot(); }
    UiNode Read(uintptr_t el) override {
        const PluginSDK::UiElement e = m_ctx->Ui.Read(el);
        return {e.ParentAddress, e.UnscaledWidth, e.UnscaledHeight, e.IsVisible, e.Valid};
    }
    std::vector<uintptr_t> Children(uintptr_t el) override { return m_ctx->Ui.GetChildren(el); }
    std::string Text(uintptr_t el) override {
        std::string s = m_ctx->Ui.GetText(el);
        return s.empty() ? m_ctx->Ui.GetStringId(el) : s;
    }
    bool ScreenRect(uintptr_t el, Rect& r) override { return m_ctx->Ui.ComputeScreenRect(el, r.x, r.y, r.w, r.h); }
    bool ReadMemory(uintptr_t a, void* out, size_t n) override { return m_ctx->Memory.Read(a, out, n); }

private:
    const PluginSDK::Context* m_ctx;
};

// The mouse in the game window's client area, the space of the UI rectangles.
bool GameCursor(HWND game, float& x, float& y) {
    POINT p{};
    if (!::GetCursorPos(&p)) return false;
    if (game && !::ScreenToClient(game, &p)) return false;
    x = static_cast<float>(p.x);
    y = static_cast<float>(p.y);
    return true;
}

ImU32 CostColor(float cost, float alpha = 1.0f) {
    const ImVec4 c = cost < 25 ? ImVec4(0.45f, 0.85f, 0.45f, alpha) : cost < 50 ? ImVec4(0.95f, 0.85f, 0.30f, alpha)
                   : cost < kRiskyCost ? ImVec4(1.0f, 0.60f, 0.20f, alpha) : ImVec4(1.0f, 0.30f, 0.28f, alpha);
    return ImGui::ColorConvertFloat4ToU32(c);
}

std::string CardTitle(const Choice& c, const Verdict& v) {
    std::string s = kMods[c.mod].name;
    if (kMods[c.mod].wager != Wager::None || kMods[c.mod].ranks == 1) return s;
    return s + "  " + (v.fromRank > 0 ? std::string(Roman(v.fromRank)) + " > " + Roman(v.toRank) : std::string(Roman(v.toRank)));
}

}  // namespace

class ChaosTrialHelper final : public PluginSDK::Plugin {
public:
    const char* GetName() const override { return "Chaos Trial Helper"; }
    bool WantsOverlay() const override { return true; }

    void OnEnable(bool) override {
        BindImGui();
        m_settings.Load(DirectoryPath());
        m_run.state = LoadRun(DirectoryPath());
        if (!HostCompatible() || m_running.exchange(true)) return;
        m_worker = std::thread([this] { Work(); });
    }
    void OnDisable() override {
        if (m_running.exchange(false) && m_worker.joinable()) m_worker.join();
        WantInput(false);
        SaveSettings();
        SaveRun(DirectoryPath(), m_run.state);
    }
    void SaveSettings() override { m_settings.Save(DirectoryPath()); }

    void DrawUI() override {
        if (!BindImGui()) return;
        const View view = [&] { std::lock_guard<std::mutex> lk(m_mutex); return m_view; }();
        const bool front = ctx()->Game.IsForeground();

        const bool key = front && m_settings.toggleVk && (::GetAsyncKeyState(m_settings.toggleVk) & 0x8000);
        if (key && !m_keyDown) { m_settings.showRunWindow = !m_settings.showRunWindow; SaveSettings(); }
        m_keyDown = key;

        float cx = -1, cy = -1;
        const bool cursor = front && GameCursor(ctx()->Game.GetGameWindow(), cx, cy);
        FollowRun(view, cursor, cx, cy);

        Advice advice;
        const bool known = view.offer.Known();
        if (known) advice = Advise(view.offer.Choices(), m_run.state.view, EffectiveBuild(view), m_settings.weights, m_settings.lootWeight);
        if (view.inGame && m_settings.showHighlight) DrawOffer(view.offer, advice, known);
        DrawRunWindow(view, advice, known, cursor, cx, cy);
    }

    void DrawSettings() override {
        if (!BindImGui()) return;
        using namespace PluginUi;
        bool changed = false;

        BeginCard("##display");
        Heading(nullptr, "Display");
        changed |= Check("Mark the offered modifiers", "hl", &m_settings.showHighlight, "Frames the safest card and labels the others.");
        changed |= Check("Show why", "why", &m_settings.showReasons, "The reasons under the safest card.");
        changed |= Check("Show danger numbers", "num", &m_settings.showScores, "What each card adds to the run. Lower is safer.");
        changed |= Check("Show the run window", "win", &m_settings.showRunWindow, "Your active modifiers and ranks. Shown in the trial, or while a run is recorded.");
        {
            const LabelColumn col({"Frame thickness", "Best pick colour", "Run window hotkey"});
            changed |= SliderFloatRow(col, "Frame thickness", "##thick", &m_settings.thickness, 1.0f, 12.0f, "%.0f");
            col.RowNoWidth("Best pick colour");
            changed |= Swatch("##color", m_settings.bestColor);
            col.Row("Run window hotkey");
            changed |= HotkeyCapture("##key", &m_settings.toggleVk, "Shows or hides the run window.");
        }
        EndCard();

        BeginCard("##build");
        Heading(nullptr, "Your build", "Modifiers your build ignores become cheap, and the ones that hurt it expensive.");
        Build& b = m_settings.build;
        const View seen = [&] { std::lock_guard<std::mutex> lk(m_mutex); return m_view; }();
        const Build now = EffectiveBuild(seen);
        const Defences& def = now.defences;
        if (def.Known())
            ImGui::TextWrapped("Read from your character:  Armour %d   Evasion %d   Energy Shield %d   Life %d%s", def.armour, def.evasion,
                               def.energyShield, def.life, def.ChaosInoculation() ? "   (Chaos Inoculation)" : "");
        else Hint("Your armour, evasion, Energy Shield and life are read automatically once you are in the game.");
        changed |= Check("Damage uses projectiles", "proj", &b.projectiles, "Off: Random Projectiles is nearly free.");
        changed |= Check("Melee", "melee", &b.melee, "Without projectiles, Lessened Reach is mild. Vaal Omnitect is worse.");
        changed |= Check("Mostly physical damage", "phys", &b.physical, "Resistant Monsters is nearly free.");
        changed |= Check("Relies on stuns or slows", "stun", &b.stunOrSlow, "Unstoppable Monsters hurts more.");
        changed |= Check("Elemental resistances capped with some to spare", "res", &b.cappedRes, "Turrets, runes and elemental modifiers are milder.");
        changed |= Check("Kills bosses in seconds", "boss", &b.killsBossesFast, "Enraged Bosses is milder.");
        EndCard();

        BeginCard("##run");
        Heading(nullptr, "Run");
        changed |= Check("Record my picks", "track", &m_settings.trackPicks, "The card you clicked last counts when the panel closes.\nOff: set the ranks yourself in the run window.");
        changed |= Check("New run when I return to town or hideout", "town", &m_settings.resetInTown, "Undo in the run window brings the old run back.");
        {
            const LabelColumn col({"Loot matters"});
            changed |= SliderFloatRow(col, "Loot matters", "##loot", &m_settings.lootWeight, 0.0f, 20.0f, "%.0f",
                                      "How much losing your pending rewards counts against Wager of Rarity.\n0 = only the easiest run matters.");
        }
        EndCard();

        BeginCard("##weights");
        Heading(nullptr, "Weights", "How dangerous each modifier is at each rank: 0 is harmless, 100 means avoid.\nThe preset is ready to use. Your defences and build are applied on top.");
        ImGui::SetNextItemWidth(ImGui::GetFontSize() * 14.0f);
        ImGui::InputTextWithHint("##filter", "Search", m_filter, sizeof(m_filter));
        ImGui::SameLine();
        const Weights preset = DefaultWeights();
        ImGui::BeginDisabled(m_settings.weights == preset);
        if (SubtleButton("Reset to preset")) ImGui::OpenPopup("##resetweights");
        ImGui::EndDisabled();
        if (ConfirmPopup("##resetweights", "Set every weight back to the recommended preset?")) { m_settings.weights = preset; changed = true; }
        if (ImGui::BeginTable("##w", 1 + kMaxRanks, ImGuiTableFlags_RowBg | ImGuiTableFlags_SizingFixedFit)) {
            ImGui::TableSetupColumn("Modifier");
            for (int r = 1; r <= kMaxRanks; ++r) ImGui::TableSetupColumn(Roman(r), ImGuiTableColumnFlags_WidthFixed, ImGui::GetFontSize() * 4.0f);
            ImGui::TableHeadersRow();
            const std::string filter = Lower(m_filter);
            for (int i = 0; i < kModCount; ++i) {
                if (!filter.empty() && Lower(kMods[i].name).find(filter) == std::string::npos) continue;
                const bool wager = kMods[i].wager != Wager::None;
                ImGui::PushID(i);
                ImGui::TableNextRow();
                ImGui::TableNextColumn();
                ImGui::AlignTextToFramePadding();
                ImGui::TextUnformatted(kMods[i].name);
                if (ImGui::IsItemHovered()) {
                    std::string tip = "Added to what the wager does to the modifiers you already have.";
                    if (!wager) {
                        tip = "For your character now:";
                        for (int r = 1; r <= kMods[i].ranks; ++r) tip += " " + std::to_string(static_cast<int>(Danger(i, r, now, m_settings.weights) + 0.5f));
                    }
                    ImGui::SetTooltip("%s", tip.c_str());
                }
                for (int r = 0; r < kMods[i].ranks; ++r) {
                    ImGui::TableNextColumn();
                    ImGui::PushID(r);
                    ImGui::SetNextItemWidth(-1.0f);
                    float& w = m_settings.weights[i][r];
                    ImGui::PushStyleColor(ImGuiCol_Text, CostColor(w));
                    changed |= ImGui::DragFloat("##v", &w, 0.5f, 0.0f, 100.0f, "%.0f", ImGuiSliderFlags_AlwaysClamp);
                    ImGui::PopStyleColor();
                    ImGui::PopID();
                }
                ImGui::PopID();
            }
            ImGui::EndTable();
        }
        EndCard();

        BeginCard("##diag");
        Heading(nullptr, "Troubleshooting", "If the offer on screen is not marked, save a report while the panel is open.");
        const View view = [&] { std::lock_guard<std::mutex> lk(m_mutex); return m_view; }();
        ImGui::TextWrapped("Area: %s   Trial area: %s   UI elements: %d   Names seen: %d   Offer: %s",
                           view.areaId.empty() ? "unknown" : view.areaId.c_str(), view.inTrial ? "yes" : "no", view.nodes, view.hits,
                           view.offer.cards.empty() ? "none" : view.offer.method);
        if (SubtleButton("Save report in 5 seconds")) m_dumpAt = ::GetTickCount64() + 5000;
        Tip("Gives you time to go back to the game and open the panel.\nWrites the texts and layout of the visible game UI, chat included, to ui_report.txt in the plugin's folder.");
        ImGui::SameLine();
        ImGui::TextDisabled("%s", m_dumpAt ? "waiting..." : m_dumpDone ? "saved: ui_report.txt" : "");
        EndCard();

        if (changed) SaveSettings();
    }

private:
    struct View {
        bool inGame = false, inTrial = false, inTown = false;
        int areaLevel = 0, nodes = 0, hits = 0;
        Defences defences;
        std::string areaId;
        Offer offer;
    };

    Settings m_settings;
    RunLog m_run;
    PickTracker m_tracker;
    bool m_keyDown = false, m_mouseDown = false, m_wantInput = false, m_wasInTown = false;
    char m_filter[64] = {};

    std::mutex m_mutex;                      // guards m_view and m_heldForWorker
    View m_view;
    Ranks m_heldForWorker{};
    std::thread m_worker;
    std::atomic<bool> m_running{false};
    std::atomic<uint64_t> m_dumpAt{0};
    std::atomic<bool> m_dumpDone{false};

    bool BindImGui() {
        if (!ctx()->ImGuiContext) return false;
        ImGui::SetCurrentContext(static_cast<ImGuiContext*>(ctx()->ImGuiContext));
        return true;
    }
    void WantInput(bool want) {
        if (want == m_wantInput) return;
        m_wantInput = want;
        ctx()->Overlay.SetWantsOverlayInput(want);
    }

    // ---- worker -------------------------------------------------------------------------------
    void Work() {
        SdkPort port(ctx());
        Detector detector;
        uint64_t area = ~0ull, nextScan = 0;
        View v;
        while (m_running) {
            const uint64_t now = ::GetTickCount64();
            v.inGame = ctx()->Game.IsAttached() && ctx()->Game.IsInGame();
            if (v.inGame) {
                const uint64_t counter = ctx()->Game.GetAreaChangeCounter();
                if (counter != area) {
                    area = counter;
                    detector.Forget();
                    v.offer = {};
                    v.areaId = ctx()->Game.GetAreaId();
                    const std::string id = Lower(v.areaId);
                    v.inTrial = id.find("g3_10") != std::string::npos || id.find("ultimatum") != std::string::npos ||
                                id.find("chaos") != std::string::npos;
                    nextScan = 0;
                }
                if (!v.offer.cards.empty() && !Detector::StillVisible(port, v.offer)) {
                    v.offer = {};
                    detector.Forget();
                    nextScan = 0;
                }
                if (now >= nextScan) {
                    const PluginSDK::Snapshot s = ctx()->Game.GetSnapshot(PluginSDK::EntityType::Player);
                    v.areaLevel = s.CurrentAreaLevel;
                    v.inTown = s.IsTown || s.IsHideout;
                    ReadDefences(s, v.defences);
                    if (v.inTown && !v.inTrial) {
                        v.offer = {};
                    } else {
                        Ranks held;
                        { std::lock_guard<std::mutex> lk(m_mutex); held = m_heldForWorker; }
                        float cx = -1, cy = -1;
                        GameCursor(ctx()->Game.GetGameWindow(), cx, cy);
                        Offer seen = detector.Scan(port, held, v.inTrial, cx, cy);
                        // One unlucky read must not look like the panel closing: StillVisible decides that.
                        if (!seen.cards.empty() || v.offer.cards.empty()) v.offer = std::move(seen);
                        v.nodes = static_cast<int>(detector.NodeCount());
                        v.hits = static_cast<int>(detector.HitCount());
                    }
                    // The area id is a guess outside the campaign trial, so other areas are looked at too, rarely.
                    const uint64_t took = ::GetTickCount64() - now;
                    nextScan = now + took * 4 + (v.inTown ? 3000 : v.inTrial || !v.offer.cards.empty() ? 350 : 1500);
                }
                const uint64_t due = m_dumpAt;
                if (due && now >= due) { WriteReport(port, v); m_dumpAt = 0; m_dumpDone = true; }
            }
            { std::lock_guard<std::mutex> lk(m_mutex); m_view = v; }
            ::Sleep(v.inGame ? 60 : 300);
        }
    }

    // Armour and evasion are stats; their keys move with game patches (Stats.dat row + 1, the same
    // ones SekhemaHelper uses, PoE2 1.0.1). Life and Energy Shield come from the host itself.
    void ReadDefences(const PluginSDK::Snapshot& s, Defences& out) {
        static constexpr int kArmour = 236, kEvasion = 277;
        if (!s.Vitals.IsValid || s.Vitals.MaxHP <= 0) return;       // keep the last good reading
        Defences d;
        d.life = s.Vitals.MaxHP;
        d.energyShield = s.Vitals.MaxES;
        if (const uintptr_t stats = ctx()->Entities.GetPlayer().Components.Stats)
            for (const auto& e : ctx()->Components.EnumerateStats(stats)) {
                if (e.Key == kArmour) d.armour += e.Value;
                if (e.Key == kEvasion) d.evasion += e.Value;
            }
        d.armour = (std::max)(0, d.armour);
        d.evasion = (std::max)(0, d.evasion);
        out = d;
    }

    void WriteReport(SdkPort& port, const View& v) {
        std::ofstream out(DirectoryPath() / "ui_report.txt");
        if (!out) return;
        out << "area " << v.areaId << " level " << v.areaLevel << " trial " << v.inTrial << " offer "
            << (v.offer.cards.empty() ? "none" : v.offer.method) << "\n";
        for (const OfferCard& c : v.offer.cards)
            out << "  card " << (c.choice.mod < 0 ? "?" : kMods[c.choice.mod].key) << " rank " << c.choice.rank << "\n";
        struct Item { uintptr_t el; int depth; std::string path; };
        std::vector<Item> stack{{port.Root(), 0, "root"}};
        for (int n = 0; !stack.empty() && n < Detector::kMaxNodes; ++n) {
            const Item it = stack.back();
            stack.pop_back();
            const UiNode node = port.Read(it.el);
            if (it.depth && (!node.valid || !node.visible)) continue;
            Rect r;
            port.ScreenRect(it.el, r);
            std::string text = port.Text(it.el);
            for (char& c : text) if (c == '\n' || c == '\r') c = ' ';
            out << it.path << "  [" << static_cast<int>(r.x) << "," << static_cast<int>(r.y) << " " << static_cast<int>(r.w) << "x"
                << static_cast<int>(r.h) << "] " << ctx()->Ui.GetControlName(it.el);
            if (!text.empty()) out << "  \"" << text.substr(0, 300) << "\"";
            out << "\n";
            if (it.depth >= Detector::kMaxDepth) continue;
            const auto kids = port.Children(it.el);
            for (size_t i = kids.size(); i-- > 0;)
                if (kids[i]) stack.push_back({kids[i], it.depth + 1, it.path + "." + std::to_string(i)});
        }
    }

    // ---- run ----------------------------------------------------------------------------------
    Build EffectiveBuild(const View& v) const {
        Build b = m_settings.build;
        b.defences = v.defences;
        return b;
    }

    void FollowRun(const View& v, bool cursor, float cx, float cy) {
        bool changed = false;
        if (v.inGame) {
            if (v.inTown && !m_wasInTown && m_settings.resetInTown && !v.inTrial && !m_run.state.Empty()) {
                m_run.Reset();
                m_tracker.Forget();
                changed = true;
            }
            m_wasInTown = v.inTown;
            if (v.areaLevel > 0 && (v.inTrial || !v.offer.cards.empty()))
                m_run.state.view.length = v.areaLevel < 60 ? 4 : v.areaLevel < 75 ? 7 : 10;
        }
        const bool down = (::GetAsyncKeyState(VK_LBUTTON) & 0x8000) != 0;
        if (m_settings.trackPicks) {
            changed |= m_tracker.Update(static_cast<int64_t>(::GetTickCount64()), v.inGame,
                                        v.offer.Known() ? v.offer.Choices() : std::vector<Choice>{}, m_run);
            if (down && !m_mouseDown && cursor && !m_wantInput)
                for (size_t i = 0; i < v.offer.cards.size(); ++i)
                    if (v.offer.cards[i].rect.Contains(cx, cy)) m_tracker.Click(static_cast<int>(i));
        } else {
            m_tracker.Forget();
        }
        m_mouseDown = down;
        if (changed) SaveRun(DirectoryPath(), m_run.state);
        std::lock_guard<std::mutex> lk(m_mutex);
        m_heldForWorker = m_run.state.view.held;
    }

    // ---- drawing ------------------------------------------------------------------------------
    void DrawOffer(const Offer& offer, const Advice& advice, bool known) {
        if (offer.cards.empty()) return;
        ImDrawList* dl = ImGui::GetForegroundDrawList();
        const float font = ImGui::GetFontSize();
        const ImVec2 screen = ImGui::GetIO().DisplaySize;

        auto box = [&](float centerX, float y, const std::vector<std::pair<std::string, ImU32>>& lines, bool above) {
            float w = 0;
            for (const auto& [text, color] : lines) w = (std::max)(w, ImGui::CalcTextSize(text.c_str()).x);
            const float pad = font * 0.4f, line = font * 1.2f;
            const float h = line * lines.size() + pad * 2;
            float x = Clamp(centerX - w / 2 - pad, 0.0f, (std::max)(0.0f, screen.x - w - pad * 2));
            if (above) y -= h;
            y = Clamp(y, 0.0f, (std::max)(0.0f, screen.y - h));
            dl->AddRectFilled(ImVec2(x, y), ImVec2(x + w + pad * 2, y + h), IM_COL32(8, 8, 12, 225), 4.0f);
            for (size_t i = 0; i < lines.size(); ++i)
                dl->AddText(ImVec2(x + pad, y + pad + line * i), lines[i].second, lines[i].first.c_str());
        };

        if (!known) {                        // read by hovering: some cards are still unnamed
            for (const OfferCard& c : offer.cards)
                if (c.choice.mod < 0) box(c.rect.x + c.rect.w / 2, c.rect.y - 4, {{"Hover to read", IM_COL32(230, 230, 230, 255)}}, true);
            return;
        }
        const ImU32 white = IM_COL32(230, 230, 230, 255);
        for (int i = 0; i < static_cast<int>(offer.cards.size()); ++i) {
            const OfferCard& c = offer.cards[i];
            const Verdict& v = advice.verdicts[i];
            const bool best = i == advice.best;
            const ImVec2 a(c.rect.x, c.rect.y), z(c.rect.x + c.rect.w, c.rect.y + c.rect.h);
            const ImU32 color = !best ? CostColor(v.cost, 0.75f) : advice.allRisky ? CostColor(100.0f)
                : ImGui::ColorConvertFloat4ToU32(ImVec4(m_settings.bestColor[0], m_settings.bestColor[1], m_settings.bestColor[2], m_settings.bestColor[3]));
            dl->AddRect(a, z, color, 6.0f, best ? m_settings.thickness : 1.5f);

            char score[32] = "";
            if (m_settings.showScores) std::snprintf(score, sizeof(score), "+%.0f", v.cost);
            const std::string head = std::string(best ? (advice.allRisky ? "LEAST BAD " : "PICK ") : "") + score;
            if (!head.empty()) box((a.x + z.x) / 2, a.y - 4, {{head, color}}, true);
            if (best && m_settings.showReasons) {
                std::vector<std::pair<std::string, ImU32>> lines{{CardTitle(c.choice, v), color}};
                for (size_t r = 0; r < v.reasons.size() && r < 3; ++r) lines.push_back({v.reasons[r], white});
                if (advice.allRisky) lines.push_back({"All three are dangerous: consider leaving with your loot", CostColor(100.0f)});
                box((a.x + z.x) / 2, z.y + 4, lines, false);
            }
        }
    }

    void DrawRunWindow(const View& view, const Advice& advice, bool known, bool cursor, float cx, float cy) {
        const bool relevant = view.inTrial || !view.offer.cards.empty() || !m_run.state.Empty();
        if (!m_settings.showRunWindow || !relevant) { WantInput(false); return; }
        bool wantInput = false, changed = false;
        PluginSDK::InfoWindowOptions o;
        o.id = "run";
        o.title = "Trial of Chaos";
        o.flags = ImGuiWindowFlags_AlwaysAutoResize;
        o.defaultPos = ImVec2(40, 260);
        ImGui::SetNextWindowBgAlpha(0.85f);
        {
            PluginSDK::InfoWindow window(ctx()->Overlay, o, &m_settings.showRunWindow);
            if (window.Began() && !window.Detached() && cursor) {
                const ImVec2 p = ImGui::GetWindowPos(), s = ImGui::GetWindowSize();
                wantInput = Rect{p.x, p.y, s.x, s.y}.Contains(cx, cy);
            }
            if (window) {
                RunView& run = m_run.state.view;
                ImGui::Text("Picks: %d of %d", run.picksMade, run.length);
                if (known && advice.best >= 0) {
                    ImGui::Separator();
                    for (int i = 0; i < static_cast<int>(view.offer.cards.size()); ++i) {
                        const Choice c = view.offer.cards[i].choice;
                        ImGui::PushID(i);
                        if (!m_settings.trackPicks) {
                            if (ImGui::SmallButton("I picked this")) { m_run.Pick(view.offer.Choices(), i); changed = true; }
                            ImGui::SameLine();
                        }
                        ImGui::TextColored(ImGui::ColorConvertU32ToFloat4(CostColor(advice.verdicts[i].cost)), "%s%s  +%.0f",
                                           i == advice.best ? "> " : "", CardTitle(c, advice.verdicts[i]).c_str(), advice.verdicts[i].cost);
                        if (i == m_tracker.Selected()) { ImGui::SameLine(); ImGui::TextDisabled("(selected)"); }
                        ImGui::PopID();
                    }
                }
                ImGui::Separator();
                bool any = false;
                const Build build = EffectiveBuild(view);
                for (int i = 0; i < kModCount; ++i) {
                    const int rank = run.held[i];
                    if (rank <= 0) continue;
                    any = true;
                    ImGui::PushID(100 + i);
                    if (ImGui::SmallButton("-")) { m_run.SetRank(i, rank - 1); changed = true; }
                    ImGui::SameLine();
                    ImGui::BeginDisabled(rank >= kMods[i].ranks);
                    if (ImGui::SmallButton("+")) { m_run.SetRank(i, rank + 1); changed = true; }
                    ImGui::EndDisabled();
                    ImGui::SameLine();
                    if (kMods[i].wager != Wager::None) ImGui::TextUnformatted(kMods[i].name);
                    else ImGui::TextColored(ImGui::ColorConvertU32ToFloat4(CostColor(Danger(i, rank, build, m_settings.weights))), "%s %s", kMods[i].name, Roman(rank));
                    ImGui::PopID();
                }
                if (!any) ImGui::TextDisabled("No modifiers yet");
                ImGui::SetNextItemWidth(ImGui::GetFontSize() * 11.0f);
                if (ImGui::BeginCombo("##add", "Add a modifier", ImGuiComboFlags_HeightLarge)) {
                    for (int i = 0; i < kModCount; ++i)
                        if (run.held[i] == 0 && ImGui::Selectable(kMods[i].name)) { m_run.SetRank(i, 1); changed = true; }
                    ImGui::EndCombo();
                }
                if (ImGui::IsPopupOpen("##add") || ImGui::IsAnyItemActive()) wantInput = wantInput || !window.Detached();
                ImGui::BeginDisabled(!m_run.CanUndo());
                if (ImGui::Button("Undo")) { m_run.Undo(); m_tracker.Forget(); changed = true; }
                ImGui::EndDisabled();
                ImGui::SameLine();
                if (ImGui::Button("New run")) { m_run.Reset(); m_tracker.Forget(); changed = true; }
            }
        }
        WantInput(wantInput && m_settings.showRunWindow);
        if (!m_settings.showRunWindow) SaveSettings();
        if (changed) SaveRun(DirectoryPath(), m_run.state);
    }
};

}  // namespace chaos

extern "C" PLUGIN_API PluginSDK::Plugin* CreatePlugin() { return new chaos::ChaosTrialHelper(); }
extern "C" PLUGIN_API void DestroyPlugin(PluginSDK::Plugin* plugin) { delete plugin; }

POEFIXER_PLUGIN_INFO(
    "ChaosTrialHelper",
    "Chaos Trial Helper",
    "0.2.0",
    "Community plugin",
    "Marks the safest modifier in the Trial of Chaos offer, counting the ranks you already have, your build and bad combinations.")
