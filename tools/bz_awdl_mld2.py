#!/usr/bin/env python3
"""AWDL on MLD (BZ) firmware, step 2: ADD_STA / REMOVE_STA translation for
the AWDL code paths (peer stations, RX/TX block ack, queue pause).
On legacy firmware the helpers forward the original command unchanged.
MLD mapping follows Linux v6.12 mvm/mld-sta.c:
  station add/modify    -> STA_CONFIG_CMD (full config, as iwl_mvm_mld_cfg_sta)
  ADD/REMOVE_BA_TID     -> RX_BAID_ALLOCATION_CONFIG_CMD (iwl_mvm_fw_baid_op_cmd);
                           BAID returned packed as legacy ADD_STA status
  TID_DISABLE_TX        -> STA_DISABLE_TX_CMD (iwl_mvm_mld_sta_modify_disable_tx)
  REMOVE_STA            -> STA_REMOVE_CMD
Run after bz_awdl_mld.py."""
import re, sys
from pathlib import Path
R = Path(__file__).resolve().parents[1]
P = R / 'itlwm/hal_iwx/ItlIwx.cpp'; H = R / 'itlwm/hal_iwx/ItlIwx.hpp'
s = P.read_text()

helper = r'''
/*
 * AWDL station commands on MLD firmware (no ADD_STA/REMOVE_STA there).
 * Legacy firmware: forwarded unchanged.
 */
struct iwx_mld_sta_disable_tx_cmd {
    uint32_t sta_id;
    uint32_t disable;
} __packed;   /* STA_DISABLE_TX_API_S_VER_1 */

int ItlIwx::
iwx_awdl_sta_send(struct iwx_softc *sc, uint32_t flags,
                  const struct iwx_add_sta_cmd *cmd, uint32_t *status)
{
    if (!iwx_use_mld_api(sc)) {
        if (status)
            return iwx_send_cmd_pdu_status(sc, IWX_ADD_STA, sizeof(*cmd), cmd, status);
        return iwx_send_cmd_pdu(sc, IWX_ADD_STA, flags, sizeof(*cmd), cmd);
    }
    const uint32_t okStatus = IWX_ADD_STA_SUCCESS;
    const bool modify = cmd->add_modify == IWX_STA_MODE_MODIFY;
    const uint8_t mask = cmd->modify_mask;
    int err = 0;

    if (modify && (mask & (IWX_STA_MODIFY_ADD_BA_TID | IWX_STA_MODIFY_REMOVE_BA_TID))) {
        struct iwx_rx_baid_cfg_cmd b;
        uint32_t baid = 0;
        memset(&b, 0, sizeof(b));
        if (mask & IWX_STA_MODIFY_ADD_BA_TID) {
            b.action = htole32(IWX_RX_BAID_ACTION_ADD);
            b.u.alloc.sta_id_mask = htole32(1u << cmd->sta_id);
            b.u.alloc.tid = cmd->add_immediate_ba_tid;
            b.u.alloc.ssn = cmd->add_immediate_ba_ssn;
            b.u.alloc.win_size = cmd->rx_ba_window ? cmd->rx_ba_window : htole16(64);
        } else {
            b.action = htole32(IWX_RX_BAID_ACTION_REMOVE);
            b.u.remove.sta_id_mask = htole32(1u << cmd->sta_id);
            b.u.remove.tid = htole32(cmd->remove_immediate_ba_tid);
        }
        err = iwx_send_cmd_pdu_status(sc,
            iwx_cmd_id(IWX_RX_BAID_ALLOCATION_CONFIG_CMD, IWX_DATA_PATH_GROUP, 0),
            sizeof(b), &b, &baid);
        if (status) {
            *status = okStatus;
            if (!err && (mask & IWX_STA_MODIFY_ADD_BA_TID) && baid < 0x80)
                *status |= IWX_ADD_STA_BAID_VALID_MASK |
                    ((baid << IWX_ADD_STA_BAID_SHIFT) & IWX_ADD_STA_BAID_MASK);
        }
        return err;
    }

    if (modify && (mask & IWX_STA_MODIFY_TID_DISABLE_TX) &&
        !(mask & ~(IWX_STA_MODIFY_TID_DISABLE_TX | IWX_STA_MODIFY_SLEEPING_STA_TX_COUNT))) {
        /* MLD firmware pauses the whole station, not single TIDs. */
        struct iwx_mld_sta_disable_tx_cmd d = {
            .sta_id = htole32(cmd->sta_id),
            .disable = htole32(cmd->tid_disable_tx ? 1 : 0),
        };
        err = iwx_send_cmd_pdu(sc, iwx_cmd_id(IWX_STA_DISABLE_TX_CMD,
            IWX_MAC_CONF_GROUP, 0), status ? 0 : flags, sizeof(d), &d);
        if (status)
            *status = okStatus;
        return err;
    }

    if (modify && !(mask & ~(IWX_STA_MODIFY_SLEEPING_STA_TX_COUNT | IWX_STA_MODIFY_QUEUES |
                             IWX_STA_MODIFY_QUEUE_REMOVAL | IWX_STA_MODIFY_PROT_TH |
                             IWX_STA_MODIFY_TX_RATE)) && mask) {
        /* Sleep counters, queue masks and rate overrides have no MLD equivalent
         * (queues are bound by SCD_QUEUE_CONFIG; rates come from TLC). */
        if (status)
            *status = okStatus;
        return 0;
    }

    /* Station add or full modify: STA_CONFIG carries the whole entry. */
    struct iwx_sta_cfg_cmd c;
    memset(&c, 0, sizeof(c));
    const uint32_t stFlags = le32toh(cmd->station_flags);
    c.sta_id = htole32(cmd->sta_id);
    /* Link id = MAC id (bz_awdl_mld3 convention): coex peers sit on their MAC's link. */
    {
        const uint32_t macId = le32toh(cmd->mac_id_n_color) & 0xff;
        c.link_id = htole32(macId < 4 ? macId : IWX_MLD_LINK_ID);
    }
    IEEE80211_ADDR_COPY(c.peer_mld_address, cmd->addr);
    IEEE80211_ADDR_COPY(c.peer_link_address, cmd->addr);
    switch (cmd->station_type) {
    case IWX_STA_GENERAL_PURPOSE: c.station_type = htole32(IWX_STATION_TYPE_BCAST_MGMT); break;
    case IWX_STA_MULTICAST:       c.station_type = htole32(IWX_STATION_TYPE_MCAST); break;
    case IWX_STA_AUX_ACTIVITY:    c.station_type = htole32(IWX_STATION_TYPE_AUX); break;
    default:                      c.station_type = htole32(IWX_STATION_TYPE_PEER); break;
    }
    c.assoc_id = htole32(le16toh(cmd->assoc_id) & 0x3fff);
    c.mimo = htole32((stFlags & IWX_STA_FLG_MIMO_EN_MSK) ? 1 : 0);
    c.tx_ampdu_max_size = htole32((stFlags & IWX_STA_FLG_MAX_AGG_SIZE_MSK) >>
                                  IWX_STA_FLG_MAX_AGG_SIZE_SHIFT);
    c.tx_ampdu_spacing = htole32((stFlags & IWX_STA_FLG_AGG_MPDU_DENS_MSK) >>
                                 IWX_STA_FLG_AGG_MPDU_DENS_SHIFT);
    c.sp_length = htole32(cmd->sp_length);
    c.uapsd_acs = htole32(cmd->uapsd_acs);
    if (isset(sc->sc_enabled_capa, IWX_UCODE_TLV_CAPA_STA_EXP_MFP_SUPPORT) &&
        cmd->station_type == IWX_STA_GENERAL_PURPOSE)
        c.mfp = htole32(1);
    if (status) {
        err = iwx_send_cmd_pdu(sc, iwx_cmd_id(IWX_STA_CONFIG_CMD,
            IWX_MAC_CONF_GROUP, 0), 0, sizeof(c), &c);
        *status = okStatus;
        if (!err && (mask & IWX_STA_MODIFY_TID_DISABLE_TX) && cmd->tid_disable_tx) {
            struct iwx_mld_sta_disable_tx_cmd d = { .sta_id = htole32(cmd->sta_id), .disable = htole32(1) };
            err = iwx_send_cmd_pdu(sc, iwx_cmd_id(IWX_STA_DISABLE_TX_CMD,
                IWX_MAC_CONF_GROUP, 0), 0, sizeof(d), &d);
        }
        return err;
    }
    return iwx_send_cmd_pdu(sc, iwx_cmd_id(IWX_STA_CONFIG_CMD,
        IWX_MAC_CONF_GROUP, 0), flags, sizeof(c), &c);
}

int ItlIwx::
iwx_awdl_sta_remove(struct iwx_softc *sc, uint32_t flags, const struct iwx_rm_sta_cmd *rm)
{
    if (!iwx_use_mld_api(sc))
        return iwx_send_cmd_pdu(sc, IWX_REMOVE_STA, flags, sizeof(*rm), rm);
    struct iwx_sta_remove_cmd r = { .sta_id = htole32(rm->sta_id) };
    return iwx_send_cmd_pdu(sc, iwx_cmd_id(IWX_STA_REMOVE_CMD,
        IWX_MAC_CONF_GROUP, 0), flags, sizeof(r), &r);
}
'''
anchor = '/* AWDL on MLD firmware: the sniffer station exists (IWX_MONITOR_STA_ID). */'
if s.count(anchor) != 1: sys.exit('anchor (run bz_awdl_mld.py first)')
s = s.replace(anchor, helper + '\n' + anchor)

# Route ADD_STA/REMOVE_STA in AWDL functions (names awdl*, plus iwx_awdl_*) through the helpers.
lines = s.split('\n'); fn = ''; n_add = n_rm = 0
pats = [
    (re.compile(r'(that->)?iwx_send_cmd_pdu_status\(sc, IWX_ADD_STA, sizeof\((\w+)\), &(\w+), &(\w+)\)'),
     lambda m: f'{m.group(1) or ""}iwx_awdl_sta_send(sc, 0, &{m.group(3)}, &{m.group(4)})', 'add'),
    (re.compile(r'(that->)?iwx_send_cmd_pdu\(sc, IWX_ADD_STA, (IWX_CMD_ASYNC|0), sizeof\((\w+)\), &(\w+)\)'),
     lambda m: f'{m.group(1) or ""}iwx_awdl_sta_send(sc, {m.group(2)}, &{m.group(4)}, nullptr)', 'add'),
    (re.compile(r'(that->)?iwx_send_cmd_pdu\(sc, IWX_REMOVE_STA, (IWX_CMD_ASYNC|0), sizeof\((\w+)\), &(\w+)\)'),
     lambda m: f'{m.group(1) or ""}iwx_awdl_sta_remove(sc, {m.group(2)}, &{m.group(4)})', 'rm'),
]
for i, l in enumerate(lines):
    m = re.match(r'^([A-Za-z_][A-Za-z0-9_:]*)\(', l)
    if m and not l.rstrip().endswith(';'):
        fn = m.group(1)
    if not (fn.startswith('awdl') or fn.startswith('iwx_awdl')) or fn in ('iwx_awdl_sta_send', 'iwx_awdl_sta_remove'):
        continue
    for rx, f, kind in pats:
        l2, k = rx.subn(f, l)
        if k:
            l = l2
            if kind == 'add': n_add += k
            else: n_rm += k
    lines[i] = l
s = '\n'.join(lines)
P.write_text(s)

h = H.read_text()
a = '    int    iwx_mld_monitor_sta(struct iwx_softc *, int);\n'
if h.count(a) != 1: sys.exit('hpp anchor')
h = h.replace(a, a + '''    int    iwx_awdl_sta_send(struct iwx_softc *, uint32_t, const struct iwx_add_sta_cmd *, uint32_t *);
    int    iwx_awdl_sta_remove(struct iwx_softc *, uint32_t, const struct iwx_rm_sta_cmd *);
''')
H.write_text(h)
print(f'bz_awdl_mld2: ADD_STA routed {n_add}, REMOVE_STA routed {n_rm}')
