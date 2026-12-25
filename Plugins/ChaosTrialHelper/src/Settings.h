#pragma once
#include "Run.h"
#include <filesystem>

namespace chaos {

struct Settings {
    bool showHighlight = true;
    bool showReasons = true;
    bool showScores = true;
    bool showRunWindow = true;
    bool trackPicks = true;
    bool resetInTown = true;
    int  toggleVk = 0;
    float thickness = 4.0f;
    float lootWeight = 6.0f;
    float bestColor[4] = {0.20f, 0.95f, 0.35f, 1.0f};
    Build build;
    Weights weights = DefaultWeights();

    void Load(const std::filesystem::path& dir);
    void Save(const std::filesystem::path& dir) const;
};

void SaveRun(const std::filesystem::path& dir, const RunState& run);
RunState LoadRun(const std::filesystem::path& dir);

}  // namespace chaos
