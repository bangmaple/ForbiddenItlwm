#!/usr/bin/env python3
"""AWDL on MLD (BZ) firmware, step 3: MAC_CONTEXT_CMD / BINDING_CONTEXT_CMD
translation for the AWDL coex/schedule MACs (ids 1, 2).
  MAC_CONTEXT add/modify -> MAC_CONFIG (type kept, filter bits remapped)
  MAC_CONTEXT remove     -> link deactivate+remove (if any), MAC_CONFIG remove
  BINDING (set of MACs on a PHY) -> per-MAC LINK_CONFIG (link id = MAC id):
     new MAC: add + activate; PHY change: deactivate, modify, activate;
     MAC dropped / binding removed: deactivate + remove.
  MAC 0 (station/listener, owned by the MLD auth/monitor paths) is never touched.
Legacy firmware: forwarded unchanged. Run after bz_awdl_mld2.py."""
import re, sys
from pathlib import Path
R = Path(__file__).resolve().parents[1]
P = R / 'itlwm/hal_iwx/ItlIwx.cpp'; H = R / 'itlwm/hal_iwx/ItlIwx.hpp'
s = P.read_text()
helper = r'''
/* AWDL MAC/binding contexts on MLD firmware: per-MAC link state (link id = MAC id). */
#define IWX_AWDL_MLD_MACS 4
static int awdlMldLinkPhy[IWX_AWDL_MLD_MACS] = { -1, -1, -1, -1 };   /* PHY id of the MAC's link, -1 none */
static int awdlMldLinkGen = -1;
static uint8_t awdlMldMacAddr[IWX_AWDL_MLD_MACS][ETHER_ADDR_LEN];

static uint32_t awdlMldFilter(uint32_t legacy)
{
    uint32_t f = 0;
    if (legacy & IWX_MAC_FILTER_IN_PROMISC) f |= IWX_MAC_CFG_FILTER_PROMISC;
    if (legacy & IWX_MAC_FILTER_IN_CONTROL_AND_MGMT) f |= IWX_MAC_CFG_FILTER_ACCEPT_CONTROL_AND_MGMT;
    if (legacy & IWX_MAC_FILTER_ACCEPT_GRP) f |= IWX_MAC_CFG_FILTER_ACCEPT_GRP;
    if (legacy & IWX_MAC_FILTER_IN_BEACON) f |= IWX_MAC_CFG_FILTER_ACCEPT_BEACON;
    if (legacy & IWX_MAC_FILTER_IN_PROBE_REQUEST) f |= IWX_MAC_CFG_FILTER_ACCEPT_PROBE_REQ;
    return f;
}

int ItlIwx::
iwx_awdl_mld_link(struct iwx_softc *sc, unsigned mac, int phy, uint32_t action, int active)
{
    struct ieee80211com *ic = &sc->sc_ic;
    struct iwx_link_config_cmd cmd;
    memset(&cmd, 0, sizeof(cmd));
    cmd.action = htole32(action);
    cmd.link_id = htole32(mac);
    cmd.mac_id = htole32(mac);
    cmd.phy_id = htole32(phy >= 0 ? (uint32_t)phy : IWX_FW_CTXT_INVALID);
    IEEE80211_ADDR_COPY(cmd.local_link_addr, awdlMldMacAddr[mac]);
    if (action == IWX_FW_CTXT_ACTION_MODIFY) {
        cmd.modify_mask = htole32(IWX_LINK_CONTEXT_MODIFY_ACTIVE);
        cmd.active = htole32(active ? 1 : 0);
    }
    if (action != IWX_FW_CTXT_ACTION_REMOVE && ic->ic_bss) {
        int cck = 0, ofdm = 0;
        iwx_ack_rates(sc, (struct iwx_node *)ic->ic_bss, &cck, &ofdm);
        cmd.cck_rates = htole32(cck);
        cmd.ofdm_rates = htole32(ofdm);
    }
    return iwx_send_cmd_pdu(sc, iwx_cmd_id(IWX_LINK_CONFIG_CMD, IWX_MAC_CONF_GROUP, 0),
                            0, sizeof(cmd), &cmd);
}

/* Take a MAC's link down (deactivate, remove); no-op without one. */
int ItlIwx::
iwx_awdl_mld_unlink(struct iwx_softc *sc, unsigned mac)
{
    if (mac >= IWX_AWDL_MLD_MACS || awdlMldLinkPhy[mac] < 0)
        return 0;
    const int phy = awdlMldLinkPhy[mac];
    int err = iwx_awdl_mld_link(sc, mac, phy, IWX_FW_CTXT_ACTION_MODIFY, 0);
    int err2 = iwx_awdl_mld_link(sc, mac, -1, IWX_FW_CTXT_ACTION_REMOVE, 0);
    awdlMldLinkPhy[mac] = -1;
    return err ? err : err2;
}

int ItlIwx::
iwx_awdl_mac_send(struct iwx_softc *sc, const struct iwx_mac_ctx_cmd *mac)
{
    if (!iwx_use_mld_api(sc))
        return iwx_send_cmd_pdu(sc, IWX_MAC_CONTEXT_CMD, 0, sizeof(*mac), mac);
    if (awdlMldLinkGen != sc->sc_generation) {
        for (int i = 0; i < IWX_AWDL_MLD_MACS; i++) awdlMldLinkPhy[i] = -1;
        awdlMldLinkGen = sc->sc_generation;
    }
    const unsigned id = le32toh(mac->id_and_color) & 0xff;
    const uint32_t action = le32toh(mac->action);
    if (id == IWX_MLD_MAC_ID || id >= IWX_AWDL_MLD_MACS)
        return EINVAL;   /* MAC 0 belongs to the MLD station/listener paths */
    if (action == IWX_FW_CTXT_ACTION_REMOVE)
        (void)iwx_awdl_mld_unlink(sc, id);
    struct iwx_mac_config_cmd cmd;
    memset(&cmd, 0, sizeof(cmd));
    cmd.id_and_color = htole32(id);
    cmd.action = htole32(action);
    if (action != IWX_FW_CTXT_ACTION_REMOVE) {
        cmd.mac_type = mac->mac_type;
        IEEE80211_ADDR_COPY(cmd.local_mld_addr, mac->node_addr);
        IEEE80211_ADDR_COPY(awdlMldMacAddr[id], mac->node_addr);
        cmd.filter_flags = htole32(awdlMldFilter(le32toh(mac->filter_flags)));
    }
    return iwx_send_cmd_pdu(sc, iwx_cmd_id(IWX_MAC_CONFIG_CMD, IWX_MAC_CONF_GROUP, 0),
                            0, sizeof(cmd), &cmd);
}

int ItlIwx::
iwx_awdl_binding_send(struct iwx_softc *sc, const struct iwx_binding_cmd *bind, uint32_t *status)
{
    if (!iwx_use_mld_api(sc))
        return iwx_send_cmd_pdu_status(sc, IWX_BINDING_CONTEXT_CMD, sizeof(*bind), bind, status);
    if (awdlMldLinkGen != sc->sc_generation) {
        for (int i = 0; i < IWX_AWDL_MLD_MACS; i++) awdlMldLinkPhy[i] = -1;
        awdlMldLinkGen = sc->sc_generation;
    }
    const int phy = (int)(le32toh(bind->phy) & 0xff);
    const uint32_t action = le32toh(bind->action);
    bool listed[IWX_AWDL_MLD_MACS] = {};
    int err = 0;
    if (action != IWX_FW_CTXT_ACTION_REMOVE) {
        for (int i = 0; i < IWX_MAX_MACS_IN_BINDING; i++) {
            const uint32_t m = le32toh(bind->macs[i]);
            if (m == IWX_FW_CTXT_INVALID) continue;
            const unsigned id = m & 0xff;
            if (id == IWX_MLD_MAC_ID || id >= IWX_AWDL_MLD_MACS) continue;
            listed[id] = true;
            if (awdlMldLinkPhy[id] == phy) continue;
            if (awdlMldLinkPhy[id] >= 0) {
                /* PHY change: deactivate, re-point, activate. */
                err = iwx_awdl_mld_link(sc, id, awdlMldLinkPhy[id], IWX_FW_CTXT_ACTION_MODIFY, 0);
                if (!err) err = iwx_awdl_mld_link(sc, id, phy, IWX_FW_CTXT_ACTION_MODIFY, 1);
            } else {
                err = iwx_awdl_mld_link(sc, id, phy, IWX_FW_CTXT_ACTION_ADD, 0);
                if (!err) err = iwx_awdl_mld_link(sc, id, phy, IWX_FW_CTXT_ACTION_MODIFY, 1);
            }
            if (err) break;
            awdlMldLinkPhy[id] = phy;
        }
    }
    /* MACs this binding (this PHY) no longer lists lose their link. */
    for (unsigned id = 1; !err && id < IWX_AWDL_MLD_MACS; id++)
        if (awdlMldLinkPhy[id] == phy && !listed[id])
            err = iwx_awdl_mld_unlink(sc, id);
    if (status)
        *status = err ? 1 : 0;   /* legacy binding status: 0 = success */
    return err;
}
'''
anchor = '/* AWDL on MLD firmware: the sniffer station exists (IWX_MONITOR_STA_ID). */'
if s.count(anchor) != 1: sys.exit('anchor')
s = s.replace(anchor, helper + '\n' + anchor)

lines = s.split('\n'); fn = ''; nm = nb = 0
pm = re.compile(r'iwx_send_cmd_pdu\(sc, IWX_MAC_CONTEXT_CMD, 0, sizeof\((\w+)\), &(\w+)\)')
pb = re.compile(r'iwx_send_cmd_pdu_status\(sc, IWX_BINDING_CONTEXT_CMD, sizeof\((\w+)\), &(\w+), &(\w+)\)')
for i, l in enumerate(lines):
    m = re.match(r'^([A-Za-z_][A-Za-z0-9_:]*)\(', l)
    if m and not l.rstrip().endswith(';'): fn = m.group(1)
    if not fn.startswith('awdl'): continue
    l, k = pm.subn(lambda m: f'iwx_awdl_mac_send(sc, &{m.group(2)})', l); nm += k
    l, k = pb.subn(lambda m: f'iwx_awdl_binding_send(sc, &{m.group(2)}, &{m.group(3)})', l); nb += k
    lines[i] = l
P.write_text('\n'.join(lines))
h = H.read_text(); a = '    int    iwx_mld_monitor_sta(struct iwx_softc *, int);\n'
if h.count(a) != 1: sys.exit('hpp')
H.write_text(h.replace(a, a + '''    int    iwx_awdl_mld_link(struct iwx_softc *, unsigned, int, uint32_t, int);
    int    iwx_awdl_mld_unlink(struct iwx_softc *, unsigned);
    int    iwx_awdl_mac_send(struct iwx_softc *, const struct iwx_mac_ctx_cmd *);
    int    iwx_awdl_binding_send(struct iwx_softc *, const struct iwx_binding_cmd *, uint32_t *);
'''))
print(f'bz_awdl_mld3: MAC_CONTEXT routed {nm}, BINDING routed {nb}')
