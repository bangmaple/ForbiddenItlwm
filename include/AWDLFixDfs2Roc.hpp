// awdl13 (opt-in -itlfixdfs2roc, with -itlawdlfixdfs2): fixdfs2 windows put the radio on the listener's channel with
// a firmware remain-on-channel (ROC_CMD, MAC_CONF_GROUP 0x3, command 0xE) on an auxiliary station, as Linux iwlmvm
// does for P2P-Device ROC on firmware whose ROC_CMD is version 4 or newer ("P2P over AUX",
// iwl_mvm_has_p2p_over_aux / iwl_mvm_roc_p2p / iwl_mvm_roc_add_cmd). The BZ -92 firmware has ROC_CMD v4 and
// SESSION_PROTECTION_CMD v2; Linux never sends a P2P_DEVICE_DISCOV session protection to such firmware.
//
// Pure logic only (command layouts, notification decisions, counters), so the host test can check it.
#ifndef AWDLFixDfs2Roc_hpp
#define AWDLFixDfs2Roc_hpp

#include <stddef.h>
#include <stdint.h>
#include <string.h>

namespace ItlAWDL {

enum RocActivity : uint32_t {   // ROC_ACTIVITY_API_E_VER_1
    kRocActivityHotspot = 0,
    kRocActivityP2pDisc = 1,
    kRocActivityP2pTxRx = 2,
    kRocActivityP2pNeg = 3,
    kRocActivityNum = 4,
};

// struct iwl_roc_req_v5 (ROC_CMD_API_S_VER_5; Linux sends this length for versions below 6).
struct RocReqV5 {
    uint32_t action;
    uint32_t activity;
    uint32_t staId;
    uint32_t channel;   // struct iwl_fw_channel_info (CHANNEL_CONFIG_API_S_VER_2, ultra-high-band firmware)
    uint8_t band;
    uint8_t width;
    uint8_t ctrlPos;
    uint8_t reserved0;
    uint8_t nodeAddr[6];
    uint16_t reserved1;
    uint32_t maxDelayTU;
    uint32_t durationTU;
} __attribute__((packed));
static_assert(sizeof(RocReqV5) == 36, "ROC_CMD v5 is 36 bytes");

// struct iwl_roc_req (ROC_CMD_API_S_VER_6): v5 plus interval and repetitions.
struct RocReqV6 {
    RocReqV5 v5;
    uint32_t interval;
    uint8_t repetitions;
    uint8_t reserved2[3];
} __attribute__((packed));
static_assert(sizeof(RocReqV6) == 44, "ROC_CMD v6 is 44 bytes");

// struct iwl_roc_notif (ROC_NOTIF_API_S_VER_1, MAC_CONF_GROUP 0x3, notification 0xF8).
struct RocNotif {
    uint32_t success;
    uint32_t started;
    uint32_t activity;
} __attribute__((packed));
static_assert(sizeof(RocNotif) == 12, "ROC notification is 12 bytes");

// struct iwl_aux_sta_cmd (AUX_STA_CMD_API_S_VER_1, MAC_CONF_GROUP 0x3, command 0xB).
struct AuxStaCmd {
    uint32_t staId;
    uint32_t lmacId;
    uint8_t macAddr[6];
    uint16_t reserved;
} __attribute__((packed));
static_assert(sizeof(AuxStaCmd) == 16, "AUX_STA_CMD is 16 bytes");

constexpr uint32_t kRocActionAdd = 1, kRocActionRemove = 3;   // FW_CTXT_ACTION_ADD / _REMOVE
constexpr uint8_t kRocBand5 = 0, kRocBand24 = 1;              // PHY_BAND_5 / PHY_BAND_24
constexpr uint8_t kRocWidth20 = 0;                            // PHY_VHT_CHANNEL_MODE20

// Linux sends ROC_CMD only from version 3 (hotspot) and puts P2P on it from version 4; this driver knows 4..6.
inline bool rocCmdVersionUsable(unsigned ver) { return ver >= 4 && ver <= 6; }
inline size_t rocCmdLength(unsigned ver) { return ver < 6 ? sizeof(RocReqV5) : sizeof(RocReqV6); }

// The ADD request. Little-endian host (x86_64 kexts), as the rest of the driver assumes for these structs.
inline void buildRocAdd(RocReqV6 *out, uint32_t activity, uint32_t staId, unsigned channel, bool band24,
                        const uint8_t nodeAddr[6], uint32_t maxDelayTU, uint32_t durationTU)
{
    memset(out, 0, sizeof(*out));
    out->v5.action = kRocActionAdd;
    out->v5.activity = activity;
    out->v5.staId = staId;
    out->v5.channel = channel;
    out->v5.band = band24 ? kRocBand24 : kRocBand5;
    out->v5.width = kRocWidth20;
    out->v5.ctrlPos = 0;
    if (nodeAddr)
        memcpy(out->v5.nodeAddr, nodeAddr, 6);
    out->v5.maxDelayTU = maxDelayTU;
    out->v5.durationTU = durationTU;
}

// The REMOVE request names only the activity (Linux iwl_mvm_roc_rm_cmd, iwl_mld_cancel_roc).
inline void buildRocRemove(RocReqV6 *out, uint32_t activity)
{
    memset(out, 0, sizeof(*out));
    out->v5.action = kRocActionRemove;
    out->v5.activity = activity;
}

// What a ROC notification means for the window that requested it.
enum class RocEvent {
    Stale,           // no request outstanding, another activity, or an old firmware generation: ignored
    Started,         // success && started: the radio is on the channel now; TX may go
    FailedStart,     // started without success: the firmware could not schedule it; remove it and close the window
    Ended,           // the ROC that ran ended (its duration, or the firmware cut it); close the window
    EndedUnstarted,  // an end without a successful start: a failure; close the window
};

inline RocEvent rocDecide(bool pending, bool running, uint32_t ourActivity, const RocNotif &n)
{
    if (!pending || n.activity != ourActivity)
        return RocEvent::Stale;
    if (n.started)
        return n.success ? RocEvent::Started : RocEvent::FailedStart;
    return running ? RocEvent::Ended : RocEvent::EndedUnstarted;
}

constexpr unsigned kRocMaxFailStreak = 8;   // in a row: the firmware refuses ROCs here; off for the boot
constexpr unsigned kRocLatBins = 6;         // send -> start: <1, <2, <4, <8, <16, 16+ ms
constexpr unsigned kRocLenBins = 6;         // run length:    <8, <16, <32, <48, <64, 64+ ms

inline unsigned rocLatBin(uint64_t us)
{
    return us < 1000 ? 0 : us < 2000 ? 1 : us < 4000 ? 2 : us < 8000 ? 3 : us < 16000 ? 4 : 5;
}
inline unsigned rocLenBin(uint64_t us)
{
    return us < 8000 ? 0 : us < 16000 ? 1 : us < 32000 ? 2 : us < 48000 ? 3 : us < 64000 ? 4 : 5;
}

// Counters for ITLAWDLFixDfs2Roc, and the fail-streak rule.
struct RocStats {
    uint32_t sent, sendErrors, starts, failedStarts, ends, endsUnstarted, removes, removeErrors, stale;
    uint32_t deadlineCloses;   // windows the host's deadline closed before an end notification
    uint32_t failStreak, maxFailStreak;
    uint32_t lat[kRocLatBins], len[kRocLenBins];
    uint64_t latMaxUS, airUS;
    uint32_t startEarly, startLate;   // start against the planned window start
    uint64_t startLateSumUS, startLateMaxUS;
    // our sync frames through the auxiliary station's queue
    uint32_t txSubmitted, txSubmitErrors, txBusy, txOK, txFailed, txFlushed, txLastFailStatus, flushes, flushErrors;
    // completions on the listener's own queue (link 1) while a ROC ran vs. not
    uint32_t lisDoneIn, lisDoneOut;
    // per window: the first listener-channel frame heard after the ROC start (same 8 ms bins as ITLAWDLWinDiag)
    uint64_t sentUS, plannedStartUS, startUS;

    void noteSent(uint64_t nowUS, uint64_t plannedStart)
    {
        ++sent;
        sentUS = nowUS;
        plannedStartUS = plannedStart;
        startUS = 0;
    }
    // Returns true when the streak just reached the limit.
    bool noteFailure()
    {
        ++failStreak;
        if (failStreak > maxFailStreak)
            maxFailStreak = failStreak;
        return failStreak == kRocMaxFailStreak;
    }
    void noteStarted(uint64_t nowUS)
    {
        ++starts;
        failStreak = 0;
        startUS = nowUS;
        if (sentUS && nowUS >= sentUS) {
            const uint64_t l = nowUS - sentUS;
            ++lat[rocLatBin(l)];
            if (l > latMaxUS)
                latMaxUS = l;
        }
        if (plannedStartUS) {
            if (nowUS <= plannedStartUS) {
                ++startEarly;
            } else {
                const uint64_t late = nowUS - plannedStartUS;
                ++startLate;
                startLateSumUS += late;
                if (late > startLateMaxUS)
                    startLateMaxUS = late;
            }
        }
    }
    // The run (start notification -> end notification or host close) is over.
    void noteRunOver(uint64_t nowUS)
    {
        if (!startUS || nowUS < startUS)
            return;
        const uint64_t l = nowUS - startUS;
        ++len[rocLenBin(l)];
        airUS += l;
        startUS = 0;
    }
    void noteTxDone(bool ok, bool flushed, uint32_t status)
    {
        if (ok) {
            ++txOK;
        } else {
            ++txFailed;
            txLastFailStatus = status;
            if (flushed)
                ++txFlushed;
        }
    }
};

// awdl14 -itlfixdfs2rocdata: the data pump's frames (group and unicast data, never management) go through the aux
// station's queue while a ROC runs, instead of link 1's queue, which the firmware does not serve then.
constexpr uint32_t kRocDataQueueCap = 6;        // data frames the aux queue may hold (sync frames keep 2 more)
constexpr uint64_t kRocDataEndMarginUS = 4000;  // none this close to the window's end
constexpr uint32_t kRocDataMaxUcastFailStreak = 64;   // unicast failures in a row with none ever acknowledged

enum class RocDataRoute : uint8_t {
    Aux,          // into the aux queue
    NotData,      // management (Block Ack) or not the data pump's frame: as before
    NotRunning,   // no ROC running for an open window: as before (the pump holds it outside windows)
    NearEnd,      // too close to the window's end: as before
    Full,         // the aux queue holds kRocDataQueueCap frames: as before
};

inline RocDataRoute rocDataRoute(bool isData, bool isMgmt, bool rocLive, uint64_t nowUS, uint64_t winEndUS,
                                 uint32_t auxQueued)
{
    if (!isData || isMgmt)
        return RocDataRoute::NotData;
    if (!rocLive || !winEndUS)
        return RocDataRoute::NotRunning;
    if (nowUS + kRocDataEndMarginUS >= winEndUS)
        return RocDataRoute::NearEnd;
    if (auxQueued >= kRocDataQueueCap)
        return RocDataRoute::Full;
    return RocDataRoute::Aux;
}

// What a slot of the aux queue carries, for its completion.
enum : uint8_t { kRocSlotSync = 0, kRocSlotGroup = 1, kRocSlotUcast = 2 };

// Unicast data to our AWDL address as heard: where, and whether it was a retransmission.
enum : uint8_t { kRocRxInRoc = 0, kRocRxListenerNoRoc = 1, kRocRxStationChan = 2, kRocRxOther = 3, kRocRxBuckets = 4 };

struct RocDataStats {
    uint32_t routed, submittedUcast, submittedGroup;
    uint32_t notRunning, nearEnd, full, pumpHeld, kicks;
    uint32_t ucastOK, ucastFailed, ucastFlushed, groupOK, groupFailed, groupFlushed;
    uint32_t lastFailStatus, ucastFailStreak, ucastFailStreakMax;
    uint32_t rxFirst[kRocRxBuckets], rxRetry[kRocRxBuckets];

    void noteRoute(RocDataRoute r)
    {
        if (r == RocDataRoute::Aux)
            ++routed;
        else if (r == RocDataRoute::NotRunning)
            ++notRunning;
        else if (r == RocDataRoute::NearEnd)
            ++nearEnd;
        else if (r == RocDataRoute::Full)
            ++full;
    }
    // A data frame's completion. True exactly when the unicast failure streak reaches its limit with no unicast
    // frame ever acknowledged (the caller then turns the route off for the boot).
    bool noteDone(uint8_t kind, bool ok, bool flushed, uint32_t status)
    {
        if (kind == kRocSlotGroup) {
            if (ok)
                ++groupOK;
            else
                ++(flushed ? groupFlushed : groupFailed);
            return false;
        }
        if (kind != kRocSlotUcast)
            return false;
        if (ok) {
            ++ucastOK;
            ucastFailStreak = 0;
            return false;
        }
        if (flushed) {   // cut off at the window's end: not the peer's answer
            ++ucastFlushed;
            return false;
        }
        ++ucastFailed;
        lastFailStatus = status;
        if (++ucastFailStreak > ucastFailStreakMax)
            ucastFailStreakMax = ucastFailStreak;
        return !ucastOK && ucastFailStreak == kRocDataMaxUcastFailStreak;
    }
    void noteRx(uint8_t bucket, bool retry)
    {
        if (bucket >= kRocRxBuckets)
            bucket = kRocRxOther;
        ++(retry ? rxRetry[bucket] : rxFirst[bucket]);
    }
};

// awdl15: unicast on the aux station. In awdl14 every unicast data frame put there stayed outstanding for good: no TX
// response ever came (group data and sync frames completed), and the aux queue jammed behind it. Linux never sends data
// on the aux station either (iwl_mvm_tx_skb_non_sta: management only). So unicast stays on link 1 unless asked.
enum : uint8_t {
    kRocUcastLink1 = 0,   // default: unicast as before (link 1's queue); group data via aux
    kRocUcastAux = 1,     // awdl14's behaviour (now self-healing)
    kRocUcastNoAck = 2,   // via aux as QoS data with the No-Ack policy (group-like for the firmware: no ACK wait)
    kRocUcastModes = 3,
};

// A data frame (fc 0x08 or 0x88) rewritten as QoS data with the No-Ack ack policy, TID 0 (best effort). Returns the
// new length, or 0 when it doesn't apply (not data, too short, protected/4-address, A-MSDU, no room).
inline size_t qosNoAckConvert(const uint8_t *in, size_t len, uint8_t *out, size_t cap)
{
    if (!in || !out || len < 24 || (in[0] != 0x08 && in[0] != 0x88) || (in[1] & 0x03) == 0x03 || (in[1] & 0x40))
        return 0;
    if (in[0] == 0x88) {
        if (len < 26 || cap < len || (in[24] & 0x80))   // A-MSDU present: leave it
            return 0;
        memcpy(out, in, len);
        out[24] = uint8_t((out[24] & ~0x60) | 0x20);
        return len;
    }
    if (cap < len + 2)
        return 0;
    memcpy(out, in, 24);
    out[0] = 0x88;
    out[24] = 0x20;   // TID 0, ack policy No Ack
    out[25] = 0x00;
    memcpy(out + 26, in + 24, len - 24);
    return len + 2;
}

// awdl15 self-heal: the aux queue holds frames and has made no progress (no completion, no first submit into an empty
// queue) for timeoutUS. Then it is flushed and reclaimed.
constexpr uint64_t kRocAuxStallUS = 120000;
inline bool rocAuxStalled(uint32_t queued, uint64_t nowUS, uint64_t lastProgressUS, uint64_t timeoutUS)
{
    return queued > 0 && lastProgressUS && nowUS > lastProgressUS && nowUS - lastProgressUS > timeoutUS;
}
constexpr uint32_t kRocAuxMaxStuckFlushes = 2;   // flushes in a row that left frames outstanding: ROC off

struct RocHealStats {
    uint32_t flushes, flushErrors, flushNoEntry, watchdogs, stuckAfterFlush, stuckStreak;
    uint32_t reclaimed[3];   // by slot kind: sync, group, unicast
    uint32_t lateAfterReclaim;
    // A flush left `left` frames outstanding. True exactly when that has happened kRocAuxMaxStuckFlushes times in a row.
    bool noteFlushResult(uint32_t left)
    {
        if (!left) {
            stuckStreak = 0;
            return false;
        }
        ++stuckAfterFlush;
        return ++stuckStreak == kRocAuxMaxStuckFlushes;
    }
};

}   // namespace ItlAWDL

#endif
