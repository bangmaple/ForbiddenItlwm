// awdl16 (opt-in, with -itlawdlfixdfs2):
//  -itlawdlrxdiag       where frames to our AWDL address (and frames from known peers) are heard: by channel and
//                       window state, frame type, first/retry, and the station the firmware matched (RX_MPDU status
//                       SRC_STA_FOUND / STA_ID). Passive counters only.
//  itlawdlrx153mac=1|2  a second receive context for the AWDL address on the station's channel: MAC 2 / link 2 on
//                       the station's PHY 0, LISTENER (1) or P2P_DEVICE (2), address = awdl0's, no promiscuous
//                       receive. Outside fixdfs2 windows link 1 (the listener) is parked, so on the station's channel
//                       the only receive context is the station's own link 0 (BSS_STA, its own address, group frames
//                       only): unicast a peer sends to awdl0 in its station-channel slots is dropped by the firmware's
//                       address filter and never acknowledged.
//
// Pure logic only (classification, counters, the add/remove decision), so the host test can check it.
#ifndef AWDLRxDiag16_hpp
#define AWDLRxDiag16_hpp

#include <stddef.h>
#include <stdint.h>
#include <string.h>

namespace ItlAWDL {

// Where a frame was heard.
enum RxWhere16 : uint8_t {
    kRxWListenerRoc = 0,   // the listener's channel, a ROC running
    kRxWListenerWin = 1,   // the listener's channel, a fixdfs2 window open without ROC (link 1 active)
    kRxWListenerOut = 2,   // the listener's channel, no window (should not happen while parked)
    kRxWStation = 3,       // the station's channel (different from the listener's)
    kRxWOther = 4,         // anything else, or no valid channel
    kRxWCount = 5,
};

// Whom a frame was for.
enum RxDst16 : uint8_t {
    kRxDUs = 0,        // our AWDL address
    kRxDGroup = 1,     // group address
    kRxDStation = 2,   // the station's own address
    kRxDOther = 3,
    kRxDCount = 4,
};

enum RxType16 : uint8_t { kRxTMgmt = 0, kRxTCtl = 1, kRxTData = 2, kRxTCount = 3 };

inline uint8_t rxWhere16(bool chanValid, unsigned chan, unsigned listenerChan, unsigned stationChan, bool rocRunning,
                         bool winOpen)
{
    if (!chanValid || !chan)
        return kRxWOther;
    if (listenerChan && chan == listenerChan)
        return rocRunning ? kRxWListenerRoc : winOpen ? kRxWListenerWin : kRxWListenerOut;
    if (stationChan && chan == stationChan)
        return kRxWStation;
    return kRxWOther;
}

inline uint8_t rxDst16(const uint8_t *addr1, const uint8_t *ours, bool oursKnown, const uint8_t *station)
{
    if (addr1[0] & 1)
        return kRxDGroup;
    if (oursKnown && !memcmp(addr1, ours, 6))
        return kRxDUs;
    if (station && !memcmp(addr1, station, 6))
        return kRxDStation;
    return kRxDOther;
}

// RX_MPDU_RES status word (struct iwl_rx_mpdu_desc.status): bit 2 SRC_STA_FOUND, bits 24..28 STA_ID.
inline bool rxStaFound16(uint32_t status) { return (status & 0x4U) != 0; }
inline uint8_t rxStaId16(uint32_t status) { return uint8_t((status >> 24) & 0x1fU); }

struct RxDiag16 {
    uint32_t frames[kRxWCount];                       // every frame heard, by where
    uint32_t toUs[kRxWCount][kRxTCount][2];           // addr1 = our AWDL address: [where][type][retry]
    uint32_t toUsStaFound[kRxWCount];                 // ... with SRC_STA_FOUND set
    uint32_t toUsSta[kRxWCount][4];                   // ... matched station: [where][0 none, 1 peer slot, 2 listener, 3 other]
    uint32_t fromPeer[kRxWCount][kRxDCount];          // addr2 = a known peer: [where][dst]
    uint32_t fromPeerData[kRxWCount][kRxDCount];      // ... data frames only
    uint32_t descMissing;                             // frames released from a reorder buffer (no descriptor info)
    uint64_t lastToUsUS[kRxWCount];
    uint8_t lastStaId;

    // staClass: 0 no station, 1 a peer slot's station, 2 the listener's station, 3 another station
    void noteFrame(uint8_t where, uint8_t dst, uint8_t type, bool retry, bool descValid, bool staFound,
                   uint8_t staClass, uint8_t staId, bool fromKnownPeer, uint64_t now)
    {
        if (where >= kRxWCount || dst >= kRxDCount)
            return;
        ++frames[where];
        if (dst == kRxDUs && type < kRxTCount) {
            ++toUs[where][type][retry ? 1 : 0];
            lastToUsUS[where] = now;
            if (!descValid) {
                ++descMissing;
            } else {
                if (staFound)
                    ++toUsStaFound[where];
                ++toUsSta[where][staClass < 4 ? staClass : 3];
                lastStaId = staId;
            }
        }
        if (fromKnownPeer) {
            ++fromPeer[where][dst];
            if (type == kRxTData)
                ++fromPeerData[where][dst];
        }
    }
    uint32_t toUsTotal(uint8_t where) const
    {
        uint32_t n = 0;
        for (unsigned t = 0; t < kRxTCount; ++t)
            n += toUs[where][t][0] + toUs[where][t][1];
        return n;
    }
};

// itlawdlrx153mac: the second receive context's modes.
enum Rx153MacMode : uint8_t { kRx153MacOff = 0, kRx153MacListener = 1, kRx153MacP2pDevice = 2, kRx153MacModes = 3 };
inline uint32_t rx153MacType(uint8_t mode)   // FW_MAC_TYPE_* (fw/api/mac-cfg.h)
{
    return mode == kRx153MacP2pDevice ? 6U : 2U;
}

// Whether the station-channel receive context should exist now.
struct Rx153MacInputs {
    bool enabled;          // mode set and not off for the boot
    bool mld;              // MLD firmware API
    bool stationRun;       // the station is associated (RUN)
    bool listenerParked;   // fixdfs2 engaged and the listener parked on its own channel
    bool addrApplied;      // macOS's AWDL address is in the listener's MAC context
    bool handleBusy;       // MAC 2 belongs to another feature (-itlschedhandle)
    unsigned stationChan;
    unsigned listenerChan;
};
enum class Rx153MacWant { Off, Add, Keep, Remove };
inline Rx153MacWant rx153MacDecide(const Rx153MacInputs &in, bool added, bool addrMatches, bool linkOnStationPhy)
{
    const bool want = in.enabled && in.mld && in.stationRun && in.listenerParked && in.addrApplied && !in.handleBusy &&
        in.stationChan && in.stationChan != in.listenerChan;
    if (!added)
        return want ? Rx153MacWant::Add : Rx153MacWant::Off;
    if (!want || !addrMatches || !linkOnStationPhy)
        return Rx153MacWant::Remove;   // a stale address or a lost link is removed; the next tick adds it again
    return Rx153MacWant::Keep;
}

struct Rx153MacStats {
    uint32_t adds, removes, addErrors, removeErrors, readdsForAddr, lostLink, lastErr;
    uint8_t lastStage;   // 1 MAC, 2 link add, 3 link point, 4 link activate
    uint8_t failStreak;
    // Two failed adds in a row turn it off for the boot.
    bool noteAddResult(int err, uint8_t stage)
    {
        if (!err) {
            ++adds;
            failStreak = 0;
            return false;
        }
        ++addErrors;
        lastErr = uint32_t(err);
        lastStage = stage;
        return ++failStreak >= 2;
    }
};

} // namespace ItlAWDL

#endif
