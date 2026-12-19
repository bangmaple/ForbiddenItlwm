// wifiperf5 nekorx (include/ItlNekoRx.hpp): filter, router guard, BSSID rule, link release around a PHY change.
#include <ItlNekoRx.hpp>
#include <assert.h>
#include <stdio.h>
#include <string.h>

using namespace ItlNeko;

// A model of the firmware's rule: PHY_CONTEXT MODIFY is refused while an active link sits on that PHY.
struct Fw {
    bool active[4];
    int phy[4];
    unsigned cmds, failNext;
    int setActive(unsigned m, bool on)
    {
        ++cmds;
        if (failNext && !--failNext) return 5;
        active[m] = on;
        return 0;
    }
    int phyModify(int id) const
    {
        for (unsigned m = 0; m < 4; ++m)
            if (active[m] && phy[m] == id) return 22;
        return 0;
    }
};

int main()
{
    // 1. never PROMISC; the listener's filter as nekodrop's Bz MAC_CONFIG
    assert(kListenerFilter == 0xe);
    assert(mldFilter(0x1f) == 0x1e);
    assert(mldFilter(kListenerFilter) == kListenerFilter);

    // guard: each router recovery backs off 60 s; the third ends it for the boot
    const uint64_t S = 1000000;
    Guard g; memset(&g, 0, sizeof(g));
    assert(g.filterOn(1));
    g.trip(10 * S);
    assert(!g.filterOn(10 * S) && !g.filterOn(69 * S) && g.filterOn(70 * S));
    g.trip(100 * S); g.trip(200 * S);
    assert(!g.filterOn(1000 * S));

    // 2. BSSID only while a receive session is open and carried data in the last 3 s
    Bssid b; memset(&b, 0, sizeof(b)); b.gen = -1;
    b.sync(7);
    assert(!b.want(1 * S));
    b.added(4, 0, 10 * S);
    assert(b.want(10 * S) && b.want(12 * S) && !b.want(13 * S));
    b.data(20 * S);
    assert(b.want(22 * S));
    b.removed(4, 0);
    assert(!b.want(22 * S));
    b.added(5, 6, 30 * S); b.gone(5);
    assert(!b.any());
    b.added(6, 1, 40 * S);
    b.sync(8);                                   // firmware restart: sessions gone
    assert(!b.any() && !b.want(40 * S));
    b.added(99, 1, 1); b.added(1, 16, 1);        // out of range: ignored
    assert(!b.any());

    // 3. release before the PHY change, restore after; other PHYs and the station's link untouched
    Fw fw; memset(&fw, 0, sizeof(fw));
    fw.active[0] = true; fw.phy[0] = 1;          // the station's link: never released here
    fw.active[1] = true; fw.phy[1] = 1;
    fw.active[2] = true; fw.phy[2] = 2;
    fw.phy[3] = 1;                               // inactive: nothing to do
    auto set = [&](unsigned m, bool on) { return fw.setActive(m, on); };
    int err = -1;
    uint32_t r = release(fw.active, fw.phy, 4, 1, set, &err);
    assert(!err && r == 0x2 && !fw.active[1] && fw.active[2] && fw.active[0]);
    fw.active[0] = false;                        // model only: the station's PHY is a different one in the driver
    assert(fw.phyModify(1) == 0);
    fw.active[0] = true;
    assert(restore(r, 4, set) == 0 && fw.active[1] && fw.cmds == 2);
    // a failed deactivation is reported and not restored
    fw.failNext = 1;
    r = release(fw.active, fw.phy, 4, 1, set, &err);
    assert(err == 5 && r == 0 && fw.active[1]);
    // wifiperf5c rxKind / hasBssid
    uint8_t f[40] = {};
    const uint8_t us[6] = {2, 1, 2, 3, 4, 5};
    f[0] = 0x80; assert(rxKind(f, 40, us) == kRxBeacon && hasBssid(f, 40));
    f[0] = 0x40; assert(rxKind(f, 40, us) == kRxProbeReq);
    f[0] = 0x50; assert(rxKind(f, 40, us) == kRxProbeResp);
    f[0] = 0xd0; f[24] = 127; f[25] = 0; f[26] = 0x17; f[27] = 0xf2; assert(rxKind(f, 40, us) == kRxAwdlAction);
    f[24] = 4; assert(rxKind(f, 40, us) == kRxOtherAction);
    assert(rxKind(f, 27, us) == kRxOtherAction);
    f[0] = 0xc0; assert(rxKind(f, 40, us) == kRxOtherMgmt);
    f[0] = 0xd4; assert(rxKind(f, 10, us) == kRxCtrl && !hasBssid(f, 40));
    f[0] = 0x88; f[1] = 0; f[4] = 0x33; assert(rxKind(f, 40, us) == kRxGroupData && hasBssid(f, 40));
    memcpy(f + 4, us, 6); assert(rxKind(f, 40, us) == kRxUcastUs);
    assert(rxKind(f, 40, nullptr) == kRxUcastOther);
    f[1] = 1; assert(!hasBssid(f, 40));
    assert(!sharedVariant(0) && !sharedVariant(8) && sharedVariant(9) && sharedVariant(11) && !sharedVariant(12));
    assert(goWantsOwn(36) && goWantsOwn(149) && goWantsOwn(11) && !goWantsOwn(6) && !goWantsOwn(0));
    puts("itl_nekorx ok");
    return 0;
}
