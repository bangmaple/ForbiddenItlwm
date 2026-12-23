#!/usr/bin/env python3
"""itlaudit 0x40000/0x80000/0x100000/0x200000: run the production blocks with stubs. No hardware or SDK needed."""
import pathlib, subprocess, tempfile
root = pathlib.Path(__file__).resolve().parents[1]
iwx = (root / "itlwm/hal_iwx/ItlIwx.cpp").read_text(encoding="utf-8")
inp = (root / "itl80211/openbsd/net80211/ieee80211_input.c").read_text(encoding="utf-8")

def cut(s, a, b):
    assert s.count(a) == 1, (s.count(a), a)
    i = s.index(a)
    return s[i:s.index(b, i)]

fatal = cut(iwx, "    int fatal = (sc->sc_flags & (IWX_FLAG_HW_ERR | IWX_FLAG_RFKILL));", "    //    rw_enter_write(&sc->ioctl_rwl);")
bmiss = cut(iwx, "    if ((itlAuditBits() & kItlAuditBmissLink)", "    missed = le32toh(")
arm = cut(iwx, "        if (!(itlAuditBits() & kItlAuditReorderDeadline) ||", "    } else\n        timeout_del(&reorder_buf->reorder_timer);")
sender = cut(inp, "    if (ic->ic_rx_sender_check &&", "#endif")
enable = cut(iwx, "IOReturn ItlIwx::enable(IONetworkInterface *netif)", "\n}\n")
assert "sc_hw_err_final = false" in enable          # a manual toggle must work after overheating
assert "if (fromNode && ieee80211_has_seq(wh)" in inp and "if (fromNode && ic->ic_state > IEEE80211_S_SCAN)" in inp
code = r'''
#include <cassert>
#include <cstring>
#include <cstdint>
#include "ItlRxTiming.hpp"
enum { IWX_FLAG_HW_ERR = 1, IWX_FLAG_RFKILL = 2, IFF_UP = 1, kItlAuditHwErrRestart = 0x40000, kItlAuditBmissLink = 0x100000,
       kItlAuditReorderDeadline = 0x200000, IWX_LEGACY_GROUP = 0, IWX_MISSED_BEACONS_NOTIFICATION = 0xa2,
       IEEE80211_M_STA = 1, IEEE80211_FC0_TYPE_CTL = 4, RX_REORDER_BUF_TIMEOUT_MQ_USEC = 100000 };
#define XYLog(...) ((void)0)
#define DEVNAME(x) ""
#define le32toh(x) (x)
#define IEEE80211_ADDR_EQ(a, b) (memcmp(a, b, 6) == 0)
static uint32_t bits; static uint32_t itlAuditBits() { return bits; }
static uint64_t us; static uint64_t awdlUptimeUS() { return us; }
struct Ifp { int if_flags; };
struct iwx_node { unsigned in_mld_link_id; };
struct Ic { iwx_node *ic_bss; bool ic_rx_sender_check; int ic_opmode; };
struct Sc { int sc_flags; bool sc_hw_err_final; ItlRx::RestartBudget sc_hw_err_budget; };
static int version; static bool mld;
static bool iwx_use_mld_api(Sc *) { return mld; }
static int iwx_lookup_notif_ver(Sc *, int, int) { return version; }
static int isFatal(Sc *sc, Ifp *ifp) {
''' + fatal + r'''
    return fatal != 0; }
struct Mbn { uint32_t mac_id; };
static bool counted(Sc *sc, Ic *ic, Mbn *mbn) { bool ok = false; [&] {
''' + bmiss + r'''
    ok = true; }(); return ok; }
struct Buf { bool reorder_timer; };
static int armed; static bool timeout_pending(bool *t) { return *t; }
static void timeout_add_usec(bool *t, int) { *t = true; ++armed; }
static void store(Buf *reorder_buf) {
''' + arm + r'''
}
struct Wh { uint8_t i_addr2[6]; }; struct Ni { uint8_t ni_macaddr[6]; };
static bool own(Ic *ic, Wh *wh, Ni *ni, int type) { bool fromNode = true;
''' + sender + r'''
    return fromNode; }
int main() {
    Ifp up{IFF_UP}, down{0};
    Sc a{}; a.sc_flags = IWX_FLAG_HW_ERR; us = 5000000;
    assert(isFatal(&a, &up));                                   // switch off: 0.7.15 behaviour
    bits = kItlAuditHwErrRestart;
    for (int i = 0; i < 3; i++) assert(!isFatal(&a, &up));
    assert(isFatal(&a, &up)); us += 59000000; assert(isFatal(&a, &up)); us += 1000000; assert(!isFatal(&a, &up));
    Sc h{}; h.sc_flags = IWX_FLAG_HW_ERR; h.sc_hw_err_final = true; assert(isFatal(&h, &up));   // overheated
    h.sc_flags = 0; assert(isFatal(&h, &up));                   // and a second queued task stays stopped
    Sc r{}; r.sc_flags = IWX_FLAG_RFKILL; assert(isFatal(&r, &up));
    Sc d{}; d.sc_flags = IWX_FLAG_HW_ERR; for (int i = 0; i < 9; i++) isFatal(&d, &down);
    assert(!isFatal(&d, &up));                                  // no budget used while Wi-Fi is off
    Sc n{}; assert(!isFatal(&n, &up));

    iwx_node node{0}; Ic ic{&node, false, IEEE80211_M_STA}; Mbn sta{0}, awdl{2}; mld = true; version = 4;
    bits = 0; assert(counted(&n, &ic, &awdl));
    bits = kItlAuditBmissLink; assert(counted(&n, &ic, &sta) && !counted(&n, &ic, &awdl));
    version = 3; assert(counted(&n, &ic, &awdl)); version = 4; mld = false; assert(counted(&n, &ic, &awdl));

    Buf b{}; bits = 0; store(&b); store(&b); assert(armed == 2);
    b = {}; armed = 0; bits = kItlAuditReorderDeadline; store(&b); store(&b); assert(armed == 1);
    timeval now{10, 900000}, soon{11, 0}, past{10, 0}, zero{0, 0};
    assert(ItlRx::reorderRemainingUsec(now, soon, 100000) == 100000);
    now.tv_usec = 950000; assert(ItlRx::reorderRemainingUsec(now, soon, 100000) == 50000);
    assert(ItlRx::reorderRemainingUsec(now, past, 100000) == 100000 && ItlRx::reorderRemainingUsec(now, zero, 100000) == 100000);

    Ni ap{{2,0,0,0,0,1}}; Wh mine{{2,0,0,0,0,1}}, other{{2,0,0,0,0,9}};
    assert(own(&ic, &other, &ap, 0)); ic.ic_rx_sender_check = true;
    assert(own(&ic, &mine, &ap, 0) && !own(&ic, &other, &ap, 0) && !own(&ic, &mine, &ap, IEEE80211_FC0_TYPE_CTL));
}
'''
with tempfile.TemporaryDirectory() as t:
    src = pathlib.Path(t) / "t.cpp"; src.write_text(code, encoding="utf-8")
    subprocess.run(["c++", "-std=c++17", "-Wall", "-fsanitize=address,undefined", "-I", str(root / "include"), str(src), "-o", t + "/t"], check=True)
    subprocess.run([t + "/t"], check=True)
print("wifi_next: ok")
