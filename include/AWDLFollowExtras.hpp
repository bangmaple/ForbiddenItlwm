//
//  AWDLFollowExtras.hpp
// (awdl12, opt-in, with -itlawdlfixdfs2 -itlawdlfollow) Pure logic for four additions to the awdl11 follow mode:
//
//  -itlawdlwindiag    WindowDiag: what the radio hears while a fixdfs2 window is open and outside it, by channel
//                     (listener / station / other), how many windows hear anything on the listener's channel, where
//                     in a window and in the followed clock's entry peer action frames arrive, per-peer action frame
//                     counts and gaps (the gap IO80211 removes a peer after is ~6.5 s), and the build -> completion
//                     latency of our own sync frames. Diagnostics only.
//  -itlawdlfollowaw   buildAwStartEvent: the AW-start event IO80211 expects from the chip, on the clock in use. Without
//                     it IO80211 logs "Self ... seems to be stuck at AW0 0", isPeerSafeForElection fails and macOS's
//                     own election flips between root and slave every few seconds (awdl11 log, 2026-12-15 01:58-02:01).
//  -itlawdlfollowhold FollowHold: keep advertising the last followed master, clock and window mask for up to the hold
//                     time when the election briefly loses the peer (awdl11: own 4946 of 17239 runs, "no mask" ticks
//                     advertised 149 in all 16 entries).
//  -itlawdlwintx      winTxSyncDue / winTxForceMI: inside a follow-timed window the first frame is a master
//                     indication (services), then sync frames every 15 ms instead of every 45 ms, and a peer action
//                     frame heard on the listener's channel (the radio is there now) makes the next one due after 8 ms.
//
//  Host-tested in tests/awdl_follow_extras.cpp. Times are host microseconds.
//

#ifndef AWDLFollowExtras_hpp
#define AWDLFollowExtras_hpp

#include <stdint.h>
#include <string.h>
#include <AWDLElection.hpp>

namespace ItlAWDL {

// ---- -itlawdlfollowaw -------------------------------------------------------------------------------------------
// The 36-byte AW-start event, laid out as itlAWDLAwStart (ItlIwx.cpp) builds it for the follower: +0x00 u16 AW
// sequence (EAW * 4, LE), +0x08 sync parent, +0x0e top master, +0x14 u32 BE start time (us, low 32 bits of the clock's
// EAW start), +0x18 u32 version 1, +0x1c u32 macOS's own plan entry for this EAW (0 stays 0), +0x20 u32 flags
// (0x2 20 MHz | 0x8 2.4 GHz or 0x10 5 GHz; 0 when the entry is 0). Returns the EAW number in *eawOut and the time to
// the next EAW boundary in *nextInUS (at least 1 ms).
constexpr size_t kAwStartEventBytes = 36;
inline bool buildAwStartEvent(const Clock &c, uint64_t nowUS, const uint8_t *syncParent, const uint8_t *topMaster,
                              uint8_t planChannel, uint8_t *out, uint32_t *eawOut, uint64_t *nextInUS) {
    if (!out || !syncParent || !topMaster || !c.eawUS) return false;
    const uint32_t eaw = clockEawAt(c, nowUS, nullptr);
    const uint64_t start = clockEawStart(c, eaw);
    const uint64_t next = clockEawStart(c, eaw + 1);
    memset(out, 0, kAwStartEventBytes);
    const uint16_t seq = uint16_t(eaw * 4);
    out[0] = uint8_t(seq);
    out[1] = uint8_t(seq >> 8);
    memcpy(out + 0x08, syncParent, 6);
    memcpy(out + 0x0e, topMaster, 6);
    const uint32_t ts = uint32_t(start);
    out[0x14] = uint8_t(ts >> 24);
    out[0x15] = uint8_t(ts >> 16);
    out[0x16] = uint8_t(ts >> 8);
    out[0x17] = uint8_t(ts);
    const uint32_t version = 1, ch = planChannel;
    const uint32_t flags = !ch ? 0 : 0x2u | (ch <= 14 ? 0x8u : 0x10u);
    memcpy(out + 0x18, &version, 4);
    memcpy(out + 0x1c, &ch, 4);
    memcpy(out + 0x20, &flags, 4);
    if (eawOut) *eawOut = eaw;
    if (nextInUS) *nextInUS = next > nowUS ? (next - nowUS < 1000 ? 1000 : next - nowUS) : 1000;
    return true;
}

// ---- -itlawdlfollowhold ------------------------------------------------------------------------------------------
// The last good follow state (following, with a clock, with a mask) and what to do when the current run is worse.
struct FollowHold {
    bool have;
    ElectionResult r;
    Clock clock;
    uint16_t mask, present;
    uint8_t peers;
    uint64_t goodUS;     // when it was last good
};
enum class HoldUse { None, MaskOnly, All };
// curFollowingWithClock: the run follows a peer and has a usable clock. curMask: its window mask.
// MaskOnly: the run follows the same sync node with a clock but found no mask: keep the clock, use the held mask.
// All: the run is our own master or lost the clock: use the held election, clock and mask.
inline HoldUse followHoldDecide(const FollowHold &h, bool curFollowingWithClock, const uint8_t *curSync,
                                uint16_t curMask, uint64_t nowUS, uint64_t holdUS) {
    if (!h.have || nowUS < h.goodUS || nowUS - h.goodUS >= holdUS) return HoldUse::None;
    if (curFollowingWithClock) {
        if (curMask) return HoldUse::None;
        return curSync && !memcmp(curSync, h.r.sync, 6) && h.mask ? HoldUse::MaskOnly : HoldUse::None;
    }
    return HoldUse::All;
}
inline void followHoldNote(FollowHold &h, const ElectionResult &r, bool clockOk, const Clock &clock, uint16_t mask,
                           uint16_t present, uint8_t peers, uint64_t nowUS) {
    if (!r.following || !clockOk || !mask) return;
    h.have = true;
    h.r = r;
    h.clock = clock;
    h.mask = mask;
    h.present = present;
    h.peers = peers;
    h.goodUS = nowUS;
}

// ---- -itlawdlwintx -------------------------------------------------------------------------------------------------
constexpr uint64_t kWinTxPeriodUS = 15000;      // sync frames inside a follow-timed window
constexpr uint64_t kWinTxKickGapUS = 8000;      // after a peer frame heard on the listener's channel
// Whether a sync frame is due: outside a follow-timed window the old rule (defaultDue) alone.
inline bool winTxSyncDue(bool inFollowWindow, bool defaultDue, uint64_t sinceSyncUS, bool kickPending) {
    if (defaultDue || !inFollowWindow) return defaultDue;
    return sinceSyncUS >= kWinTxPeriodUS || (kickPending && sinceSyncUS >= kWinTxKickGapUS);
}
// Whether this frame must be the MI: the first frame built in a follow-timed window (windowStartUS identifies it).
inline bool winTxForceMI(bool inFollowWindow, uint64_t windowStartUS, uint64_t lastMiWindowUS) {
    return inFollowWindow && windowStartUS && windowStartUS != lastMiWindowUS;
}

// ---- -itlawdlwindiag -----------------------------------------------------------------------------------------------
constexpr unsigned kWinDiagPeers = 4;
constexpr unsigned kWinDiagOffsetBins = 9;      // 8-ms bins from the window's open, the last one >= 64 ms
constexpr unsigned kWinDiagPhaseBins = 8;       // 8-TU bins into the followed clock's 64-TU entry
constexpr unsigned kWinDiagLatBins = 6;         // < 2, < 5, < 10, < 20, < 50, >= 50 ms

struct WindowDiag {
    // every frame the radio passes up, by where it was heard and whether a window was open
    uint32_t winListener, winStation, winOther, outListener, outStation, outOther;
    // AWDL action frames from peers (not our own), same split
    uint32_t afWinListener, afWinStation, afOutListener, afOutStation, afOther;
    // windows
    uint32_t windows, followWindows, windowsHeardListener, windowsHeardPeerAf, closes;
    uint32_t firstListenerOffset[kWinDiagOffsetBins];
    // peer action frames on the followed clock: the entry (EAW % 16) and the phase in it (needs a clock)
    uint32_t afEntry[16];
    uint32_t afPhase[kWinDiagPhaseBins];
    uint32_t afNoClock;
    // our sync frames
    uint32_t txBuiltInWin, txBuiltOutWin, txDone, txDoneAfterWin, txLat[kWinDiagLatBins];
    uint64_t txLatMaxUS;
    // per peer
    struct Peer {
        bool used;
        uint8_t addr[6];
        uint32_t afListener, afStation, gaps6s;
        uint64_t lastUS;
        uint32_t maxGapMs;
    } peers[kWinDiagPeers];
    uint32_t peersDropped;
    // the window now open
    bool open, openFollow, heardListener, heardPeerAf;
    uint64_t openUS, endUS;

    void windowOpened(uint64_t nowUS, uint64_t plannedEndUS, bool follow) {
        if (open) windowClosed(nowUS);
        open = true;
        openFollow = follow;
        heardListener = heardPeerAf = false;
        openUS = nowUS;
        endUS = plannedEndUS;
        ++windows;
        if (follow) ++followWindows;
    }
    void windowClosed(uint64_t nowUS) {
        (void)nowUS;
        if (!open) return;
        open = false;
        ++closes;
        if (heardListener) ++windowsHeardListener;
        if (heardPeerAf) ++windowsHeardPeerAf;
    }
    // where: 0 listener channel, 1 station channel, 2 other/unknown
    void noteFrame(unsigned where, uint64_t nowUS) {
        if (open) {
            ++(where == 0 ? winListener : where == 1 ? winStation : winOther);
            if (where == 0 && !heardListener) {
                heardListener = true;
                const uint64_t off = nowUS > openUS ? nowUS - openUS : 0;
                const unsigned b = unsigned(off / 8000);
                ++firstListenerOffset[b < kWinDiagOffsetBins - 1 ? b : kWinDiagOffsetBins - 1];
            }
        } else {
            ++(where == 0 ? outListener : where == 1 ? outStation : outOther);
        }
    }
    Peer *peerFor(const uint8_t *addr) {
        Peer *freeSlot = nullptr;
        for (auto &p : peers) {
            if (p.used && !memcmp(p.addr, addr, 6)) return &p;
            if (!p.used && !freeSlot) freeSlot = &p;
        }
        if (!freeSlot) { ++peersDropped; return nullptr; }
        memset(freeSlot, 0, sizeof(*freeSlot));
        freeSlot->used = true;
        memcpy(freeSlot->addr, addr, 6);
        return freeSlot;
    }
    // A peer's action frame. `clock` null: no followed clock in use.
    void notePeerAction(const uint8_t *addr, unsigned where, const Clock *clock, uint64_t airUS, uint64_t nowUS) {
        if (where == 0) {
            ++(open ? afWinListener : afOutListener);
            if (open) heardPeerAf = true;
        } else if (where == 1) {
            ++(open ? afWinStation : afOutStation);
        } else {
            ++afOther;
        }
        if (clock && clock->eawUS) {
            uint64_t into = 0;
            const uint32_t e = clockEawAt(*clock, airUS, &into);
            ++afEntry[e % 16];
            const uint64_t tu = into / 1024;
            const unsigned b = unsigned(tu / 8);
            ++afPhase[b < kWinDiagPhaseBins ? b : kWinDiagPhaseBins - 1];
        } else {
            ++afNoClock;
        }
        if (!addr) return;
        Peer *p = peerFor(addr);
        if (!p) return;
        if (where == 0) ++p->afListener;
        else if (where == 1) ++p->afStation;
        if (p->lastUS && nowUS > p->lastUS) {
            const uint64_t gapMs = (nowUS - p->lastUS) / 1000;
            if (gapMs > p->maxGapMs) p->maxGapMs = uint32_t(gapMs > 0xffffffffULL ? 0xffffffffULL : gapMs);
            if (gapMs >= 6000) ++p->gaps6s;
        }
        p->lastUS = nowUS;
    }
    void noteSyncBuilt(bool inWindow) { ++(inWindow ? txBuiltInWin : txBuiltOutWin); }
    void noteSyncDone(uint64_t builtUS, uint64_t nowUS, uint64_t windowEndUS) {
        ++txDone;
        if (windowEndUS && nowUS > windowEndUS) ++txDoneAfterWin;
        if (!builtUS || nowUS < builtUS) return;
        const uint64_t lat = nowUS - builtUS;
        if (lat > txLatMaxUS) txLatMaxUS = lat;
        const unsigned b = lat < 2000 ? 0 : lat < 5000 ? 1 : lat < 10000 ? 2 : lat < 20000 ? 3 : lat < 50000 ? 4 : 5;
        ++txLat[b];
    }
    // The share of window-time frames that came on the listener's channel, in percent (100 when none came).
    unsigned listenerSharePct() const {
        const uint32_t all = winListener + winStation + winOther;
        return all ? unsigned(uint64_t(winListener) * 100 / all) : 100;
    }
};

// Where a frame was heard: 0 the listener's channel, 1 the station's, 2 anything else (or unknown).
inline unsigned winDiagWhere(bool chanValid, unsigned chan, unsigned listenerChan, unsigned stationChan) {
    if (!chanValid || !chan) return 2;
    if (chan == listenerChan) return 0;
    if (stationChan && chan == stationChan) return 1;
    return 2;
}

}  // namespace ItlAWDL

#endif /* AWDLFollowExtras_hpp */
