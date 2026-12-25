// The run so far: which modifiers are active at which rank. Pure logic.
#pragma once
#include "Engine.h"

namespace chaos {

struct RunState {
    RunView view;
    std::vector<Choice> lastOffer;   // the offer the last pick came from
    int lastPick = -1;               // which card of it; -1: a pick was made, but not seen which
    std::string instance;            // the trial instance this run belongs to

    bool Unknown() const { return !lastOffer.empty() && lastPick < 0; }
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
        const std::string here = state.instance;
        state = m_undo.back();
        state.instance = here;
        m_undo.pop_back();
        m_hasBeforePick = false;
        return true;
    }

    void Reset() {
        if (state.Empty()) return;
        Remember();
        m_hasBeforePick = false;
        const std::string here = state.instance;
        state = {};
        state.instance = here;
    }

    // Walked into a trial from outside: another instance is a new run, the same one goes on.
    bool Enter(const std::string& instance) {
        if (!instance.empty() && instance == state.instance) return false;
        Reset();
        state.instance = instance;
        return true;
    }

    // `offerOpen`: a further round is on offer, so the run goes on past the rounds so far.
    void SetRounds(int areaLevel, bool offerOpen) {
        const int total = TotalRounds(BaseRounds(areaLevel), state.view.picksMade + (offerOpen ? 1 : 0));
        state.view.length = state.Empty() ? total : (std::max)(total, state.view.length);
    }

    void SetRank(int mod, int rank) {
        Remember();
        state.view.held[mod] = (std::max)(0, (std::min)(rank, kMods[mod].ranks));
    }

    void Pick(const std::vector<Choice>& offer, int index) {
        if (index >= static_cast<int>(offer.size()) || offer.empty() || (index >= 0 && offer[index].mod < 0)) return;
        Remember();
        m_beforePick = state;
        m_hasBeforePick = true;
        ++state.view.picksMade;
        state.lastOffer = offer;
        state.lastPick = index;
        if (index < 0) return;               // counted; which one it was is still open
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
    }

    // Says (or corrects) which card of the last offer was taken.
    bool Repick(int index) {
        if (!m_hasBeforePick || state.lastOffer.empty() || index == state.lastPick) return false;
        const std::vector<Choice> offer = state.lastOffer;
        const int length = state.view.length;
        state = m_beforePick;
        if (!m_undo.empty()) m_undo.pop_back();
        Pick(offer, index);
        state.view.length = (std::max)(length, state.view.length);
        return true;
    }
    bool CanRepick() const { return m_hasBeforePick && !state.lastOffer.empty(); }

    // The game names exactly one card of the last offer after the panel closed: that was it.
    bool Seen(const std::vector<Choice>& names) {
        if (!state.Unknown()) return false;
        int found = -1;
        for (const Choice& n : names)
            for (int i = 0; i < static_cast<int>(state.lastOffer.size()); ++i)
                if (n.mod == state.lastOffer[i].mod && n.mod >= 0 && state.view.held[n.mod] < n.rank) {
                    if (found >= 0 && found != i) return false;
                    found = i;
                }
        return found >= 0 && Repick(found);
    }

    // Call when an offer comes on screen. True when the run was corrected.
    bool Sync(const std::vector<Choice>& offer) {
        // The same three cards again: the panel was closed without confirming, so the pick
        // recorded when it closed never happened.
        if (m_hasBeforePick && SameOffer(offer, state.lastOffer)) {
            state = m_beforePick;
            state.lastOffer.clear();
            state.lastPick = -1;
            m_hasBeforePick = false;
            return true;
        }
        // A card at rank R for something you hold means you hold R-1 (a random upgrade or a
        // missed pick). Not under Wager of the Future, which raises the cards themselves.
        bool changed = false;
        // Offered one rank above a card of the last offer: that card was the one taken.
        if (state.Unknown() && !state.view.futureWager)
            for (const Choice& c : offer)
                for (int i = 0; !changed && i < static_cast<int>(state.lastOffer.size()); ++i)
                    if (c.mod >= 0 && c.mod == state.lastOffer[i].mod && kMods[c.mod].wager == Wager::None &&
                        c.rank == state.lastOffer[i].rank + 1 && state.view.held[c.mod] < c.rank - 1) changed = Repick(i);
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
