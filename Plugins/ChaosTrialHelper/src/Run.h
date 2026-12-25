// The run so far: which modifiers are active at which rank. Pure logic.
#pragma once
#include "Engine.h"

namespace chaos {

struct RunState {
    RunView view;
    std::vector<Choice> lastOffer;   // the offer the last pick came from

    bool Empty() const { return view.picksMade == 0 && view.held == Ranks{}; }
};

inline bool SameOffer(const std::vector<Choice>& a, const std::vector<Choice>& b) {
    if (a.empty() || a.size() != b.size()) return false;
    for (size_t i = 0; i < a.size(); ++i)
        if (a[i].mod != b[i].mod || a[i].rank != b[i].rank) return false;
    return true;
}

class RunLog {
public:
    RunState state;

    void Remember() {
        m_undo.push_back(state);
        if (m_undo.size() > 40) m_undo.erase(m_undo.begin());
    }
    bool CanUndo() const { return !m_undo.empty(); }
    bool Undo() {
        if (m_undo.empty()) return false;
        state = m_undo.back();
        m_undo.pop_back();
        m_hasBeforePick = false;
        return true;
    }

    void Reset() {
        if (state.Empty()) return;
        Remember();
        m_hasBeforePick = false;
        const int length = state.view.length;
        state = {};
        state.view.length = length;
    }

    void SetRank(int mod, int rank) {
        Remember();
        state.view.held[mod] = (std::max)(0, (std::min)(rank, kMods[mod].ranks));
    }

    void Pick(const std::vector<Choice>& offer, int index) {
        if (index < 0 || index >= static_cast<int>(offer.size()) || offer[index].mod < 0) return;
        Remember();
        m_beforePick = state;
        m_hasBeforePick = true;
        const Choice& c = offer[index];
        Ranks& held = state.view.held;
        const Wager w = kMods[c.mod].wager;
        if (w == Wager::None) {
            held[c.mod] = (std::min)(kMods[c.mod].ranks, (std::max)(c.rank, held[c.mod] + 1));
        } else {
            held[c.mod] = 1;
            if (w == Wager::Future) state.view.futureWager = true;
            // "Upgrade 2" picks at random: Sync() catches up when a later card shows the new rank.
            if (w == Wager::Present || (w == Wager::Chaos && c.upgradesAll))
                for (int i = 0; i < kModCount; ++i)
                    if (held[i] > 0 && kMods[i].wager == Wager::None) held[i] = (std::min)(held[i] + 1, kMods[i].ranks);
        }
        ++state.view.picksMade;
        state.lastOffer = offer;
    }

    // Call when an offer comes on screen. True when the run was corrected.
    bool Sync(const std::vector<Choice>& offer) {
        // The same three cards again: the panel was closed without confirming, so the pick
        // recorded when it closed never happened.
        if (m_hasBeforePick && SameOffer(offer, state.lastOffer)) {
            state = m_beforePick;
            state.lastOffer.clear();
            m_hasBeforePick = false;
            return true;
        }
        // A card at rank R for something you hold means you hold R-1 (a random upgrade or a
        // missed pick). Not under Wager of the Future, which raises the cards themselves.
        bool changed = false;
        if (!state.view.futureWager)
            for (const Choice& c : offer) {
                if (c.mod < 0 || kMods[c.mod].wager != Wager::None) continue;
                int& held = state.view.held[c.mod];
                if (held > 0 && c.rank - 1 > held) { held = c.rank - 1; changed = true; }
            }
        return changed;
    }

private:
    std::vector<RunState> m_undo;
    RunState m_beforePick;
    bool m_hasBeforePick = false;
};

}  // namespace chaos
