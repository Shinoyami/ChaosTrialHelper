#include "Settings.h"
#include <nlohmann/json.hpp>
#include <fstream>

using nlohmann::json;

namespace chaos {
namespace {

json ReadFile(const std::filesystem::path& p) {
    std::ifstream in(p);
    if (!in) return json::object();
    json j = json::parse(in, nullptr, false);
    return j.is_object() ? j : json::object();
}
// Through a temporary file, so a crash while saving never leaves half a file.
void WriteFile(const std::filesystem::path& p, const json& j) {
    std::error_code ec;
    std::filesystem::create_directories(p.parent_path(), ec);
    std::filesystem::path tmp = p;
    tmp += ".tmp";
    {
        std::ofstream out(tmp);
        if (!out) return;
        out << j.dump(2);
        if (!out.good()) return;
    }
    std::filesystem::rename(tmp, p, ec);
}
void Get(const json& j, const char* k, bool& v)  { if (j.contains(k) && j[k].is_boolean()) v = j[k].get<bool>(); }
void Get(const json& j, const char* k, int& v)   { if (j.contains(k) && j[k].is_number()) v = j[k].get<int>(); }
void Get(const json& j, const char* k, float& v) { if (j.contains(k) && j[k].is_number()) v = j[k].get<float>(); }

template <class S, class F> void EachField(S& s, F&& f) {
    f("showHighlight", s.showHighlight); f("showReasons", s.showReasons); f("showScores", s.showScores);
    f("showRunWindow", s.showRunWindow); f("trackPicks", s.trackPicks);
    f("toggleVk", s.toggleVk); f("thickness", s.thickness);
    f("lootWeight", s.lootWeight);
    f("colorR", s.bestColor[0]); f("colorG", s.bestColor[1]); f("colorB", s.bestColor[2]); f("colorA", s.bestColor[3]);
    auto& b = s.build;
    f("projectiles", b.projectiles);
    f("melee", b.melee); f("physical", b.physical); f("stunOrSlow", b.stunOrSlow); f("cappedRes", b.cappedRes);
    f("killsBossesFast", b.killsBossesFast);
}

}  // namespace

void Settings::Load(const std::filesystem::path& dir) {
    const json j = ReadFile(dir / "config" / "settings.json");
    EachField(*this, [&](const char* k, auto& v) { Get(j, k, v); });
    thickness = Clamp(thickness, 1.0f, 12.0f);
    lootWeight = Clamp(lootWeight, 0.0f, 20.0f);
    if (j.contains("weights") && j["weights"].is_object())
        for (int i = 0; i < kModCount; ++i) {
            const auto it = j["weights"].find(kMods[i].key);
            if (it == j["weights"].end() || !it->is_array()) continue;
            for (int r = 0; r < kMods[i].ranks && r < static_cast<int>(it->size()); ++r)
                if ((*it)[r].is_number()) weights[i][r] = Clamp((*it)[r].get<float>(), 0.0f, 100.0f);
        }
}

void Settings::Save(const std::filesystem::path& dir) const {
    json j = json::object();
    EachField(*this, [&](const char* k, const auto& v) { j[k] = v; });
    // Only what differs from the preset, so a better preset in an update still reaches the rest.
    const Weights preset = DefaultWeights();
    j["weights"] = json::object();
    for (int i = 0; i < kModCount; ++i)
        if (weights[i] != preset[i]) j["weights"][kMods[i].key] = std::vector<float>(weights[i].begin(), weights[i].begin() + kMods[i].ranks);
    WriteFile(dir / "config" / "settings.json", j);
}

void SaveRun(const std::filesystem::path& dir, const RunState& run) {
    json held = json::object();
    for (int i = 0; i < kModCount; ++i)
        if (run.view.held[i] > 0) held[kMods[i].key] = run.view.held[i];
    WriteFile(dir / "config" / "run.json", {{"held", held}, {"picksMade", run.view.picksMade},
                                           {"length", run.view.length}, {"futureWager", run.view.futureWager}, {"instance", run.instance}});
}

RunState LoadRun(const std::filesystem::path& dir) {
    const json j = ReadFile(dir / "config" / "run.json");
    RunState r;
    Get(j, "picksMade", r.view.picksMade);
    Get(j, "length", r.view.length);
    Get(j, "futureWager", r.view.futureWager);
    if (j.contains("instance") && j["instance"].is_string()) r.instance = j["instance"].get<std::string>();
    if (j.contains("held") && j["held"].is_object())
        for (int i = 0; i < kModCount; ++i) {
            Get(j["held"], kMods[i].key, r.view.held[i]);
            r.view.held[i] = (std::max)(0, (std::min)(r.view.held[i], kMods[i].ranks));
        }
    return r;
}

}  // namespace chaos
