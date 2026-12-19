// awdl24 (opt-in -itlawdlnarrow, with -itlawdlfixdfs2): while the parked listener's windows run on a channel inside
// the station's 40/80 MHz channel (ITLAWDLCoexOverlap 1: 149 in 153/80), the station drops to 20 MHz on its own
// primary, and tells the AP with a VHT Operating Mode Notification (802.11-2020 9.6.22.4 / 9.4.1.53) so the AP stops
// sending it wider frames; 30 s after the windows stop (macOS AWDL off, listener shared or gone), the station widens
// again (second notification). Evidence (16:59 boot): only switching fixdfs2 off brought the router link back.
// On MLD firmware the station's width lives in its PHY context (PHY_CONTEXT_CMD MODIFY, Linux iwl_mld_change_chanctx;
// STA_CONFIG has no bandwidth) and its rate control (TLC_MNG_CONFIG max_ch_width, Linux link_sta bandwidth).
// Pure logic, host-tested.
#ifndef AWDLNarrow24_hpp
#define AWDLNarrow24_hpp

#include <stddef.h>
#include <stdint.h>

namespace ItlAWDL {

enum OmnWidth24 : uint8_t { kOmn20 = 0, kOmn40 = 1, kOmn80 = 2, kOmn160 = 3 };

// The action frame body (after the 24-byte header): category VHT (21), action Operating Mode Notification (2), the
// Operating Mode field: bits 0-1 channel width, bit 2 160/80+80 BW, bit 3 no LDPC, bits 4-6 Rx NSS - 1, bit 7 Rx NSS
// type (0). Returns the length (3) or 0.
inline size_t buildOmnBody24(uint8_t *out, size_t cap, uint8_t width, unsigned rxNss)
{
    if (!out || cap < 3 || width > kOmn160 || rxNss < 1 || rxNss > 8)
        return 0;
    out[0] = 21;
    out[1] = 2;
    out[2] = uint8_t((width & 3) | (width == kOmn160 ? 0x04 : 0) | ((rxNss - 1) & 7) << 4);
    return 3;
}

// 802.11 channel width (net80211 IEEE80211_CHAN_WIDTH_*: 0 20 no-HT, 1 20, 2 40, 3 80, 4 80+80, 5 160, 6.. narrower) to the OMN code.
inline uint8_t omnWidthFor24(uint8_t chw)
{
    return chw == 4 || chw == 5 ? kOmn160 : chw == 3 ? kOmn80 : chw == 2 ? kOmn40 : kOmn20;   // 5/10 MHz, S1G: 20
}

enum class NarrowAct24 : uint8_t { None, Narrow, Restore };

struct Narrow24 {
    static constexpr uint64_t kRestoreIdleUS = 30000000;   // windows stopped this long: wide again
    static constexpr unsigned kMaxErrors = 3;              // command failures before it gives up for the boot
    bool narrow;           // the station is at 20 MHz now (as far as the driver asked)
    bool off;              // given up for the boot
    uint64_t lastEngagedUS;
    uint32_t narrows, restores, errors, skippedNotWide;
    // enabled: the flag; run: associated; engaged: fixdfs2 windows may run now (listener parked on its own channel,
    // macOS AWDL on); overlap: the listener's channel is inside the station's channel (ITLAWDLCoexOverlap 1);
    // wide: the station's channel is 40 MHz or more.
    NarrowAct24 decide(uint64_t now, bool enabled, bool run, bool engaged, bool overlap, bool wide)
    {
        if (!run) {
            narrow = false;          // a new association starts at its own width
            lastEngagedUS = 0;
            return NarrowAct24::None;
        }
        if (!narrow) {
            if (!enabled || off || !engaged || !overlap)
                return NarrowAct24::None;
            if (!wide) {
                ++skippedNotWide;
                return NarrowAct24::None;
            }
            lastEngagedUS = now;
            return NarrowAct24::Narrow;
        }
        if (!enabled || off)
            return NarrowAct24::Restore;
        if (engaged && overlap) {
            lastEngagedUS = now;
            return NarrowAct24::None;
        }
        return now - lastEngagedUS >= kRestoreIdleUS ? NarrowAct24::Restore : NarrowAct24::None;
    }
    void noteResult(NarrowAct24 a, bool ok)
    {
        if (a == NarrowAct24::None)
            return;
        if (!ok) {
            if (++errors >= kMaxErrors)
                off = true;
            return;
        }
        if (a == NarrowAct24::Narrow) {
            narrow = true;
            ++narrows;
        } else {
            narrow = false;
            ++restores;
        }
    }
};

} // namespace ItlAWDL

#endif
