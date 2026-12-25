// Recognises a modifier from what the game shows (its name in any client language) or stores
// (its icon path). Pure logic.
#pragma once
#include "Catalog.h"
#include "LocalNames.generated.h"
#include <optional>
#include <string>
#include <string_view>
#include <unordered_map>

namespace chaos {

struct Match { int mod = -1; int rank = 1; };

// Drops the game's markup: [Key|Shown] -> Shown, [Shown] -> Shown, <tag>{text} -> text.
inline std::string StripMarkup(std::string_view in) {
    std::string out;
    for (size_t i = 0; i < in.size(); ++i) {
        const char ch = in[i];
        if (ch == '<') {
            const size_t end = in.find('>', i);
            if (end != std::string_view::npos && end - i < 48) { i = end; continue; }
        }
        if (ch == '[') {
            const size_t end = in.find(']', i);
            if (end != std::string_view::npos) {
                std::string_view body = in.substr(i + 1, end - i - 1);
                const size_t bar = body.rfind('|');
                out.append(bar == std::string_view::npos ? body : body.substr(bar + 1));
                i = end;
                continue;
            }
        }
        if (ch == '{' || ch == '}' || ch == '\r') continue;
        out.push_back(ch);
    }
    return out;
}

inline std::string Fold(std::string_view s) {
    size_t a = 0, b = s.size();
    auto space = [](char c) { return c == ' ' || c == '\t' || c == '\n'; };
    while (a < b && space(s[a])) ++a;
    while (b > a && space(s[b - 1])) --b;
    std::string out(s.substr(a, b - a));
    for (char& c : out) if (c >= 'A' && c <= 'Z') c = static_cast<char>(c + 32);
    return out;
}

// Splits a trailing rank off a folded name: "stalking shade ii" -> 2, Thai "... ระดับ 2" -> 2.
inline int TakeRank(std::string& name) {
    const size_t sp = name.rfind(' ');
    if (sp == std::string::npos) return 0;
    const std::string tail = name.substr(sp + 1);
    int rank = 0;
    static const char* const roman[] = {"i", "ii", "iii", "iv", "v"};
    for (int i = 0; i < 5; ++i) if (tail == roman[i]) rank = i + 1;
    if (tail.size() == 1 && tail[0] >= '1' && tail[0] <= '5') rank = tail[0] - '0';
    if (!rank) return 0;
    name = Fold(std::string_view(name).substr(0, sp));
    static const std::string thaiLevel = "\xE0\xB8\xA3\xE0\xB8\xB0\xE0\xB8\x94\xE0\xB8\xB1\xE0\xB8\x9A";   // ระดับ
    if (name.size() > thaiLevel.size() && name.compare(name.size() - thaiLevel.size(), thaiLevel.size(), thaiLevel) == 0)
        name = Fold(std::string_view(name).substr(0, name.size() - thaiLevel.size()));
    return rank;
}

inline std::optional<Match> MatchLine(std::string_view line) {
    static const std::unordered_map<std::string, int> names = [] {
        std::unordered_map<std::string, int> m;
        for (const LocalName& n : kLocalNames) m.emplace(Fold(n.name), ModIndex(n.key));
        return m;
    }();
    std::string name = Fold(line);
    if (name.empty() || name.size() > 160) return std::nullopt;
    auto it = names.find(name);
    int rank = 0;
    if (it == names.end()) {
        rank = TakeRank(name);
        if (!rank || (it = names.find(name)) == names.end()) return std::nullopt;
    }
    if (it->second < 0) return std::nullopt;
    const int ranks = kMods[it->second].ranks;
    return Match{it->second, rank < 1 ? 1 : rank > ranks ? ranks : rank};
}

// A label or a tooltip: the name is on one of the first lines.
inline std::optional<Match> MatchText(std::string_view raw) {
    if (raw.empty() || raw.size() > 1200) return std::nullopt;
    const std::string text = StripMarkup(raw);
    size_t pos = 0;
    for (int line = 0; line < 4 && pos <= text.size(); ++line) {
        const size_t nl = text.find('\n', pos);
        const size_t end = nl == std::string::npos ? text.size() : nl;
        if (auto m = MatchLine(std::string_view(text).substr(pos, end - pos))) return m;
        if (nl == std::string::npos) break;
        pos = nl + 1;
    }
    return std::nullopt;
}

// ".../InGame/Ultimatum/Icons/ReducedRecovery" (any extension) -> the modifier. All wagers share an icon.
inline int MatchIcon(std::string_view path) {
    const size_t dir = path.find("Ultimatum/Icons/");
    if (dir == std::string_view::npos) return -1;
    std::string_view file = path.substr(dir + 16);
    file = file.substr(0, file.find('.'));
    for (int i = 0; i < kModCount; ++i)
        if (kMods[i].icon && file == kMods[i].icon) return i;
    return -1;
}

// Two cards need their description too: Lethal Rare Monsters carries no rank in its name, and
// Wager of Chaos comes in two versions.
inline void RefineFromDescription(std::string_view text, Match& m, bool& upgradesAll) {
    if (m.mod < 0) return;
    if (SameText(kMods[m.mod].key, "Lethal_Rare_Monsters")) {
        if (text.find("100%") != std::string_view::npos) m.rank = 3;
        else if (text.find("60%") != std::string_view::npos) m.rank = 2;
    }
    if (kMods[m.mod].wager == Wager::Chaos && text.find("Upgrade 2 ") != std::string_view::npos) upgradesAll = false;
}

}  // namespace chaos
