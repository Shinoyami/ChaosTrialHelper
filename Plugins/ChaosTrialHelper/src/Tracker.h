// Turns "which offer is on screen" and "which card was chosen" into picks. A click (or the card
// the game highlights, for controllers) only selects; the pick counts once the panel is gone,
// also when no choice was seen. Pure logic.
#pragma once
#include "Run.h"
#include <cstdint>

namespace chaos {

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
