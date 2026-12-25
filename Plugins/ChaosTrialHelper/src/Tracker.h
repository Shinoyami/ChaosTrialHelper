// Turns "which offer is on screen" and "which card was chosen" into picks. A click (or the card
// the game highlights, for controllers) only selects; the pick counts once the panel is gone,
// also when no choice was seen. Pure logic.
#pragma once
#include "Run.h"
#include <cstdint>

namespace chaos {

// The game can leave the cards in its UI after the choice was made. Walking well away from where an
// offer opened means it is over, whatever the UI still says, until it is gone or another one opens.
class OfferGate {
public:
    static constexpr float kAway = 60.0f;    // grid units, about half a screen

    // `seen`: the offer found on screen, or empty. True while it is really open.
    bool Open(const std::vector<Choice>& seen, bool hasPlayer, float x, float y) {
        if (seen.empty()) { m_offer.clear(); return false; }
        if (!SameOffer(seen, m_offer)) { m_offer = seen; m_over = false; m_hasStart = false; }
        if (hasPlayer && !m_hasStart) { m_x = x; m_y = y; m_hasStart = true; }
        if (hasPlayer && (x - m_x) * (x - m_x) + (y - m_y) * (y - m_y) > kAway * kAway) m_over = true;
        return !m_over;
    }

private:
    std::vector<Choice> m_offer;
    float m_x = 0, m_y = 0;
    bool m_hasStart = false, m_over = false;
};

class PickTracker {
public:
    static constexpr int64_t kGoneMs = 700;

    // Every frame. `offer`: the fully recognised offer on screen, or empty. `inGame` false
    // (loading, pause menu) holds everything. True when the run changed.
    bool Update(int64_t now, bool inGame, const std::vector<Choice>& offer, RunLog& run) {
        if (!inGame) { m_goneSince = 0; return false; }
        bool changed = false;
        if (offer.empty()) {
            if (m_offer.empty()) return false;
            if (m_goneSince == 0) m_goneSince = now;
            if (now - m_goneSince < kGoneMs) return false;
            changed = Commit(run, true);
            m_offer.clear();
            m_goneSince = 0;
            return changed;
        }
        m_goneSince = 0;
        if (SameOffer(offer, m_offer)) return false;
        changed = Commit(run, false);       // the next offer replaced the old one directly
        m_offer = offer;
        return run.Sync(offer) || changed;
    }

    void Click(int card) { if (card >= 0 && card < static_cast<int>(m_offer.size())) m_selected = card; }
    void Focus(int card) { if (card >= 0 && card < static_cast<int>(m_offer.size())) m_focus = card; }
    bool Clicked() const { return m_selected >= 0; }
    int Selected() const { return m_selected >= 0 ? m_selected : m_focus; }
    void Forget() { m_offer.clear(); m_selected = m_focus = -1; m_goneSince = 0; }

private:
    bool Commit(RunLog& run, bool closed) {
        const int card = closed ? Selected() : m_selected;
        m_selected = m_focus = -1;
        if (m_offer.empty() || (card < 0 && !closed)) return false;
        run.Pick(m_offer, card);
        return true;
    }
    std::vector<Choice> m_offer;
    int m_selected = -1;             // clicked
    int m_focus = -1;                // highlighted by the game
    int64_t m_goneSince = 0;
};

}  // namespace chaos
