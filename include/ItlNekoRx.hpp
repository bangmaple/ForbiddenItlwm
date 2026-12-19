// wifiperf5 itlaudit 0x800 "nekorx" (and 0x1000 "nekobssid"): AWDL receive without PROMISC on MLD firmware, after
// nekodrop's iwxradio (GPL-2.0, zheznanohana/nekodrop, Bz path, tested on 8086:7740) and kauansilvalopes'
// ForbiddenItlwm meteor-lake-awdl branch (iwx_mld_awdl.h, 8086:7E40):
//   1. the AWDL listener is never promiscuous. Its MAC_CONFIG filter is ACCEPT_CONTROL_AND_MGMT | ACCEPT_GRP |
//      ACCEPT_BEACON: CONTROL_AND_MGMT is what lets AWDL's action frames (a foreign BSSID) through. With PROMISC the
//      firmware hands every ACK to the host and the station's unicast ends in LONG_LIMIT (our stages 40/64/75).
//   2. (0x1000) AWDL's BSSID is on the listener's link only while a receive Block Ack session is open and carried
//      unicast data in the last 3 s: without it the firmware matches none of the peer's A-MPDUs to its station (no
//      Block Ack, Ma); with it always there no AWDL action frame comes in. nekodrop sets it only on Ma; on Bz never.
//   3. an AWDL link is deactivated before its PHY context changes and activated again after (the firmware refuses
//      a PHY change under an active link).
// Plus a guard for the router link: every recovery of -itlawdlinfrarecover backs the filter off to ACCEPT_GRP for
// 60 s; after 3 the filter stays off for the boot (= stage 70). Pure logic, host-tested in tests/itl_nekorx.cpp.
#ifndef ItlNekoRx_hpp
#define ItlNekoRx_hpp

#include <stdint.h>
#include <string.h>

namespace ItlNeko {

// MAC_CONFIG filter_flags (MAC_FILTER_FLAGS_MASK_E_VER_1)
constexpr uint32_t kMldPromisc = 1U << 0, kMldCtlMgmt = 1U << 1, kMldGrp = 1U << 2, kMldBeacon = 1U << 3;
constexpr uint32_t kListenerFilter = kMldCtlMgmt | kMldGrp | kMldBeacon;

// The MLD filter an AWDL MAC gets: never PROMISC.
inline uint32_t mldFilter(uint32_t mld) { return mld & ~kMldPromisc; }

struct Guard {
    static constexpr uint64_t kBackoffUS = 60000000ULL;
    static constexpr unsigned kMaxTrips = 3;
    unsigned trips;
    uint64_t untilUS;
    void trip(uint64_t now) { ++trips; untilUS = now + kBackoffUS; }
    bool filterOn(uint64_t now) const { return trips < kMaxTrips && now >= untilUS; }
};

struct Bssid {
    static constexpr unsigned kStations = 16;
    static constexpr uint64_t kHoldUS = 3000000ULL;
    uint16_t tids[kStations];          // open receive sessions per firmware station, a bit per TID
    uint64_t dataUS;                   // last unicast AWDL data to us, or the last session opened
    int gen;                           // firmware generation the sessions belong to
    void sync(int g) { if (g != gen) { memset(tids, 0, sizeof(tids)); dataUS = 0; gen = g; } }
    void added(unsigned sta, unsigned tid, uint64_t now)
    {
        if (sta < kStations && tid < 16) { tids[sta] = uint16_t(tids[sta] | (1U << tid)); dataUS = now; }
    }
    void removed(unsigned sta, unsigned tid) { if (sta < kStations && tid < 16) tids[sta] = uint16_t(tids[sta] & ~(1U << tid)); }
    void gone(unsigned sta) { if (sta < kStations) tids[sta] = 0; }
    void data(uint64_t now) { dataUS = now; }
    bool any() const { for (unsigned i = 0; i < kStations; ++i) if (tids[i]) return true; return false; }
    bool want(uint64_t now) const { return any() && dataUS && now >= dataUS && now - dataUS < kHoldUS; }
};

// Rule 3. active/phy: per AWDL MAC (link id = MAC id, 0 = the station's, never touched). setActive(mac, on) sends
// the link's LINK_CONFIG MODIFY (mask ACTIVE) and returns an error. Returns the links taken down.
template<class SetActive>
uint32_t release(const bool *active, const int *phy, unsigned macs, int phyId, SetActive &&setActive, int *err)
{
    uint32_t released = 0;
    *err = 0;
    for (unsigned m = macs - 1; m >= 1; --m) {
        if (!active[m] || phy[m] != phyId)
            continue;
        const int e = setActive(m, false);
        if (e) { if (!*err) *err = e; continue; }
        released |= 1U << m;
    }
    return released;
}

template<class SetActive>
int restore(uint32_t released, unsigned macs, SetActive &&setActive)
{
    int err = 0;
    for (unsigned m = 1; m < macs; ++m) {
        if (!(released & (1U << m)))
            continue;
        const int e = setActive(m, true);
        if (e && !err)
            err = e;
    }
    return err;
}

// wifiperf5e: itlnekovar values that put the listener on the station's channel (no own channel, no ROC).
inline bool sharedVariant(uint32_t v) { return v >= 9 && v <= 11; }
// wifiperf5i variant 12: the GO sits on 2.4 GHz channel 6 (as Owly's AX211 GO; 5 GHz GO activation asserted fw 92);
// wanted unless the station itself is on 6.
inline bool goWantsOwn(unsigned stationCh) { return stationCh && stationCh != 6; }

// wifiperf5c diagnostics: what a received 802.11 frame is (index into the ch149 counters).
enum : unsigned { kRxBeacon, kRxProbeReq, kRxProbeResp, kRxAwdlAction, kRxOtherAction, kRxOtherMgmt, kRxCtrl,
                  kRxGroupData, kRxUcastUs, kRxUcastOther, kRxKinds };
inline unsigned rxKind(const uint8_t *f, size_t n, const uint8_t *ours)
{
    const unsigned type = (f[0] >> 2) & 3, sub = f[0] >> 4;
    if (type == 1)
        return kRxCtrl;
    if (type == 0) {
        if (sub == 8) return kRxBeacon;
        if (sub == 4) return kRxProbeReq;
        if (sub == 5) return kRxProbeResp;
        if (sub == 13 || sub == 14) {   // action / action no-ack: category 127, Apple OUI 00:17:f2
            if (n >= 28 && f[24] == 127 && f[25] == 0x00 && f[26] == 0x17 && f[27] == 0xf2)
                return kRxAwdlAction;
            return kRxOtherAction;
        }
        return kRxOtherMgmt;
    }
    if (f[4] & 1)
        return kRxGroupData;
    return ours && n >= 10 && !memcmp(f + 4, ours, 6) ? kRxUcastUs : kRxUcastOther;
}
// A3 is a BSSID: management frames, and data with ToDS = FromDS = 0.
inline bool hasBssid(const uint8_t *f, size_t n)
{
    const unsigned type = (f[0] >> 2) & 3;
    return n >= 22 && (type == 0 || (type == 2 && !(f[1] & 3)));
}

} // namespace ItlNeko

#endif
