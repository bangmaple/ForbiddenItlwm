// awdl12 (include/AWDLFollowExtras.hpp): the follow-mode AW-start event, the follow hold, the in-window sync pacing
// and MI choice, and the window diagnostics.
#include <AWDLFollowExtras.hpp>
#include <assert.h>
#include <stdio.h>

using namespace ItlAWDL;

static const uint64_t kEaw = 64 * 1024;

static void awStart() {
    const uint8_t sync[6] = {0x02, 0, 0, 0, 0x9f, 0x5c}, top[6] = {0x02, 0, 0, 0, 0x72, 0xf8};
    // A master clock: EAW 1000 ends at 5 s.
    const Clock c{5000000, 1000, kEaw};
    uint8_t ev[kAwStartEventBytes];
    uint32_t eaw = 0;
    uint64_t next = 0;
    const uint64_t now = 5000000 + 10 * 1024;   // 10 TU into EAW 1001
    assert(buildAwStartEvent(c, now, sync, top, 149, ev, &eaw, &next));
    assert(eaw == 1001);
    assert(next == kEaw - 10 * 1024);
    const uint16_t seq = uint16_t(ev[0] | (ev[1] << 8));
    assert(seq == uint16_t(1001 * 4));
    assert(!memcmp(ev + 0x08, sync, 6) && !memcmp(ev + 0x0e, top, 6));
    const uint32_t ts = (uint32_t(ev[0x14]) << 24) | (uint32_t(ev[0x15]) << 16) | (uint32_t(ev[0x16]) << 8) | ev[0x17];
    assert(ts == uint32_t(5000000));
    uint32_t v, ch, fl;
    memcpy(&v, ev + 0x18, 4);
    memcpy(&ch, ev + 0x1c, 4);
    memcpy(&fl, ev + 0x20, 4);
    assert(v == 1 && ch == 149 && fl == (0x2u | 0x10u));
    // 2.4 GHz and an empty entry.
    assert(buildAwStartEvent(c, now, sync, top, 6, ev, nullptr, nullptr));
    memcpy(&fl, ev + 0x20, 4);
    assert(fl == (0x2u | 0x8u));
    assert(buildAwStartEvent(c, now, sync, top, 0, ev, nullptr, nullptr));
    memcpy(&ch, ev + 0x1c, 4);
    memcpy(&fl, ev + 0x20, 4);
    assert(ch == 0 && fl == 0);
    // Successive EAW starts are 65 536 us apart (16 384 per AW, IO80211's sanity check).
    uint8_t ev2[kAwStartEventBytes];
    assert(buildAwStartEvent(c, now + kEaw, sync, top, 149, ev2, &eaw, nullptr));
    const uint32_t ts2 = (uint32_t(ev2[0x14]) << 24) | (uint32_t(ev2[0x15]) << 16) | (uint32_t(ev2[0x16]) << 8) | ev2[0x17];
    assert(eaw == 1002 && ts2 - ts == kEaw);
    const uint16_t seq2 = uint16_t(ev2[0] | (ev2[1] << 8));
    assert(uint16_t(seq2 - seq) == 4);
    // Near the boundary the next timer is at least 1 ms.
    assert(buildAwStartEvent(c, 5000000 + kEaw - 100, sync, top, 149, ev, &eaw, &next));
    assert(next == 1000);
    // Own clock (epoch 0).
    assert(buildAwStartEvent(ownClock(), 3 * kEaw + 5, sync, sync, 149, ev, &eaw, nullptr));
    assert(eaw == 3);
    assert(!buildAwStartEvent(Clock{0, 0, 0}, 1, sync, top, 149, ev, nullptr, nullptr));
}

static void hold() {
    const uint8_t a[6] = {1, 2, 3, 4, 5, 6}, b[6] = {1, 2, 3, 4, 5, 7};
    FollowHold h{};
    const uint64_t holdUS = 10000000;
    assert(followHoldDecide(h, false, nullptr, 0, 1000, holdUS) == HoldUse::None);
    ElectionResult r{};
    r.following = true;
    memcpy(r.sync, a, 6);
    const Clock c{5000000, 10, kEaw};
    // Not good: no mask, or no clock, or not following -> nothing noted.
    followHoldNote(h, r, true, c, 0, 0, 1, 1000);
    assert(!h.have);
    followHoldNote(h, r, false, c, 0x0401, 0x0401, 1, 1000);
    assert(!h.have);
    followHoldNote(h, r, true, c, 0x0401, 0x0401, 1, 1000);
    assert(h.have && h.mask == 0x0401 && h.goodUS == 1000);
    // A good run: nothing held.
    assert(followHoldDecide(h, true, a, 0x0404, 2000, holdUS) == HoldUse::None);
    // Same sync, no mask: the mask only.
    assert(followHoldDecide(h, true, a, 0, 2000, holdUS) == HoldUse::MaskOnly);
    // Another sync node with no mask: not held (a real change).
    assert(followHoldDecide(h, true, b, 0, 2000, holdUS) == HoldUse::None);
    // Own master or clock lost: everything held, until the hold time is over.
    assert(followHoldDecide(h, false, a, 0, 2000, holdUS) == HoldUse::All);
    assert(followHoldDecide(h, false, a, 0, 1000 + holdUS - 1, holdUS) == HoldUse::All);
    assert(followHoldDecide(h, false, a, 0, 1000 + holdUS, holdUS) == HoldUse::None);
    // Time going backwards: nothing.
    assert(followHoldDecide(h, false, a, 0, 500, holdUS) == HoldUse::None);
}

static void winTx() {
    // Outside a follow window: the default rule only.
    assert(!winTxSyncDue(false, false, 40000, true));
    assert(winTxSyncDue(false, true, 0, false));
    // Inside: every 15 ms; a kick after 8 ms.
    assert(!winTxSyncDue(true, false, 14999, false));
    assert(winTxSyncDue(true, false, 15000, false));
    assert(!winTxSyncDue(true, false, 7999, true));
    assert(winTxSyncDue(true, false, 8000, true));
    // MI first: once per window.
    assert(winTxForceMI(true, 1000, 0));
    assert(!winTxForceMI(true, 1000, 1000));
    assert(winTxForceMI(true, 2000, 1000));
    assert(!winTxForceMI(false, 2000, 1000));
    assert(!winTxForceMI(true, 0, 1000));
    // A simulated 64-TU window opened 8 ms before the entry, TX allowed to 6 ms before the end, task every 4 ms:
    // the sync frames that go out (the default rule alone gives at most two at 45 ms).
    const uint64_t winUS = 64 * 1024, margin = 6000;
    unsigned sent = 0, sentDefault = 0;
    uint64_t last = 0, lastDefault = 0;
    bool first = true;
    for (uint64_t t = 0; t + margin < winUS; t += 4000) {
        const uint64_t since = first ? 100000 : t - last;
        const bool def = since >= 45000;
        if (winTxSyncDue(true, def, since, false)) { ++sent; last = t; first = false; }
        if (lastDefault == 0 ? true : t - lastDefault >= 45000) { ++sentDefault; lastDefault = t ? t : 1; }
    }
    assert(sent >= 4);
    assert(sentDefault <= 2);
    printf("wintx: %u sync frames per 64-TU window (default pace %u)\n", sent, sentDefault);
}

static void diag() {
    WindowDiag d{};
    assert(winDiagWhere(true, 149, 149, 153) == 0);
    assert(winDiagWhere(true, 153, 149, 153) == 1);
    assert(winDiagWhere(true, 36, 149, 153) == 2);
    assert(winDiagWhere(false, 149, 149, 153) == 2);
    assert(winDiagWhere(true, 149, 149, 0) == 0);
    assert(d.listenerSharePct() == 100);
    d.noteFrame(1, 100);   // outside
    assert(d.outStation == 1);
    d.windowOpened(1000000, 1000000 + 65536, true);
    d.noteFrame(1, 1000500);
    d.noteFrame(0, 1000000 + 17000);   // first listener frame at 17 ms -> bin 2
    d.noteFrame(0, 1000000 + 30000);
    d.noteFrame(2, 1000000 + 31000);
    assert(d.firstListenerOffset[2] == 1);
    assert(d.winListener == 2 && d.winStation == 1 && d.winOther == 1);
    assert(d.listenerSharePct() == 50);
    const uint8_t p1[6] = {2, 0, 0, 0, 0x9f, 0x5c}, p2[6] = {2, 0, 0, 0, 0x72, 0xf8};
    const Clock c{1000000, 99, kEaw};   // EAW 100 starts at 1 s
    d.notePeerAction(p1, 0, &c, 1000000 + 10 * 1024 + 4 * 1024 * 16 * 0, 1010240);   // 10 TU into EAW 100
    assert(d.afWinListener == 1 && d.afEntry[100 % 16] == 1 && d.afPhase[1] == 1);
    d.notePeerAction(p2, 1, nullptr, 1020000, 1020000);
    assert(d.afWinStation == 1 && d.afNoClock == 1);
    d.windowClosed(1070000);
    assert(d.closes == 1 && d.windowsHeardListener == 1 && d.windowsHeardPeerAf == 1);
    d.windowClosed(1070001);   // twice: once counted
    assert(d.closes == 1);
    d.windowOpened(2000000, 2065536, false);
    d.noteFrame(1, 2001000);
    d.notePeerAction(p1, 1, nullptr, 2002000, 8100000);   // gap 7.09 s since 1.01 s
    d.windowClosed(2070000);
    assert(d.windows == 2 && d.followWindows == 1 && d.windowsHeardListener == 1 && d.windowsHeardPeerAf == 1);
    assert(d.peers[0].afListener == 1 && d.peers[0].afStation == 1 && d.peers[0].gaps6s == 1 &&
           d.peers[0].maxGapMs == 7089);
    // more peers than slots
    for (uint8_t i = 0; i < 6; ++i) {
        const uint8_t a[6] = {2, 1, 1, 1, 1, i};
        d.notePeerAction(a, 2, nullptr, 3000000, 3000000);
    }
    assert(d.peersDropped == 4);
    // sync latency
    d.noteSyncBuilt(true);
    d.noteSyncDone(1000, 2500, 0);
    d.noteSyncDone(1000, 31000, 20000);
    d.noteSyncDone(0, 31000, 0);
    assert(d.txBuiltInWin == 1 && d.txDone == 3 && d.txDoneAfterWin == 1 && d.txLat[0] == 1 && d.txLat[4] == 1 &&
           d.txLatMaxUS == 30000);
}

int main() {
    awStart();
    hold();
    winTx();
    diag();
    printf("awdl_follow_extras: ok\n");
    return 0;
}
