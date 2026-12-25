// Finds the modifier offer on screen.
//
// Nothing documents how the game lays this panel out, so no fixed path or offset is used.
// The visible UI is walked and three independent readings are tried, best first:
//   1. Text   - each card (or its label) shows its modifier's name.
//   2. Data   - an element near three equal cards holds a list of that many game-data rows,
//               and every row names an Ultimatum icon or a modifier.
//   3. Hover  - only the card under the cursor is named (tooltip): each card is learned once.
// All access goes through UiPort, so the tests run it on made-up trees.
#pragma once
#include "Engine.h"
#include "Matcher.h"
#include <cmath>
#include <cstdint>
#include <cstring>
#include <map>
#include <set>
#include <unordered_map>
#include <unordered_set>

namespace chaos {

struct Rect {
    float x = 0, y = 0, w = 0, h = 0;
    bool Contains(float px, float py) const { return px >= x && py >= y && px < x + w && py < y + h; }
};

struct UiNode {
    uintptr_t parent = 0;
    float w = 0, h = 0;              // unscaled size
    bool visible = false;
    bool valid = false;
    uint32_t flags = 0;
    float scale = 1;
};

struct UiPort {
    virtual ~UiPort() = default;
    virtual uintptr_t Root() = 0;
    virtual UiNode Read(uintptr_t el) = 0;
    virtual std::vector<uintptr_t> Children(uintptr_t el) = 0;
    virtual std::string Text(uintptr_t el) = 0;
    virtual bool ScreenRect(uintptr_t el, Rect& out) = 0;
    virtual bool ReadMemory(uintptr_t addr, void* out, size_t size) = 0;
};

struct OfferCard {
    Choice choice;                   // mod -1: not recognised yet
    uintptr_t element = 0;
    Rect rect;
};
struct Offer {
    std::vector<OfferCard> cards;
    const char* method = "";
    bool Known() const {
        for (const OfferCard& c : cards) if (c.choice.mod < 0) return false;
        return !cards.empty();
    }
    std::vector<Choice> Choices() const {
        std::vector<Choice> v;
        for (const OfferCard& c : cards) v.push_back(c.choice);
        return v;
    }
};

// Which card the game highlights (hovered, focused with a controller, selected), without knowing
// how: the one that looks different from the others and did not look that way all along.
class FocusFinder {
public:
    using Look = std::array<uint64_t, 2>;    // visible parts; flags and sizes

    static Look LookOf(UiPort& ui, uintptr_t card) {
        Look h{1469598103934665603ull, 1469598103934665603ull};
        auto mix = [&](int c, uint64_t v) { h[c] = (h[c] ^ v) * 1099511628211ull; };
        std::vector<std::pair<uintptr_t, int>> stack{{card, 0}};
        for (int n = 0; !stack.empty() && n < 40; ++n) {
            const auto [el, depth] = stack.back();
            stack.pop_back();
            const UiNode node = ui.Read(el);
            mix(0, static_cast<uint64_t>(depth) * 2 + (node.valid && node.visible));
            mix(1, node.flags);
            mix(1, static_cast<uint64_t>(node.scale * 100.0f));
            if (depth == 0) mix(1, static_cast<uint64_t>(node.w) << 20 | static_cast<uint64_t>(node.h));
            if (!node.valid || !node.visible || depth >= 5) continue;
            for (uintptr_t kid : ui.Children(el)) if (kid) stack.push_back({kid, depth + 1});
        }
        return h;
    }

    void Reset() { m_first.clear(); m_last.clear(); m_changed.clear(); m_found = -1; }

    // One look per card, read repeatedly while the offer is open. -1: not known.
    int Update(const std::vector<Look>& now) {
        if (now.size() != m_first.size()) { Reset(); m_first = m_last = now; m_changed.assign(now.size(), {}); return -1; }
        const bool stable = now == m_last;   // half-way through a change says nothing
        m_last = now;
        if (!stable) return m_found;
        for (size_t i = 0; i < now.size(); ++i)
            for (int c = 0; c < 2; ++c) if (now[i][c] != m_first[i][c]) m_changed[i][c] = true;
        for (int c = 0; c < 2; ++c) {
            int odd = -1, moved = -1, movedCount = 0;
            for (int i = 0; i < static_cast<int>(now.size()); ++i) {
                if (now[i][c] != m_first[i][c]) { moved = i; ++movedCount; }
                bool othersEqual = now.size() >= 3, differs = true;
                uint64_t other = 0;
                bool have = false;
                for (size_t k = 0; k < now.size(); ++k) {
                    if (static_cast<int>(k) == i) continue;
                    if (now[k][c] == now[i][c]) differs = false;
                    if (have && now[k][c] != other) othersEqual = false;
                    other = now[k][c];
                    have = true;
                }
                if (differs && othersEqual && m_changed[i][c]) odd = i;
            }
            if (odd >= 0) return m_found = odd;
            if (movedCount == 1) return m_found = moved;
        }
        return m_found;
    }

private:
    std::vector<Look> m_first, m_last;
    std::vector<std::array<bool, 2>> m_changed;
    int m_found = -1;
};

// The trial itself, not the temple in front of it (G3_10_Airlock).
inline bool IsTrialArea(std::string id) {
    for (char& c : id) if (c >= 'A' && c <= 'Z') c = static_cast<char>(c + 32);
    auto has = [&](const char* s) { return id.find(s) != std::string::npos; };
    return !has("airlock") && !has("lobby") && !has("entrance") && (has("g3_10") || has("ultimatum") || has("chaos"));
}
inline bool IsTrialEntrance(std::string id) {
    for (char& c : id) if (c >= 'A' && c <= 'Z') c = static_cast<char>(c + 32);
    return id.find("airlock") != std::string::npos;
}

class Detector {
public:
    static constexpr int kMaxNodes = 8000;
    static constexpr int kMaxDepth = 26;

    // inTrial: the area is known to be the trial, so the guessier readings are allowed.
    Offer Scan(UiPort& ui, const Ranks& held, bool inTrial, float cursorX, float cursorY) {
        Walk(ui);
        if (Offer o = FromText(ui, held); o.Known()) return o;
        const auto groups = CardGroups(ui);
        if (Offer o = FromData(ui, groups, held); o.Known()) return o;
        if (inTrial) return FromHover(ui, groups, held, cursorX, cursorY);
        return {};
    }

    // Every frame: where the cards are now. False when any of them is gone, hidden or off the screen.
    static bool Follow(UiPort& ui, Offer& o, float screenW, float screenH) {
        std::vector<uintptr_t> checked;          // the cards share most of their parents
        for (OfferCard& c : o.cards) {
            uintptr_t el = c.element;
            for (int depth = 0; el && depth < kMaxDepth + 4; ++depth) {
                if (std::find(checked.begin(), checked.end(), el) != checked.end()) break;
                const UiNode n = ui.Read(el);
                if (!n.valid || !n.visible) return false;
                checked.push_back(el);
                el = n.parent;
            }
            Rect r;
            if (!ui.ScreenRect(c.element, r) || r.w < 8.0f || r.h < 8.0f) return false;
            const float x = r.x + r.w / 2, y = r.y + r.h / 2;
            if (x < 0 || y < 0 || (screenW > 0 && x > screenW) || (screenH > 0 && y > screenH)) return false;
            c.rect = r;
        }
        return !o.cards.empty();
    }

    void Forget() { m_learned.clear(); m_rows.clear(); }
    size_t NodeCount() const { return m_nodes.size(); }
    size_t HitCount() const { return m_hits.size(); }
    std::vector<Choice> Names() const {        // every modifier the last scan saw named
        std::vector<Choice> v;
        for (const Hit& h : m_hits) v.push_back({h.match.mod, h.match.rank});
        return v;
    }

private:
    struct Node { uintptr_t el; int parent; int depth; float w, h; std::vector<int> kids; };
    struct Hit { int node; Match match; std::string text; };
    using Group = std::vector<int>;

    std::vector<Node> m_nodes;
    std::vector<Hit> m_hits;
    std::unordered_map<uintptr_t, Match> m_rows;        // row address -> what it is (-1: nothing)
    std::unordered_map<uintptr_t, Match> m_learned;     // card element -> what its tooltip said

    static bool Pointer(uintptr_t p) { return p >= 0x10000000000ull && p < 0x7FF000000000ull && (p & 1) == 0; }

    void Walk(UiPort& ui) {
        m_nodes.clear();
        m_hits.clear();
        const uintptr_t root = ui.Root();
        if (!root) return;
        std::unordered_set<uintptr_t> seen{root};
        m_nodes.push_back({root, -1, 0, 0, 0, {}});
        for (size_t i = 0; i < m_nodes.size(); ++i) {
            if (m_nodes[i].depth >= kMaxDepth) continue;
            const int depth = m_nodes[i].depth + 1;
            for (uintptr_t child : ui.Children(m_nodes[i].el)) {
                if (m_nodes.size() >= kMaxNodes) return;
                if (!child || !seen.insert(child).second) continue;
                const UiNode n = ui.Read(child);
                if (!n.valid || !n.visible) continue;
                const int index = static_cast<int>(m_nodes.size());
                m_nodes.push_back({child, static_cast<int>(i), depth, n.w, n.h, {}});
                m_nodes[i].kids.push_back(index);
                std::string text = ui.Text(child);
                if (auto m = MatchText(text)) m_hits.push_back({index, *m, std::move(text)});
            }
        }
    }

    // All visible text under a node, for the cards whose name alone is ambiguous.
    std::string TextUnder(UiPort& ui, int node) {
        std::string all;
        std::vector<int> stack{node};
        for (int n = 0; !stack.empty() && n < 60; ++n) {
            const int i = stack.back();
            stack.pop_back();
            all += ui.Text(m_nodes[i].el);
            all += '\n';
            for (int k : m_nodes[i].kids) stack.push_back(k);
        }
        return StripMarkup(all);
    }

    // The bar of modifiers you already have can look like an offer: every entry held at its rank.
    static bool LooksLikeHeldBar(const Offer& o, const Ranks& held) {
        for (const OfferCard& c : o.cards)
            if (c.choice.mod < 0 || held[c.choice.mod] < c.choice.rank) return false;
        return true;
    }
    static bool Distinct(const Offer& o) {
        std::set<std::pair<int, bool>> s;
        for (const OfferCard& c : o.cards) s.insert({c.choice.mod, c.choice.upgradesAll});
        return s.size() == o.cards.size();
    }
    static bool InLine(const Offer& o) {       // one row or one column, not overlapping
        bool row = true, column = true;
        const Rect& a = o.cards[0].rect;
        for (size_t i = 1; i < o.cards.size(); ++i) {
            const Rect& r = o.cards[i].rect;
            const float tol = (std::max)(12.0f, a.h * 0.5f);
            if (std::fabs((r.y + r.h / 2) - (a.y + a.h / 2)) > tol) row = false;
            if (std::fabs((r.x + r.w / 2) - (a.x + a.w / 2)) > (std::max)(12.0f, a.w * 0.5f)) column = false;
        }
        return row != column;
    }
    bool Rects(UiPort& ui, Offer& o) const {
        for (OfferCard& c : o.cards)
            if (!ui.ScreenRect(c.element, c.rect) || c.rect.w < 8.0f || c.rect.h < 8.0f) return false;
        return true;
    }

    // ---- 1. text ------------------------------------------------------------------------------
    Offer FromText(UiPort& ui, const Ranks& held) {
        if (m_hits.size() < 2) return {};
        std::map<int, std::map<int, const Hit*>> byAncestor;    // ancestor -> child branch -> hit
        std::set<std::pair<int, int>> mixed;                    // branches naming two modifiers
        for (const Hit& h : m_hits) {
            int branch = h.node;
            for (int up = m_nodes[h.node].parent; up >= 0; branch = up, up = m_nodes[up].parent) {
                auto [it, fresh] = byAncestor[up].emplace(branch, &h);
                if (!fresh && it->second->match.mod != h.match.mod) mixed.insert({up, branch});
            }
        }
        Offer best;
        float bestScore = 0;
        for (const auto& [ancestor, branches] : byAncestor) {
            if (branches.size() < 2 || branches.size() > 4) continue;
            Offer o;
            o.method = "text";
            bool ok = true;
            for (const auto& [branch, hit] : branches) {
                if (mixed.count({ancestor, branch})) { ok = false; break; }
                OfferCard c;
                c.element = m_nodes[branch].el;
                Match m = hit->match;
                RefineFromDescription(TextUnder(ui, branch), m, c.choice.upgradesAll);
                c.choice.mod = m.mod;
                c.choice.rank = m.rank;
                o.cards.push_back(c);
            }
            if (!ok || !Distinct(o) || !Rects(ui, o) || !InLine(o) || LooksLikeHeldBar(o, held)) continue;
            const float score = o.cards[0].rect.w * o.cards[0].rect.h * (o.cards.size() == 3 ? 4.0f : 1.0f);
            if (score > bestScore) { bestScore = score; best = o; }
        }
        return best;
    }

    // ---- 2. game data -------------------------------------------------------------------------
    // Sets of 2-4 same-sized siblings: what a row of cards looks like. Threes and big ones first.
    std::vector<Group> CardGroups(UiPort& ui) {
        std::vector<Group> out;
        for (const Node& n : m_nodes) {
            if (n.kids.size() < 2 || n.kids.size() > 24) continue;
            std::map<std::pair<int, int>, Group> bySize;
            for (int k : n.kids) {
                const Node& c = m_nodes[k];
                if (c.w >= 24 && c.h >= 24 && c.w <= 900 && c.h <= 1200)
                    bySize[{static_cast<int>(std::lround(c.w)), static_cast<int>(std::lround(c.h))}].push_back(k);
            }
            for (auto& [size, g] : bySize) {
                if (g.size() < 2 || g.size() > 4) continue;
                Offer o;
                for (int k : g) { OfferCard c; c.element = m_nodes[k].el; o.cards.push_back(c); }
                if (Rects(ui, o) && InLine(o)) out.push_back(g);
            }
        }
        auto rank = [&](const Group& g) { return m_nodes[g[0]].w * m_nodes[g[0]].h * (g.size() == 3 ? 100.0f : 1.0f); };
        std::stable_sort(out.begin(), out.end(), [&](const Group& a, const Group& b) { return rank(a) > rank(b); });
        if (out.size() > 60) out.resize(60);
        return out;
    }

    static std::string WideString(UiPort& ui, uintptr_t p) {
        wchar_t buf[161] = {};
        size_t got = 160;
        while (got >= 20 && !ui.ReadMemory(p, buf, got * sizeof(wchar_t))) got /= 2;   // near a page end
        if (got < 20) return {};
        std::string s;
        for (size_t i = 0; i < got; ++i) {
            const unsigned c = static_cast<unsigned short>(buf[i]);
            if (c == 0) return s;
            if (c < 0x20 && c != '\n' && c != '\r') return {};
            if (c < 0x80) s.push_back(static_cast<char>(c));
            else if (c < 0x800) { s.push_back(static_cast<char>(0xC0 | c >> 6)); s.push_back(static_cast<char>(0x80 | (c & 63))); }
            else { s.push_back(static_cast<char>(0xE0 | c >> 12)); s.push_back(static_cast<char>(0x80 | (c >> 6 & 63))); s.push_back(static_cast<char>(0x80 | (c & 63))); }
        }
        return s;
    }

    Match IdentifyRow(UiPort& ui, uintptr_t row) {
        if (auto it = m_rows.find(row); it != m_rows.end()) return it->second;
        if (m_rows.size() > 60000) m_rows.clear();
        Match m;
        uintptr_t field[16] = {};
        if (ui.ReadMemory(row, field, sizeof(field)) || ui.ReadMemory(row, field, sizeof(field) / 2)) {
            int byIcon = -1;
            std::string all;
            std::optional<Match> byName;
            // Row columns are packed, so a pointer can start on any 4-byte step or an odd one after a bool.
            for (size_t off = 0; off + 8 <= sizeof(field); ++off) {
                uintptr_t p;
                std::memcpy(&p, reinterpret_cast<const char*>(field) + off, 8);
                if (!Pointer(p)) continue;
                const std::string s = WideString(ui, p);
                if (s.size() < 3) continue;
                if (byIcon < 0) byIcon = MatchIcon(s);
                if (!byName) byName = MatchLine(StripMarkup(s));
                all += s + "\n";
            }
            if (byName && (byIcon < 0 || byIcon == byName->mod)) m = *byName;
            else if (byIcon >= 0) m.mod = byIcon;
            bool unused = true;
            RefineFromDescription(StripMarkup(all), m, unused);
        }
        m_rows[row] = m;
        return m;
    }

    Offer FromData(UiPort& ui, const std::vector<Group>& groups, const Ranks& held) {
        static constexpr size_t kBytes = 0x1000;
        std::vector<uintptr_t> mem(kBytes / 8);
        std::unordered_map<uintptr_t, std::map<size_t, std::vector<Match>>> probed;   // element -> count -> rows
        for (const Group& g : groups) {
            int up = m_nodes[g[0]].parent;
            for (int level = 0; up >= 0 && level < 8; ++level, up = m_nodes[up].parent) {
                const uintptr_t el = m_nodes[up].el;
                auto& found = probed[el];
                if (!found.count(g.size())) {
                    std::vector<Match>& rows = found[g.size()];
                    size_t bytes = kBytes;
                    while (bytes >= 0x200 && !ui.ReadMemory(el, mem.data(), bytes)) bytes /= 2;
                    if (bytes >= 0x200) rows = RowsIn(ui, mem.data(), bytes / 8, g.size());
                }
                const std::vector<Match>& rows = found[g.size()];
                if (rows.size() != g.size()) continue;
                Offer o;
                o.method = "data";
                for (size_t i = 0; i < g.size(); ++i) {
                    OfferCard c;
                    c.element = m_nodes[g[i]].el;
                    c.choice.mod = rows[i].mod;
                    c.choice.rank = rows[i].rank;
                    o.cards.push_back(c);
                }
                if (Distinct(o) && Rects(ui, o) && !LooksLikeHeldBar(o, held)) return o;
            }
        }
        return {};
    }

    // A std::vector of exactly `count` references to modifier rows inside an element.
    std::vector<Match> RowsIn(UiPort& ui, const uintptr_t* q, size_t n, size_t count) {
        for (size_t i = 0; i + 2 < n; ++i) {
            const uintptr_t begin = q[i], end = q[i + 1], cap = q[i + 2];
            if (!Pointer(begin) || end <= begin || cap < end || cap - begin > 0x1000) continue;
            for (size_t stride : {size_t{16}, size_t{8}}) {        // row + table pointer, or the row alone
                if (end - begin != stride * count) continue;
                std::vector<uintptr_t> refs((end - begin) / 8);
                if (!ui.ReadMemory(begin, refs.data(), end - begin)) continue;
                std::vector<Match> rows;
                for (size_t k = 0; k < count; ++k) {
                    const uintptr_t row = refs[k * stride / 8];
                    if (!Pointer(row)) break;
                    const Match m = IdentifyRow(ui, row);
                    if (m.mod < 0) break;
                    rows.push_back(m);
                }
                if (rows.size() == count) return rows;
            }
        }
        return {};
    }

    // ---- 3. hover -----------------------------------------------------------------------------
    Offer FromHover(UiPort& ui, const std::vector<Group>& groups, const Ranks& held, float cx, float cy) {
        // One modifier named on screen, and the cursor on one card of three.
        const Hit* named = nullptr;
        for (const Hit& h : m_hits) {
            if (named && named->match.mod != h.match.mod) { named = nullptr; break; }
            named = &h;
        }
        for (const Group& g : groups) {
            if (g.size() != 3) continue;
            Offer o;
            o.method = "hover";
            int known = 0;
            for (int k : g) {
                OfferCard c;
                c.element = m_nodes[k].el;
                if (!ui.ScreenRect(c.element, c.rect)) break;
                if (named && c.rect.Contains(cx, cy)) {
                    Match m = named->match;
                    bool all = true;
                    RefineFromDescription(StripMarkup(named->text), m, all);
                    m_learned[c.element] = m;
                }
                if (auto it = m_learned.find(c.element); it != m_learned.end()) {
                    c.choice.mod = it->second.mod;
                    c.choice.rank = it->second.rank;
                    ++known;
                }
                o.cards.push_back(c);
            }
            if (o.cards.size() == 3 && known > 0 && !(known == 3 && (LooksLikeHeldBar(o, held) || !Distinct(o)))) return o;
        }
        return {};
    }
};

}  // namespace chaos
