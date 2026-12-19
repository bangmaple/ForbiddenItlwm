#include <string.h>
// awdl13 (include/AWDLFixDfs2Roc.hpp): ROC_CMD / AUX_STA_CMD layouts against Linux iwlwifi's structs, the
// notification decisions and the fail-streak rule.
#include <AWDLFixDfs2Roc.hpp>
#include <assert.h>
#include <stdio.h>

using namespace ItlAWDL;

static uint32_t le32at(const uint8_t *p) { return uint32_t(p[0]) | uint32_t(p[1]) << 8 | uint32_t(p[2]) << 16 | uint32_t(p[3]) << 24; }

static void layout() {
    // Offsets of struct iwl_roc_req_v5: action 0, activity 4, sta_id 8, channel_info 12 (channel u32, band 16,
    // width 17, ctrl_pos 18, reserved 19), node_addr 20, reserved 26, max_delay 28, duration 32.
    assert(offsetof(RocReqV5, activity) == 4 && offsetof(RocReqV5, staId) == 8 && offsetof(RocReqV5, channel) == 12);
    assert(offsetof(RocReqV5, band) == 16 && offsetof(RocReqV5, width) == 17 && offsetof(RocReqV5, ctrlPos) == 18);
    assert(offsetof(RocReqV5, nodeAddr) == 20 && offsetof(RocReqV5, maxDelayTU) == 28 &&
           offsetof(RocReqV5, durationTU) == 32);
    assert(offsetof(RocReqV6, interval) == 36 && offsetof(RocReqV6, repetitions) == 40);
    assert(offsetof(AuxStaCmd, lmacId) == 4 && offsetof(AuxStaCmd, macAddr) == 8);
    assert(offsetof(RocNotif, started) == 4 && offsetof(RocNotif, activity) == 8);
    // Versions: Linux uses the v5 length below 6, and P2P over AUX from 4.
    assert(!rocCmdVersionUsable(3) && rocCmdVersionUsable(4) && rocCmdVersionUsable(5) && rocCmdVersionUsable(6));
    assert(!rocCmdVersionUsable(7) && !rocCmdVersionUsable(0xff));
    assert(rocCmdLength(4) == 36 && rocCmdLength(5) == 36 && rocCmdLength(6) == 44);
}

static void build() {
    const uint8_t addr[6] = {0x02, 0x11, 0x22, 0x33, 0x44, 0x55};
    RocReqV6 r;
    memset(&r, 0xa5, sizeof(r));
    buildRocAdd(&r, kRocActivityP2pDisc, 4, 149, false, addr, 32, 64);
    const uint8_t *b = reinterpret_cast<const uint8_t *>(&r);
    assert(le32at(b + 0) == 1 && le32at(b + 4) == 1 && le32at(b + 8) == 4 && le32at(b + 12) == 149);
    assert(b[16] == 0 && b[17] == 0 && b[18] == 0 && b[19] == 0);
    assert(!memcmp(b + 20, addr, 6) && b[26] == 0 && b[27] == 0);
    assert(le32at(b + 28) == 32 && le32at(b + 32) == 64);
    for (size_t i = 36; i < sizeof(r); ++i)
        assert(b[i] == 0);   // v6 tail: no repetitions
    buildRocAdd(&r, kRocActivityHotspot, 4, 6, true, nullptr, 10, 20);
    assert(b[16] == 1 && le32at(b + 4) == 0 && le32at(b + 12) == 6);
    for (int i = 20; i < 26; ++i)
        assert(b[i] == 0);
    buildRocRemove(&r, kRocActivityP2pDisc);
    assert(le32at(b + 0) == 3 && le32at(b + 4) == 1);
    for (size_t i = 8; i < sizeof(r); ++i)
        assert(b[i] == 0);
}

static void decide() {
    const RocNotif ok{1, 1, kRocActivityP2pDisc}, fail{0, 1, kRocActivityP2pDisc}, end{1, 0, kRocActivityP2pDisc},
        endFail{0, 0, kRocActivityP2pDisc}, other{1, 1, kRocActivityHotspot};
    assert(rocDecide(false, false, kRocActivityP2pDisc, ok) == RocEvent::Stale);
    assert(rocDecide(true, false, kRocActivityP2pDisc, other) == RocEvent::Stale);
    assert(rocDecide(true, false, kRocActivityP2pDisc, ok) == RocEvent::Started);
    assert(rocDecide(true, false, kRocActivityP2pDisc, fail) == RocEvent::FailedStart);
    assert(rocDecide(true, true, kRocActivityP2pDisc, end) == RocEvent::Ended);
    assert(rocDecide(true, true, kRocActivityP2pDisc, endFail) == RocEvent::Ended);
    assert(rocDecide(true, false, kRocActivityP2pDisc, end) == RocEvent::EndedUnstarted);
    assert(rocDecide(false, true, kRocActivityP2pDisc, end) == RocEvent::Stale);
}

static void stats() {
    RocStats s;
    memset(&s, 0, sizeof(s));
    // Seven failures, then a start: the streak resets and nothing is disabled.
    for (unsigned i = 0; i < kRocMaxFailStreak - 1; ++i)
        assert(!s.noteFailure());
    s.noteSent(1000000, 1004000);
    s.noteStarted(1003000);   // 3 ms after the request, 1 ms before the planned start
    assert(s.failStreak == 0 && s.maxFailStreak == kRocMaxFailStreak - 1 && s.starts == 1);
    assert(s.lat[2] == 1 && s.latMaxUS == 3000 && s.startEarly == 1 && s.startLate == 0);
    s.noteRunOver(1003000 + 60000);
    assert(s.len[4] == 1 && s.airUS == 60000 && s.startUS == 0);
    s.noteRunOver(2000000);   // no run open: nothing counted
    assert(s.airUS == 60000);
    // A late start.
    s.noteSent(2000000, 2002000);
    s.noteStarted(2012500);
    assert(s.startLate == 1 && s.startLateSumUS == 10500 && s.lat[4] == 1);
    s.noteRunOver(2012500 + 70000);
    assert(s.len[5] == 1);
    // Eight failures in a row: exactly the eighth reports the limit.
    for (unsigned i = 0; i < kRocMaxFailStreak - 1; ++i)
        assert(!s.noteFailure());
    assert(s.noteFailure());
    assert(!s.noteFailure());   // reported once
    s.noteTxDone(true, false, 1);
    s.noteTxDone(false, true, 0x8e);
    s.noteTxDone(false, false, 0x83);
    assert(s.txOK == 1 && s.txFailed == 2 && s.txFlushed == 1 && s.txLastFailStatus == 0x83);
    assert(rocLatBin(999) == 0 && rocLatBin(1000) == 1 && rocLatBin(16000) == 5);
    assert(rocLenBin(7999) == 0 && rocLenBin(63999) == 4 && rocLenBin(64000) == 5);
}

static void dataRoute() {
    using R = RocDataRoute;
    assert(rocDataRoute(false, false, true, 0, 100000, 0) == R::NotData);
    assert(rocDataRoute(true, true, true, 0, 100000, 0) == R::NotData);    // Block Ack frames stay on link 1
    assert(rocDataRoute(true, false, false, 0, 100000, 0) == R::NotRunning);
    assert(rocDataRoute(true, false, true, 0, 0, 0) == R::NotRunning);
    assert(rocDataRoute(true, false, true, 100000 - kRocDataEndMarginUS, 100000, 0) == R::NearEnd);
    assert(rocDataRoute(true, false, true, 100000 - kRocDataEndMarginUS - 1, 100000, 0) == R::Aux);
    assert(rocDataRoute(true, false, true, 0, 100000, kRocDataQueueCap) == R::Full);
    assert(rocDataRoute(true, false, true, 0, 100000, kRocDataQueueCap - 1) == R::Aux);
    RocDataStats d{};
    d.noteRoute(R::NotRunning);
    d.noteRoute(R::NearEnd);
    d.noteRoute(R::Full);
    d.noteRoute(R::Aux);
    d.noteRoute(R::NotData);
    assert(d.notRunning == 1 && d.nearEnd == 1 && d.full == 1 && d.routed == 1);
    // group completions never count toward the cut-off
    assert(!d.noteDone(kRocSlotGroup, true, false, 0) && !d.noteDone(kRocSlotGroup, false, false, 0x83) &&
           !d.noteDone(kRocSlotGroup, false, true, 0x8e));
    assert(d.groupOK == 1 && d.groupFailed == 1 && d.groupFlushed == 1);
    assert(!d.noteDone(kRocSlotSync, false, false, 0x83));
    // flushed unicast is not a failure
    for (int i = 0; i < 200; ++i)
        assert(!d.noteDone(kRocSlotUcast, false, true, 0x8e));
    assert(d.ucastFlushed == 200 && d.ucastFailStreak == 0);
    // 64 failures in a row, none ever acknowledged: exactly the 64th reports
    for (uint32_t i = 0; i < kRocDataMaxUcastFailStreak - 1; ++i)
        assert(!d.noteDone(kRocSlotUcast, false, false, 0x83));
    assert(d.noteDone(kRocSlotUcast, false, false, 0x85));
    assert(!d.noteDone(kRocSlotUcast, false, false, 0x83));
    assert(d.lastFailStatus == 0x83 && d.ucastFailStreakMax == kRocDataMaxUcastFailStreak + 1);
    // once one was acknowledged, a streak never turns it off
    RocDataStats e{};
    assert(!e.noteDone(kRocSlotUcast, true, false, 0));
    for (uint32_t i = 0; i < 3 * kRocDataMaxUcastFailStreak; ++i)
        assert(!e.noteDone(kRocSlotUcast, false, false, 0x83));
    assert(e.ucastOK == 1 && e.ucastFailed == 3 * kRocDataMaxUcastFailStreak);
    e.noteRx(kRocRxInRoc, false);
    e.noteRx(kRocRxStationChan, true);
    e.noteRx(200, true);
    assert(e.rxFirst[kRocRxInRoc] == 1 && e.rxRetry[kRocRxStationChan] == 1 && e.rxRetry[kRocRxOther] == 1);
}

static void heal() {
    // a non-QoS data frame becomes QoS data, No Ack, TID 0, two bytes longer, body unchanged
    uint8_t f[40], o[64];
    for (unsigned i = 0; i < sizeof(f); ++i)
        f[i] = uint8_t(i + 1);
    f[0] = 0x08;
    f[1] = 0x00;
    size_t n = qosNoAckConvert(f, sizeof(f), o, sizeof(o));
    assert(n == sizeof(f) + 2 && o[0] == 0x88 && o[24] == 0x20 && o[25] == 0);
    assert(!memcmp(o + 1, f + 1, 23) && !memcmp(o + 26, f + 24, sizeof(f) - 24));
    assert(!qosNoAckConvert(f, sizeof(f), o, sizeof(f) + 1));   // no room
    // a QoS data frame keeps its length and TID; only the ack policy changes
    f[0] = 0x88;
    f[24] = 0x45;   // TID 5, ack policy 2 (no explicit ack)
    n = qosNoAckConvert(f, sizeof(f), o, sizeof(o));
    assert(n == sizeof(f) && o[24] == 0x25 && !memcmp(o + 25, f + 25, sizeof(f) - 25));
    f[24] = 0x80;   // A-MSDU: left alone
    assert(!qosNoAckConvert(f, sizeof(f), o, sizeof(o)));
    f[24] = 0;
    f[1] = 0x40;    // protected
    assert(!qosNoAckConvert(f, sizeof(f), o, sizeof(o)));
    f[1] = 0x03;    // four addresses
    assert(!qosNoAckConvert(f, sizeof(f), o, sizeof(o)));
    f[1] = 0;
    f[0] = 0xd0;    // action frame
    assert(!qosNoAckConvert(f, sizeof(f), o, sizeof(o)));
    assert(!qosNoAckConvert(f, 20, o, sizeof(o)));
    // stall detection
    assert(!rocAuxStalled(0, 1000000, 1, kRocAuxStallUS));
    assert(!rocAuxStalled(3, 1000000, 0, kRocAuxStallUS));                       // never progressed: not timed
    assert(!rocAuxStalled(3, 1000000, 1000000 - kRocAuxStallUS, kRocAuxStallUS));
    assert(rocAuxStalled(3, 1000000, 1000000 - kRocAuxStallUS - 1, kRocAuxStallUS));
    assert(!rocAuxStalled(3, 5, 10, kRocAuxStallUS));                            // clock behind: no
    RocHealStats h{};
    assert(!h.noteFlushResult(2));
    assert(!h.noteFlushResult(0) && h.stuckStreak == 0);
    assert(!h.noteFlushResult(1));
    assert(h.noteFlushResult(1));
    assert(!h.noteFlushResult(1) && h.stuckAfterFlush == 4);
}

int main() {
    layout();
    build();
    decide();
    stats();
    dataRoute();
    heal();
    printf("awdl_fixdfs2_roc: ok\n");
    return 0;
}
