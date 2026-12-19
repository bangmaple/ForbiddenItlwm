// awdl16 (include/AWDLRxDiag16.hpp): RX classification, counters and the station-channel receive context's
// add/remove decision.
#include <AWDLRxDiag16.hpp>
#include <assert.h>
#include <stdio.h>

using namespace ItlAWDL;

static void classify() {
    assert(rxWhere16(false, 149, 149, 153, true, true) == kRxWOther);
    assert(rxWhere16(true, 0, 149, 153, false, false) == kRxWOther);
    assert(rxWhere16(true, 149, 149, 153, true, true) == kRxWListenerRoc);
    assert(rxWhere16(true, 149, 149, 153, false, true) == kRxWListenerWin);
    assert(rxWhere16(true, 149, 149, 153, false, false) == kRxWListenerOut);
    assert(rxWhere16(true, 153, 149, 153, true, true) == kRxWStation);
    assert(rxWhere16(true, 6, 149, 153, false, false) == kRxWOther);
    assert(rxWhere16(true, 153, 0, 153, false, false) == kRxWStation);
    const uint8_t us[6] = {0x02, 1, 2, 3, 4, 5}, sta[6] = {0x00, 9, 9, 9, 9, 9}, other[6] = {0x00, 7, 7, 7, 7, 7};
    const uint8_t grp[6] = {0x01, 0, 0x5e, 0, 0, 0xfb};
    assert(rxDst16(us, us, true, sta) == kRxDUs);
    assert(rxDst16(us, us, false, sta) == kRxDOther);
    assert(rxDst16(sta, us, true, sta) == kRxDStation);
    assert(rxDst16(sta, us, true, nullptr) == kRxDOther);
    assert(rxDst16(grp, us, true, sta) == kRxDGroup);
    assert(rxDst16(other, us, true, sta) == kRxDOther);
    // Linux IWL_RX_MPDU_STATUS_SRC_STA_FOUND = BIT(2), IWL_RX_MPDU_STATUS_STA_ID = 0x1f000000
    assert(rxStaFound16(0x4) && !rxStaFound16(0x3));
    assert(rxStaId16(0x03000004) == 3 && rxStaId16(0xff000000) == 0x1f);
}

static void counters() {
    RxDiag16 d;
    memset(&d, 0, sizeof(d));
    d.noteFrame(kRxWStation, kRxDUs, kRxTData, false, true, true, 1, 3, true, 10);
    d.noteFrame(kRxWStation, kRxDUs, kRxTData, true, true, false, 0, 0, true, 20);
    d.noteFrame(kRxWStation, kRxDUs, kRxTMgmt, false, false, false, 0, 0, false, 30);
    d.noteFrame(kRxWListenerRoc, kRxDGroup, kRxTData, false, true, false, 0, 0, true, 40);
    d.noteFrame(kRxWStation, kRxDStation, kRxTData, false, true, true, 3, 0, true, 50);
    d.noteFrame(kRxWCount, kRxDUs, kRxTData, false, true, true, 1, 3, true, 60);   // ignored
    d.noteFrame(kRxWOther, kRxDCount, kRxTData, false, true, true, 1, 3, true, 60); // ignored
    assert(d.frames[kRxWStation] == 4 && d.frames[kRxWListenerRoc] == 1 && d.frames[kRxWOther] == 0);
    assert(d.toUs[kRxWStation][kRxTData][0] == 1 && d.toUs[kRxWStation][kRxTData][1] == 1);
    assert(d.toUs[kRxWStation][kRxTMgmt][0] == 1 && d.toUsTotal(kRxWStation) == 3);
    assert(d.toUsStaFound[kRxWStation] == 1 && d.toUsSta[kRxWStation][1] == 1 && d.toUsSta[kRxWStation][0] == 1);
    assert(d.descMissing == 1 && d.lastToUsUS[kRxWStation] == 30 && d.lastStaId == 0);
    assert(d.fromPeer[kRxWStation][kRxDUs] == 2 && d.fromPeerData[kRxWStation][kRxDUs] == 2);
    assert(d.fromPeer[kRxWStation][kRxDStation] == 1 && d.fromPeer[kRxWListenerRoc][kRxDGroup] == 1);
    d.noteFrame(kRxWOther, kRxDUs, kRxTCtl, false, true, true, 9, 7, false, 70);   // class clamps to 3
    assert(d.toUsSta[kRxWOther][3] == 1 && d.lastStaId == 7);
}

static void decide() {
    assert(rx153MacType(kRx153MacListener) == 2 && rx153MacType(kRx153MacP2pDevice) == 6 && rx153MacType(0) == 2);
    Rx153MacInputs in = {true, true, true, true, true, false, 153, 149};
    assert(rx153MacDecide(in, false, false, false) == Rx153MacWant::Add);
    assert(rx153MacDecide(in, true, true, true) == Rx153MacWant::Keep);
    assert(rx153MacDecide(in, true, false, true) == Rx153MacWant::Remove);   // address changed
    assert(rx153MacDecide(in, true, true, false) == Rx153MacWant::Remove);   // link lost
    Rx153MacInputs x = in;
    x.stationRun = false;
    assert(rx153MacDecide(x, false, false, false) == Rx153MacWant::Off && rx153MacDecide(x, true, true, true) == Rx153MacWant::Remove);
    x = in; x.listenerParked = false; assert(rx153MacDecide(x, true, true, true) == Rx153MacWant::Remove);
    x = in; x.addrApplied = false; assert(rx153MacDecide(x, false, true, true) == Rx153MacWant::Off);
    x = in; x.handleBusy = true; assert(rx153MacDecide(x, false, true, true) == Rx153MacWant::Off);
    x = in; x.mld = false; assert(rx153MacDecide(x, false, true, true) == Rx153MacWant::Off);
    x = in; x.enabled = false; assert(rx153MacDecide(x, true, true, true) == Rx153MacWant::Remove);
    x = in; x.stationChan = 149; assert(rx153MacDecide(x, false, true, true) == Rx153MacWant::Off);   // same channel
    x = in; x.stationChan = 0; assert(rx153MacDecide(x, false, true, true) == Rx153MacWant::Off);
    Rx153MacStats s;
    memset(&s, 0, sizeof(s));
    assert(!s.noteAddResult(0, 0) && s.adds == 1);
    assert(!s.noteAddResult(22, 2) && s.addErrors == 1 && s.lastErr == 22 && s.lastStage == 2);
    assert(!s.noteAddResult(0, 0) && s.failStreak == 0);
    assert(!s.noteAddResult(5, 1) && s.noteAddResult(5, 4) && s.lastStage == 4);
}

int main() {
    classify();
    counters();
    decide();
    printf("awdl_rx_diag16: ok\n");
    return 0;
}
