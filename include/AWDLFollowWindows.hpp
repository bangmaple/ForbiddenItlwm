//
//  AWDLFollowWindows.hpp
// (awdl11, -itlawdlfollow) Clock following for the -itlawdlfixdfs2 listener without session protection.
//
//  AWDL nodes share one clock: the elected master's extended-AW (EAW) grid. Each node's 16-entry channel sequence
//  is indexed by that common EAW number modulo 16 (Stute et al., MobiCom 2018; OWL src/schedule.c computes a peer's
//  slot from its own synced clock, with no per-peer offset). A node that keeps its own clock while advertising a
//  sequence makes its peers read that sequence on their clock, at the wrong times.
//  With -itlawdlfollow the driver runs IO80211's election rules (AWDLElection.hpp runApple) on the peers' election
//  and sync TLVs; when it follows a peer it advertises that peer's master and clock (sync TLV AW counter and down
//  counter), and the fixdfs2 windows and the advertised channel sequence are both derived from one 16-bit mask on
//  that clock, so the entries we claim to be on the listener's channel are exactly the ones where a window opens.
//
//  Pure logic, host-tested in tests/awdl_follow_windows.cpp. Times are host microseconds.
//

#ifndef AWDLFollowWindows_hpp
#define AWDLFollowWindows_hpp

#include <stdint.h>
#include <AWDLChannels.hpp>
#include <AWDLElection.hpp>

namespace ItlAWDL {

// The 16-bit AW counter in a sync TLV wraps every 65536 AWs = 16384 EAWs; 16384 is a multiple of 16, so the entry
// index (EAW % 16) survives the wrap, but whole-clock comparisons must be taken modulo it.
constexpr uint32_t kFollowEawWrap = 16384;

// How far clock `b` is from clock `a` (b - a, us), with whole wraps of the 16-bit AW counter removed: a peer synced
// to our uptime-based clock carries our EAW number modulo 16384.
inline int64_t followClockShiftUS(const Clock &a, const Clock &b) {
    if (!a.eawUS || a.eawUS != b.eawUS) return INT64_MAX;
    const int64_t period = int64_t(kFollowEawWrap) * int64_t(a.eawUS);
    const int64_t steps = int64_t(int32_t(b.anchorEaw - a.anchorEaw)) % int64_t(kFollowEawWrap);
    int64_t s = (int64_t(b.anchorEndUS) - int64_t(a.anchorEndUS) - steps * int64_t(a.eawUS)) % period;
    if (s > period / 2) s -= period;
    if (s < -period / 2) s += period;
    return s;
}

inline bool followClockSame(const Clock &a, const Clock &b, uint64_t toleranceUS) {
    const int64_t s = followClockShiftUS(a, b);
    if (s == INT64_MAX) return false;
    return uint64_t(s < 0 ? -s : s) <= toleranceUS;
}

// Bit k set: the sequence names `ourChannel` in entry k.
inline uint16_t followPresentMask(const uint8_t (&channels)[16], uint8_t ourChannel) {
    uint16_t m = 0;
    for (unsigned k = 0; k < 16; ++k)
        if (ourChannel && channels[k] == ourChannel) m = uint16_t(m | (1u << k));
    return m;
}

// The entries where windows open: as many of `present` as possible with at least `minGap` entries between
// consecutive picks, cyclically over the 16-entry sequence (so the spacing also holds across the sequence end).
// Ties: the pick set containing the lowest entry. minGap 0 or 1 = every present entry.
inline uint16_t followWindowMask(uint16_t present, unsigned minGap) {
    if (minGap <= 1 || !present) return present;
    if (minGap > 16) minGap = 16;
    uint16_t best = 0;
    unsigned bestCount = 0;
    for (unsigned s = 0; s < 16; ++s) {
        if (!(present & (1u << s))) continue;
        uint16_t m = uint16_t(1u << s);
        unsigned count = 1, last = s;
        for (unsigned d = 1; d < 16; ++d) {
            const unsigned k = (s + d) % 16;
            if (!(present & (1u << k))) continue;
            const unsigned sinceLast = (k + 16 - last) % 16;
            const unsigned toFirst = (s + 16 - k) % 16;
            if (sinceLast >= minGap && toFirst >= minGap) {
                m = uint16_t(m | (1u << k));
                ++count;
                last = k;
            }
        }
        if (count > bestCount) {
            best = m;
            bestCount = count;
        }
    }
    return best;
}

// Entries apart for a window spacing of gapTU (rounded up to whole 64-TU entries).
inline unsigned followGapEntries(uint32_t gapTU) {
    const unsigned g = unsigned((gapTU + 63) / 64);
    return g ? g : 1;
}

struct FollowWindow {
    uint64_t startUS, endUS;
    uint32_t eaw;
};

// The next window on clock `c`: the first entry at or after the one holding `fromUS` whose bit is in `mask`, from
// max(entry start, fromUS) to the entry start + min(EAW, winUS), with at least minUS of it left. Looks one sequence
// and one entry ahead.
inline bool nextFollowWindow(const Clock &c, uint16_t mask, uint64_t fromUS, uint64_t winUS, uint64_t minUS,
                             FollowWindow *out) {
    if (!out || !mask || !c.eawUS) return false;
    const uint32_t cur = clockEawAt(c, fromUS, nullptr);
    for (unsigned k = 0; k <= 16; ++k) {
        const uint32_t e = cur + k;
        if (!(mask & (1u << (e % 16)))) continue;
        const uint64_t entryStart = clockEawStart(c, e);
        const uint64_t start = entryStart > fromUS ? entryStart : fromUS;
        const uint64_t end = entryStart + (winUS < c.eawUS ? winUS : c.eawUS);
        if (end <= start || end - start < minUS) continue;
        out->startUS = start;
        out->endUS = end;
        out->eaw = e;
        return true;
    }
    return false;
}

// The 16 entries we advertise (TLV 18 and the sync TLV) for `mask`: the listener's channel where a window opens,
// 0 (not available) elsewhere. Entry 0 is never 0 (an iPhone drops a frame whose entry 0 is 0, AWDLChannelMix.hpp):
// there it names `entry0` (the station's channel, where the radio is outside windows), else the listener's.
inline bool followAdvertisedPlan(uint16_t mask, uint8_t listener, uint8_t entry0, uint8_t (&out)[16]) {
    if (!mask || !listener || !fixedScheduleChannel(listener)) return false;
    for (unsigned k = 0; k < 16; ++k)
        out[k] = (mask & (1u << k)) ? listener : 0;
    if (!out[0])
        out[0] = entry0 && fixedScheduleChannel(entry0) ? entry0 : listener;
    return true;
}

}  // namespace ItlAWDL

#endif /* AWDLFollowWindows_hpp */
