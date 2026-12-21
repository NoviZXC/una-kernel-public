/**
 ******************************************************************************
 * @file    GlanceListSignal.hpp
 * @brief   Decides when a new glance list is built for the GUI
 ******************************************************************************
 */

#ifndef APP_GLANCE_LIST_SIGNAL_HPP
#define APP_GLANCE_LIST_SIGNAL_HPP

#include <atomic>
#include <cstdint>

namespace App {

/**
 * @brief   Turns glance apps' reports into lists for the GUI, at most one
 *          waiting at a time.
 *
 * @details
 * Every glance app that sends new data says so, from its own thread, and the
 * Glances screen should show it within a frame. Building a list per report is
 * the wrong answer: the GUI takes one backend event per frame, so a burst of
 * lists is drawn one frame at a time, oldest first, while the newest waits
 * behind them, and every one of them holds a queue slot the user's input
 * needs. What the screen wants is the newest state, once per frame at most.
 *
 * So one list is in flight at a time: posted for building, or built and
 * waiting in the GUI's queue. Reports that come while one is in flight only
 * mark the state dirty. When the GUI takes the list, a dirty state asks for
 * the next one, built then, so it holds everything reported in between. No
 * report is lost: one either finds nothing in flight and asks for a list
 * itself, or is seen by the delivery of the list in flight.
 *
 * Each visit to the screen has its own number, and every call but reset()
 * names the visit it is for. A call for a visit that has ended does nothing:
 * a list built for the last visit and taken by the GUI after the screen
 * reopened, or a report posted as the screen closed and handled after it
 * reopened, cannot touch the new visit's state.
 *
 * Who calls what:
 *  - visit():      the visit to name. Read after the screen is known to be
 *                  open, so a report for this visit names this visit.
 *  - markDirty():  whoever has news (an app thread, or the Backend for the
 *                  GUI's own request). True means "ask for a list now".
 *  - beginBuild(): the Backend thread, just before it reads the glance data.
 *  - delivered():  the GUI thread, as it takes a list from its queue. True
 *                  means "ask for the next list now".
 *  - postFailed(): whoever was told to ask and could not (a full queue). The
 *                  state stays dirty, so the next report or delivery asks.
 *  - reset():      when the screen opens or closes. Starts a new visit.
 *
 * The visit and both flags are one atomic word, changed by compare-exchange,
 * so each call checks the visit and changes the flags in one step, and every
 * thread sees the changes in one order: the guarantee that no report is lost
 * rests on a report's dirty and a delivery's busy being seen in one order by
 * both sides.
 */
class GlanceListSignal {
public:
    uint32_t visit() const
    {
        return mState.load() >> kVisitShift;
    }

    bool markDirty(uint32_t visit)
    {
        bool ask = false;
        update(visit, [&ask](uint32_t s) {
            ask = (s & kBusy) == 0;
            return s | kDirty | kBusy;
        });
        return ask;
    }

    void beginBuild(uint32_t visit)
    {
        update(visit, [](uint32_t s) { return s & ~kDirty; });
    }

    bool delivered(uint32_t visit)
    {
        bool ask = false;
        update(visit, [&ask](uint32_t s) {
            // Dirty: the next list is asked for at once, so the slot stays
            // taken. Clean: the slot frees.
            ask = (s & kDirty) != 0;
            return ask ? (s | kBusy) : (s & ~kBusy);
        });
        return ask;
    }

    void postFailed(uint32_t visit)
    {
        // Dirty again before the slot frees: a list that was built and then
        // not sent still holds news nobody has seen.
        update(visit, [](uint32_t s) { return (s | kDirty) & ~kBusy; });
    }

    void reset()
    {
        uint32_t s = mState.load();
        while (!mState.compare_exchange_weak(s, s + kVisitOne - (s & kFlags))) {
        }
    }

    /// A list is posted for building or waiting in the GUI's queue.
    bool inFlight() const { return (mState.load() & kBusy) != 0; }

    /// Something was reported that no list built since has read.
    bool dirty() const { return (mState.load() & kDirty) != 0; }

private:
    static constexpr uint32_t kDirty = 1u << 0;
    static constexpr uint32_t kBusy = 1u << 1;
    static constexpr uint32_t kFlags = kDirty | kBusy;
    static constexpr uint32_t kVisitShift = 2;
    static constexpr uint32_t kVisitOne = 1u << kVisitShift;

    /// Applies change to the flags if the state is still on visit. The visit
    /// counts on past its top and wraps: only equality is ever asked of it.
    template <typename Change>
    void update(uint32_t visit, Change change)
    {
        uint32_t s = mState.load();
        do {
            if ((s >> kVisitShift) != visit) {
                return;
            }
        } while (!mState.compare_exchange_weak(s, change(s)));
    }

    std::atomic<uint32_t> mState {0};
};

} // namespace App

#endif // APP_GLANCE_LIST_SIGNAL_HPP
