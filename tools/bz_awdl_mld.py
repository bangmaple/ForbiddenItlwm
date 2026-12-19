#!/usr/bin/env python3
"""AWDL on MLD (BZ) firmware, step 1: monitor/listener base.
Follows Linux v6.12 mvm/mld-mac.c (listener MAC) and mld-sta.c (snif sta):
MAC_CONFIG type LISTENER, LINK_CONFIG add+activate, STA_CONFIG BCAST_MGMT
station on IWX_MONITOR_STA_ID; the existing AWDL queue code then allocates
the monitor queue through iwx_tvqm_enable_txq (SCD_QUEUE_CONFIG on MLD).
Run after bz_port_merge.py. Exactly-one-match replacements."""
import re, sys
from pathlib import Path
P = Path(__file__).resolve().parents[1] / 'itlwm/hal_iwx/ItlIwx.cpp'
H = Path(__file__).resolve().parents[1] / 'itlwm/hal_iwx/ItlIwx.hpp'
s = P.read_text()
def rep(tag, a, b):
    global s
    rx = '\n'.join('[ \t]*' if not l.strip() else re.escape(l) for l in a.split('\n'))
    hits = list(re.finditer(rx, s))
    if len(hits) != 1: sys.exit(f'{tag}: expected 1 match, found {len(hits)}')
    m = hits[0]; s = s[:m.start()] + b + s[m.end():]

# 1. Listener MAC in monitor mode (Linux iwl_mvm_mld_mac_ctxt_cmd_listener).
rep('mac_listener', '''    if (action != IWX_FW_CTXT_ACTION_REMOVE) {
        cmd.mac_type = htole32(IWX_FW_MAC_TYPE_BSS_STA);
        IEEE80211_ADDR_COPY(cmd.local_mld_addr, ic->ic_myaddr);''', '''    if (action != IWX_FW_CTXT_ACTION_REMOVE &&
        ic->ic_opmode == IEEE80211_M_MONITOR) {
        cmd.mac_type = htole32(IWX_FW_MAC_TYPE_LISTENER);
        IEEE80211_ADDR_COPY(cmd.local_mld_addr, ic->ic_myaddr);
        cmd.filter_flags = htole32(IWX_MAC_CFG_FILTER_PROMISC |
            IWX_MAC_CFG_FILTER_ACCEPT_CONTROL_AND_MGMT |
            IWX_MAC_CFG_FILTER_ACCEPT_BEACON |
            IWX_MAC_CFG_FILTER_ACCEPT_PROBE_REQ |
            IWX_MAC_CFG_FILTER_ACCEPT_GRP);
    } else if (action != IWX_FW_CTXT_ACTION_REMOVE) {
        cmd.mac_type = htole32(IWX_FW_MAC_TYPE_BSS_STA);
        IEEE80211_ADDR_COPY(cmd.local_mld_addr, ic->ic_myaddr);''')

# 2. Sniffer station add/remove + monitor setup/teardown helpers.
rep('helpers', '''int ItlIwx::
iwx_mld_disable_txq(struct iwx_softc *sc, int sta_id, int tid)''', '''/* AWDL on MLD firmware: the sniffer station exists (IWX_MONITOR_STA_ID). */
static bool awdlMldMonitorSta;

int ItlIwx::
iwx_mld_monitor_sta(struct iwx_softc *sc, int add)
{
    if (!add) {
        struct iwx_sta_remove_cmd rm = { .sta_id = htole32(IWX_MONITOR_STA_ID) };
        return iwx_send_cmd_pdu(sc, iwx_cmd_id(IWX_STA_REMOVE_CMD,
            IWX_MAC_CONF_GROUP, 0), 0, sizeof(rm), &rm);
    }
    /* Linux iwl_mvm_mld_add_snif_sta(): BCAST_MGMT type, no address. */
    struct iwx_sta_cfg_cmd cmd;
    memset(&cmd, 0, sizeof(cmd));
    cmd.sta_id = htole32(IWX_MONITOR_STA_ID);
    cmd.link_id = htole32(IWX_MLD_LINK_ID);
    cmd.station_type = htole32(IWX_STATION_TYPE_BCAST_MGMT);
    if (isset(sc->sc_enabled_capa, IWX_UCODE_TLV_CAPA_STA_EXP_MFP_SUPPORT))
        cmd.mfp = htole32(1);
    return iwx_send_cmd_pdu(sc, iwx_cmd_id(IWX_STA_CONFIG_CMD,
        IWX_MAC_CONF_GROUP, 0), 0, sizeof(cmd), &cmd);
}

/* Linux mld-mac80211.c add_interface + link activate for NL80211_IFTYPE_MONITOR. */
int ItlIwx::
iwx_mld_monitor_setup(struct iwx_softc *sc, struct iwx_node *in)
{
    int err, generation = sc->sc_generation;

    err = iwx_mld_mac_config_cmd(sc, in, IWX_FW_CTXT_ACTION_ADD, 0);
    if (err) {
        XYLog("%s: could not add MLD listener MAC (error %d)\\n", DEVNAME(sc), err);
        return err;
    }
    sc->sc_flags |= IWX_FLAG_MAC_ACTIVE;
    err = iwx_mld_link_config_cmd(sc, in, IWX_FW_CTXT_ACTION_ADD, 0, 0);
    if (err)
        goto rm_mac;
    sc->sc_flags |= IWX_FLAG_BINDING_ACTIVE;
    err = iwx_mld_link_config_cmd(sc, in, IWX_FW_CTXT_ACTION_MODIFY,
        IWX_LINK_CONTEXT_MODIFY_ACTIVE | IWX_LINK_CONTEXT_MODIFY_RATES_INFO, 1);
    if (err)
        goto rm_link;
    (void)iwx_power_mac_update_mode(sc, in);
    err = iwx_mld_monitor_sta(sc, 1);
    if (err)
        goto deactivate;
    awdlMldMonitorSta = true;
    XYLog("%s: MLD listener ready (AWDL monitor base)\\n", DEVNAME(sc));
    return 0;

deactivate:
    if (generation == sc->sc_generation)
        iwx_mld_link_config_cmd(sc, in, IWX_FW_CTXT_ACTION_MODIFY,
            IWX_LINK_CONTEXT_MODIFY_ACTIVE, 0);
rm_link:
    if (generation == sc->sc_generation) {
        iwx_mld_link_config_cmd(sc, in, IWX_FW_CTXT_ACTION_REMOVE, 0, 0);
        sc->sc_flags &= ~IWX_FLAG_BINDING_ACTIVE;
    }
rm_mac:
    if (generation == sc->sc_generation) {
        iwx_mld_mac_config_cmd(sc, in, IWX_FW_CTXT_ACTION_REMOVE, 0);
        sc->sc_flags &= ~IWX_FLAG_MAC_ACTIVE;
    }
    XYLog("%s: MLD listener setup failed (error %d)\\n", DEVNAME(sc), err);
    return err;
}

/* Queues go before their station on SCD_QUEUE_CONFIG v3 (as iwx_mld_rm_sta). */
int ItlIwx::
iwx_mld_monitor_teardown(struct iwx_softc *sc)
{
    int err = 0, generation = sc->sc_generation;
    if (!awdlMldMonitorSta)
        return 0;
    sc->sc_flags |= IWX_FLAG_TXFLUSH;
    (void)iwx_flush_sta_tids(sc, IWX_MONITOR_STA_ID, 0xffff);
    if (generation != sc->sc_generation)
        return ENXIO;
    sc->sc_flags &= ~IWX_FLAG_TXFLUSH;
    (void)iwx_mld_disable_txq(sc, IWX_MONITOR_STA_ID, IWX_MGMT_TID);
    if (generation == sc->sc_generation)
        err = iwx_mld_monitor_sta(sc, 0);
    awdlMldMonitorSta = false;
    return err;
}

int ItlIwx::
iwx_mld_disable_txq(struct iwx_softc *sc, int sta_id, int tid)''')

# 3. iwx_auth: monitor mode on MLD builds the listener, then the existing
#    AWDL monitor-queue code runs; failures unwind with MLD commands.
rep('auth_branch', '''    if (iwx_use_mld_api(sc))
        return iwx_mld_auth(sc, in);
    
    err = iwx_mac_ctxt_cmd(sc, in, IWX_FW_CTXT_ACTION_ADD, 0);''', '''    if (iwx_use_mld_api(sc)) {
        if (ic->ic_opmode != IEEE80211_M_MONITOR)
            return iwx_mld_auth(sc, in);
        err = iwx_mld_monitor_setup(sc, in);
        if (err)
            return err;
        goto monitor_queues;
    }
    
    err = iwx_mac_ctxt_cmd(sc, in, IWX_FW_CTXT_ACTION_ADD, 0);''')
rep('auth_label', '''        goto rm_binding;
    }
    
    if (ic->ic_opmode == IEEE80211_M_MONITOR) {''', '''        goto rm_binding;
    }
    
monitor_queues:
    if (ic->ic_opmode == IEEE80211_M_MONITOR) {''')
rep('auth_inject_q', '''        err = iwx_enable_txq(sc, IWX_MONITOR_STA_ID,
                             IWX_DQA_INJECT_MONITOR_QUEUE, IWX_MGMT_TID,
                             sc->txq[IWX_DQA_INJECT_MONITOR_QUEUE].ring_count);
        if (err)
            goto rm_sta;
        return 0;''', '''        if (iwx_use_mld_api(sc)) {
            /* MLD firmware picks the queue number (SCD_QUEUE_CONFIG). */
            const int q = iwx_tvqm_enable_txq(sc, IWX_MGMT_TID, 0,
                IWX_DEFAULT_QUEUE_SIZE, IWX_MONITOR_STA_ID);
            if (q < 0) {
                err = -q;
                goto rm_sta;
            }
            return 0;
        }
        err = iwx_enable_txq(sc, IWX_MONITOR_STA_ID,
                             IWX_DQA_INJECT_MONITOR_QUEUE, IWX_MGMT_TID,
                             sc->txq[IWX_DQA_INJECT_MONITOR_QUEUE].ring_count);
        if (err)
            goto rm_sta;
        return 0;''')
rep('auth_rm_sta', '''rm_sta:
    if (generation == sc->sc_generation)
        iwx_rm_sta_cmd(sc, in);
rm_binding:''', '''rm_sta:
    if (iwx_use_mld_api(sc)) {
        /* Only the MLD monitor path reaches here on MLD firmware. */
        if (generation == sc->sc_generation)
            iwx_mld_monitor_teardown(sc);
        if (generation == sc->sc_generation)
            iwx_mld_deauth(sc, in);
        return err;
    }
    if (generation == sc->sc_generation)
        iwx_rm_sta_cmd(sc, in);
rm_binding:''')

# 4. iwx_mld_deauth: the monitor station replaces the AP station.
rep('deauth_monitor', '''    if (generation != sc->sc_generation)
        return ENXIO;

    if (sc->sc_flags & IWX_FLAG_STA_ACTIVE) {
        err = iwx_mld_rm_sta(sc, in);''', '''    if (generation != sc->sc_generation)
        return ENXIO;

    if (awdlMldMonitorSta) {
        err = iwx_mld_monitor_teardown(sc);
        if (err)
            goto fail;
    }

    if (sc->sc_flags & IWX_FLAG_STA_ACTIVE) {
        err = iwx_mld_rm_sta(sc, in);''')
P.write_text(s)

h = H.read_text()
a = '    int    iwx_umac_scan_v14_and_above(struct iwx_softc *, int, uint8_t);\n'
if h.count(a) != 1: sys.exit('hpp anchor')
h = h.replace(a, a + '''    int    iwx_mld_monitor_sta(struct iwx_softc *, int);
    int    iwx_mld_monitor_setup(struct iwx_softc *, struct iwx_node *);
    int    iwx_mld_monitor_teardown(struct iwx_softc *);
''')
H.write_text(h)
print('bz_awdl_mld: monitor base applied')
