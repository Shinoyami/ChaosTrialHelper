// Turns "which offer is on screen" and "which card was clicked" into picks. The click only
// selects a card; the pick counts once the panel is gone. Pure logic.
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
            changed = Commit(run);
            m_offer.clear();
            m_goneSince = 0;
            return changed;
        }
        m_goneSince = 0;
        if (SameOffer(offer, m_offer)) return false;
        changed = Commit(run);              // the next offer replaced the old one directly
        m_offer = offer;
        return run.Sync(offer) || changed;
    }

    void Click(int card) { if (card >= 0 && card < static_cast<int>(m_offer.size())) m_selected = card; }
    int Selected() const { return m_selected; }
    void Forget() { m_offer.clear(); m_selected = -1; m_goneSince = 0; }

private:
    bool Commit(RunLog& run) {
        const int card = m_selected;
        m_selected = -1;
        if (card < 0 || m_offer.empty()) return false;
        run.Pick(m_offer, card);
        return true;
    }
    std::vector<Choice> m_offer;
    int m_selected = -1;
    int64_t m_goneSince = 0;
};

}  // namespace chaos
