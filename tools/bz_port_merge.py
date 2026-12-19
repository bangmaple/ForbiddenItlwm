#!/usr/bin/env python3
"""Hand merges of AirportBZ's BZ (0x7740) hal changes that do not apply as a
patch on ForbiddenItlwm (AWDL code sits in the same places).

Run after: git apply --reject <AirportBZ hal diff vs itlwm 83c423e>
Each replacement must match exactly once; the script stops otherwise.
Diagnostics-only hunks (setProperty from the RX path, scan timers,
ItlwmNewState, ...) are intentionally left out."""
import re
import sys
from pathlib import Path

P = Path(__file__).resolve().parents[1] / 'itlwm/hal_iwx/ItlIwx.cpp'
s = P.read_text()


def rep(tag, a, b):
    """Replace exactly one match of a; blank lines in a match any whitespace."""
    global s
    rx = '\n'.join('[ \t]*' if not l.strip() else re.escape(l)
                   for l in a.split('\n'))
    hits = list(re.finditer(rx, s))
    if len(hits) != 1:
        sys.exit(f'{tag}: expected 1 match, found {len(hits)}')
    m = hits[0]
    s = s[:m.start()] + b + s[m.end():]


# 1. Boot-check headers and BZ PCI interrupt-mode recorder.
rep('includes', '''extern bool itlAWDLDefaults();
#include <linux/types.h>
''', '''extern bool itlAWDLDefaults();
#include "ItlStartupDiagnostics.hpp"
#include "iwx_boot_checks.h"
#include <linux/types.h>

/* Retained timestamps; no allocation or property publication in IRQ actions. */
static uint64_t iwx_boot_time_ns()
{
    uint64_t now;
    absolutetime_to_nanoseconds(mach_absolute_time(), &now);
    return now;
}

static void iwx_bz_record_pci_irq_mode(struct iwx_softc *sc, bool before_fw)
{
    /* IOKit's PCIMessaged type alone does not distinguish MSI from MSI-X.
     * Read the PCI capability controls; never change OS-owned routing here. */
    const int caps[] = { PCI_CAP_MSI, PCI_CAP_MSIX };
    const char *before_names[] = { "ItlwmBootPreRomMsiCapability", "ItlwmBootPreRomMsixCapability" };
    const char *after_names[] = { "ItlwmBootEndMsiCapability", "ItlwmBootEndMsixCapability" };
    for (unsigned i = 0; i < 2; i++) {
        int offset = 0;
        const char *name = before_fw ? before_names[i] : after_names[i];
        if (pci_get_capability(sc->sc_pct, sc->sc_pcitag, caps[i], &offset, NULL))
            sc->sc_pcitag->setProperty(name,
                static_cast<UInt32>(pci_conf_read(sc->sc_pct, sc->sc_pcitag, offset)), 32);
        else
            sc->sc_pcitag->removeProperty(name);
    }
}
''')

# 2. BZ RX ring must be ready before the ROM can post completions.
rep('rx_init', '''    IWX_WRITE_1(sc, IWX_CSR_INT_COALESCING, awdlIntCoalescing);

    /*
     * We don't configure the RFH; the firmware will do that.
     * Rx descriptors are set when firmware sends an ALIVE interrupt.
     */''', '''    IWX_WRITE_1(sc, IWX_CSR_INT_COALESCING, awdlIntCoalescing);

    if (sc->sc_device_family == IWX_DEVICE_FAMILY_BZ) {
        /* Prepare host-owned state before ROM can publish completions. */
        iwx_reset_rx_ring(sc, &sc->rxq);
        for (int i = 0; i < sc->rxq.count - 1; i++)
            iwx_update_rx_desc(sc, &sc->rxq, i, i);
    }

    /*
     * We don't configure the RFH; the firmware will do that.
     * BZ descriptors are submitted at ALIVE without resetting DMA state.
     * Older families also populate their descriptors at ALIVE.
     */''')

# 3. PHY_CONTEXT_CMD v4/v5 use the v3 layout (BZ -92 reports v4+).
rep('phy_ver', '''    if (iwx_lookup_cmd_ver(sc, IWX_LONG_GROUP, IWX_PHY_CONTEXT_CMD) == 3)
        return iwx_phy_ctxt_cmd_v3(sc, ctxt, chains_static,
                                   chains_dynamic, action, apply_time);
''', '''    const uint8_t phy_ver = iwx_lookup_cmd_ver(sc, IWX_LONG_GROUP,
                                                IWX_PHY_CONTEXT_CMD);
    if (phy_ver >= 3 && phy_ver <= 5)
        return iwx_phy_ctxt_cmd_v3(sc, ctxt, chains_static,
                                   chains_dynamic, action, apply_time);
    if (phy_ver >= 6 && phy_ver != IWX_FW_CMD_VER_UNKNOWN)
        return EINVAL;
''')

# 4. Synchronous host commands wait HOST_COMPLETE_TIMEOUT (2 s, Linux) via
#    iwx_gate_sleep; keep ForbiddenItlwm's crash-recovery timeout accounting.
rep('cmd_wait', '''        clock_interval_to_deadline(1, kSecondScale,
            reinterpret_cast<uint64_t *>(&deadline));
        while (generation == sc->sc_generation &&
            (txdata->flags & IWX_TXDATA_FLAG_CMD_PENDING)) {
            int result = getMainCommandGate()->commandSleep(desc, deadline, THREAD_UNINT);
            if (result != THREAD_AWAKENED) {
                if (txdata->flags & IWX_TXDATA_FLAG_CMD_PENDING) {
                    err = (result == THREAD_TIMED_OUT) ? EWOULDBLOCK : EINTR;
                    if (itlFwCrashRec && result == THREAD_TIMED_OUT) {''', '''        /* Linux waits HOST_COMPLETE_TIMEOUT; OpenBSD waited one second. */
        uint32_t budget = IWX_HOST_COMPLETE_TIMEOUT_MS;
        (void)deadline;
        while (generation == sc->sc_generation &&
            (txdata->flags & IWX_TXDATA_FLAG_CMD_PENDING)) {
            int werr = iwx_gate_sleep(sc, desc, &budget, IWX_GATE_WAIT_CMD);
            if (werr) {
                if (txdata->flags & IWX_TXDATA_FLAG_CMD_PENDING) {
                    err = werr;
                    if (itlFwCrashRec && werr == EWOULDBLOCK) {''')

# 5. MLD (BZ) TX parameters for frames to the AP (infrastructure only;
#    AWDL runs in monitor mode and keeps its own rate rules below).
rep('tx_params', '''    *flags = 0;
    static const int awdlRateIndexes[ItlAWDL::kLegacyRateTop + 1] =''', '''    *flags = 0;
    if (iwx_use_mld_api(sc) && ic->ic_opmode == IEEE80211_M_STA &&
        (sc->sc_flags & IWX_FLAG_STA_ACTIVE) &&
        !IEEE80211_IS_MULTICAST(wh->i_addr1) &&
        IEEE80211_ADDR_EQ(wh->i_addr1, in->in_macaddr) &&
        (type != IEEE80211_FC0_TYPE_DATA || !ni->ni_port_valid)) {
        /* Linux iwl_mvm_set_tx_params(): firmware rate selection, high priority. */
        *flags |= IWX_TX_FLAGS_HIGH_PRI;
        *rate_n_flags = 0;
        return &iwx_rates[min_ridx];
    }
    static const int awdlRateIndexes[ItlAWDL::kLegacyRateTop + 1] =''')

# 6. MLD firmware runs TX BA itself; each TID needs its own queue, and data
#    before the port opens (EAPOL) stays on the management queue.
rep('tx_qid', '''            ba->ba_state == IEEE80211_BA_AGREED) {
            qid = sc->sc_tid_data[tid].qid;
        }
    }
''', '''            ba->ba_state == IEEE80211_BA_AGREED) {
            qid = sc->sc_tid_data[tid].qid;
        }
        if (iwx_use_mld_api(sc) && ic->ic_opmode == IEEE80211_M_STA &&
            tid < IWX_MAX_TID_COUNT &&
            !IEEE80211_IS_MULTICAST(wh->i_addr1) &&
            type == IEEE80211_FC0_TYPE_DATA &&
            subtype != IEEE80211_FC0_SUBTYPE_NODATA) {
            if (!ni->ni_port_valid) {
                ++sc->sc_preauth_mgmtq;
            } else if (sc->sc_tid_data[tid].qid > 0 &&
                sc->sc_tid_data[tid].qid != IWX_INVALID_QUEUE)
                qid = sc->sc_tid_data[tid].qid;
            else if (!((sc->sc_mld_txq_pending | sc->sc_mld_txq_failed) &
                       (1 << tid))) {
                sc->sc_mld_txq_pending |= 1 << tid;
                iwx_add_task(sc, systq, &sc->ba_task);
            }
        }
    }
''')

# 7. Scan channel list for SCAN_REQ_UMAC v12..v17.
rep('scan_chan_head', '''    uint8_t nchan;

    for (nchan = 0, c = &ic->ic_channels[1];
         c <= &ic->ic_channels[IEEE80211_CHAN_MAX] &&
         nchan < sc->sc_capa_n_scan_channels;
         c++) {''', '''    uint8_t nchan;
    uint8_t scan_ver = iwx_lookup_cmd_ver(sc, IWX_LONG_GROUP, IWX_SCAN_REQ_UMAC);
    unsigned int max_channels = sc->sc_capa_n_scan_channels;

    /* Fixed-size UMAC requests from v12 onward have only 67 slots. */
    if (scan_ver >= 12 && scan_ver != IWX_FW_CMD_VER_UNKNOWN &&
        max_channels > IWX_SCAN_MAX_NUM_CHANS_V3)
        max_channels = IWX_SCAN_MAX_NUM_CHANS_V3;

    for (nchan = 0, c = &ic->ic_channels[1];
         c <= &ic->ic_channels[IEEE80211_CHAN_MAX] &&
         nchan < max_channels;
         c++) {''')
rep('scan_chan_band', '''#endif

        channel_num = ieee80211_mhz2ieee(c->ic_freq, 0);
        if (isset(sc->sc_ucode_api,
                  IWX_UCODE_TLV_API_SCAN_EXT_CHAN_VER)) {
            chan->v2.channel_num = channel_num;
            if (IEEE80211_IS_CHAN_2GHZ(c))
                chan->v2.band = IWX_PHY_BAND_24;
            else
                chan->v2.band = IWX_PHY_BAND_5;
            chan->v2.iter_count = 1;''', '''#endif
        /* No 6 GHz representation here; don't mislabel it as 5 GHz in v17. */
        if (scan_ver == 17 && !IEEE80211_IS_CHAN_2GHZ(c) &&
            !IEEE80211_IS_CHAN_5GHZ(c))
            continue;

        channel_num = ieee80211_mhz2ieee(c->ic_freq, 0);
        chan->flags = 0;
        if ((scan_ver >= 14 && scan_ver != IWX_FW_CMD_VER_UNKNOWN) ||
            isset(sc->sc_ucode_api, IWX_UCODE_TLV_API_SCAN_EXT_CHAN_VER)) {
            chan->v2.channel_num = channel_num;
            const uint8_t band = IEEE80211_IS_CHAN_2GHZ(c) ?
                IWX_PHY_BAND_24 : IWX_PHY_BAND_5;
            if (scan_ver == 17)
                chan->flags = htole32((uint32_t)band << IWX_CHAN_CFG_FLAGS_BAND_POS);
            else
                chan->v2.band = band;
            chan->v2.iter_count = 1;''')
rep('scan_chan_ssid', '''        if (n_ssids != 0 && !bgscan)
#endif
            chan->flags = htole32(1 << 0); /* select SSID 0 */
#ifndef AIRPORT_WCL
        if (nativeScan.pending)
            chan->flags = htole32(ItlNativeScan::ssidMask(nativeScan.request));
#endif''', '''        if (n_ssids != 0 && !bgscan)
#endif
            chan->flags |= htole32(1 << 0); /* select SSID 0 */
#ifndef AIRPORT_WCL
        if (nativeScan.pending)
            chan->flags = (chan->flags & ~htole32(0xffffu)) |
                htole32(ItlNativeScan::ssidMask(nativeScan.request) & 0xffffu);
#endif''')

# 8. Scan v14 request also serves v17 (same packed size); dispatcher.
rep('scan_v14_head', '''iwx_umac_scan_v14(struct iwx_softc *sc, int bgscan)
{
    XYLog("%s\\n", __FUNCTION__);''', '''iwx_umac_scan_v14_and_above(struct iwx_softc *sc, int bgscan, uint8_t scan_ver)
{
    static_assert(sizeof(struct iwx_scan_req_umac_v14) ==
                  sizeof(struct iwx_scan_req_umac_v17),
                  "scan v14/v17 packed request sizes differ");
    static_assert(sizeof(struct iwx_scan_channel_cfg_umac) == 8,
                  "scan channel configuration must be eight bytes");
    static_assert(__builtin_offsetof(struct iwx_scan_channel_cfg_umac, v2.band) == 5,
                  "scan v17 PSD byte must follow channel number");
    static_assert(sizeof(struct iwx_scan_general_params_v10) == 36,
                  "scan general parameters v10/v11 must be 36 bytes");
    XYLog("%s\\n", __FUNCTION__);''')
rep('scan_v14_timing', '''    struct iwx_scan_channel_params_v6 *cp;
#ifdef AIRPORT_WCL
    const auto timing = AirportWCL::scanTiming(ic->ic_wcl_scan_away_time_ms, bgscan,
        isset(sc->sc_ucode_api, IWX_UCODE_TLV_API_FRAGMENTED_SCAN), itlScanMaxOutTU);
    const uint32_t timeout = htole32(timing.suspendTU);
    const uint32_t maxOut = htole32(timing.maxOutTU);
#else''', '''    struct iwx_scan_channel_params_v6 *cp;
#ifdef AIRPORT_WCL
    auto timing = AirportWCL::scanTiming(ic->ic_wcl_scan_away_time_ms, bgscan,
        isset(sc->sc_ucode_api, IWX_UCODE_TLV_API_FRAGMENTED_SCAN), itlScanMaxOutTU);
    uint32_t suspendTU = timing.suspendTU;
    if (bgscan && iwx_use_mld_api(sc)) {
        /* Linux v6.11 scan_timing (AirportBZ): WILD 30/120 TU at low load,
         * FRAGMENTED 95/44 only when short excursions are needed. */
        const bool fragmented =
            isset(sc->sc_ucode_api, IWX_UCODE_TLV_API_FRAGMENTED_SCAN) &&
            ic->ic_wcl_scan_away_time_ms != 0 &&
            ic->ic_wcl_scan_away_time_ms <= 45;
        timing.maxOutTU = fragmented ? 44 : 120;
        timing.fragmented = fragmented;
        suspendTU = fragmented ? 95 : 30;
    }
    const uint32_t timeout = htole32(suspendTU);
    const uint32_t maxOut = htole32(timing.maxOutTU);
#else''')
rep('scan_v14_flags', '''#endif
    req->scan_params.general_params.flags = gen_flags;

    general_params->adwell_default_social_chn =''', '''#endif
    req->scan_params.general_params.flags = htole16(gen_flags);
    /* v15+ names this byte flags2; none of its optional features are used. */
    if (scan_ver >= 15)
        general_params->reserved1 = 0;

    general_params->adwell_default_social_chn =''')
rep('scan_dispatch', '''    uint8_t scan_ver = iwx_lookup_cmd_ver(sc, IWX_LONG_GROUP, IWX_SCAN_REQ_UMAC);

    if (scan_ver == 12)
        return iwx_umac_scan_v12(sc, bgscan);
    else if (scan_ver == 14)
        return iwx_umac_scan_v14(sc, bgscan);
''', '''    uint8_t scan_ver = iwx_lookup_cmd_ver(sc, IWX_LONG_GROUP, IWX_SCAN_REQ_UMAC);
    sc->sc_pcitag->setProperty("ItlwmScanVer", static_cast<UInt32>(scan_ver), 32);

    if (scan_ver == 12)
        return iwx_umac_scan_v12(sc, bgscan);
    else if (scan_ver == 14 || scan_ver == 17)
        return iwx_umac_scan_v14_and_above(sc, bgscan, scan_ver);
    else if (scan_ver >= 15 && scan_ver != IWX_FW_CMD_VER_UNKNOWN) {
        XYLog("%s: unsupported scan command version %u\\n", DEVNAME(sc), scan_ver);
        return EINVAL;
    }
''')

# 9. ALIVE notification v6 (BZ -92) carries IMR info after the v5 layout.
rep('alive_v6', '''                    SYNC_RESP_STRUCT(resp5, pkt, struct iwx_alive_resp_v5 *);
''', '''                    if (notif_ver == 6) {
                        SYNC_RESP_STRUCT(resp6, pkt, struct iwx_alive_resp_v6 *);
                        resp5 = (struct iwx_alive_resp_v5 *)resp6;
                    } else {
                        SYNC_RESP_STRUCT(resp5, pkt, struct iwx_alive_resp_v5 *);
                    }
''')

# 10. PNVM init-complete status, read by the BZ PNVM load path.
a = '''                    XYLog("PNVM complete notification received with status 0x%0x\\n", le32toh(pnvm_ntf->status));'''
rep('pnvm_status', a, '''                    /* ISR: plain store only, the load path publishes the value. */
                    sc->sc_pnvm_status = le32toh(pnvm_ntf->status);
''' + a)

# 11. git apply puts the v14/v17 flags2 hunk into scan v12 (identical
#     context); v12 has no scan_ver. Undo it there only.
v12 = s.index('\niwx_umac_scan_v12(struct iwx_softc *sc, int bgscan)\n')
v12_end = s.index('\n}\n', v12)
body = s[v12:v12_end]
flags2 = '''    /* v15+ names this byte flags2. The current scan uses none of its
     * optional P2P GO, 6 GHz antenna, or channel-survey features. */
    if (scan_ver >= 15)
        general_params->reserved1 = 0;
'''
if body.count(flags2) != 1:
    sys.exit('v12_flags2: expected 1 match in scan v12')
s = s[:v12] + body.replace(flags2, '') + s[v12_end:]

# 12. Scan-end diagnostics read AirportBZ-only net80211 counters.
for key in ('ic_wcl_bss_seen', 'ic_wcl_bss_ok', 'ic_wcl_bss_des_found',
            'ic_wcl_bss_des_fail', 'ic_wcl_bss_des_ssidlen'):
    lines = [l for l in s.split('\n') if key in l]
    if len(lines) != 1:
        sys.exit(f'{key}: expected 1 line, found {len(lines)}')
    s = s.replace(lines[0] + '\n', '')

P.write_text(s)
print('bz_port_merge: all merges applied')
