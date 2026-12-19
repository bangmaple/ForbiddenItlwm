// awdl39 (include/AWDLSession39.hpp + PromiscGate32 strongUS/degraded): background AWDL does not hold a session.
#include <AWDLSession39.hpp>
#include <AWDLPromiscGate32.hpp>
#include <assert.h>
#include <stdio.h>
#include <string.h>

using namespace ItlAWDL;
static const uint64_t S = 1000000;

int main()
{
    // 1. a peer's standing _asquic advertisement: only its first sighting counts
    {
        Session39 s; memset(&s, 0, sizeof(s));
        assert(s.sighting(Session39::kWPeerAsquic, 1 * S));
        for (uint64_t t = 2; t < 300; ++t)
            assert(!s.sighting(Session39::kWPeerAsquic, t * S));
        assert(s.weakCount[Session39::kWPeerAsquic] == 1 && s.weakSeen[Session39::kWPeerAsquic] == 299);
        assert(s.activityUS(20 * S) == 1 * S);    // within the 30 s weak hold
        assert(s.activityUS(40 * S) == 0);        // over
        assert(s.sighting(Session39::kWPeerAsquic, 400 * S));   // gone 100 s, appears again
    }
    // 2. a noisy weak source: capped at 120 s, then ignored until 60 s quiet
    {
        Session39 s; memset(&s, 0, sizeof(s));
        for (uint64_t t = 1; t <= 200; t += 5)
            s.weak(Session39::kWOurAirdropMdns, t * S);
        assert(s.capped && s.caps == 1 && s.weakIgnored > 0);
        assert(s.activityUS(200 * S) == 0);
        s.weak(Session39::kWOurAirdropMdns, 300 * S);   // 99 s quiet: re-armed
        assert(!s.capped && s.activityUS(301 * S) == 300 * S);
    }
    // 3. low-rate unicast (keepalives) is not a transfer; 64 KB in a second is
    {
        Session39 s; memset(&s, 0, sizeof(s));
        for (uint64_t t = 0; t < 100; ++t)
            s.data(t * S + 1, 1500);
        assert(!s.strongActive(100 * S) && s.activityUS(100 * S) == 0 && s.strongBins == 0);
        for (unsigned i = 0; i < 50; ++i)
            s.data(200 * S + i * 10000, 1500);
        assert(s.strongActive(201 * S) && s.strongBins == 1 && s.activityUS(201 * S) == s.lastStrongUS);
        assert(!s.strongActive(240 * S));
        // a long transfer is never capped
        for (uint64_t t = 300; t < 600; ++t)
            for (unsigned i = 0; i < 50; ++i)
                s.data(t * S + i * 10000, 1500);
        s.weak(Session39::kWUcastAction, 599 * S);
        assert(s.strongActive(600 * S) && !s.capped && s.activityUS(600 * S) >= 599 * S);
    }
    // 4. gate: degraded router during a discovery-only session -> Protect; during a transfer -> held
    {
        PromiscGate32 g; memset(&g, 0, sizeof(g));
        g.noProbe = true; g.holdUS = 30 * S; g.sessionHoldUS = 30 * S; g.strongHoldUS = 5 * S; g.degraded = true;
        uint32_t ok = 1000, fail = 0;
        g.step(1 * S, true, 0, ok, fail);
        assert(g.step(2 * S, true, 2 * S, ok, fail) && g.state == PromiscGate32::Active);   // weak activity
        ok += 10; fail += 30;                                                                  // degraded, not dead
        assert(!g.step(4 * S, true, 2 * S, ok, fail) && g.state == PromiscGate32::Protect && g.degradedProtects == 1);
        PromiscGate32 h; memset(&h, 0, sizeof(h));
        h.noProbe = true; h.holdUS = 30 * S; h.sessionHoldUS = 30 * S; h.strongHoldUS = 5 * S; h.degraded = true;
        ok = 1000; fail = 0;
        h.step(1 * S, true, 0, ok, fail);
        h.strongUS = 2 * S;
        assert(h.step(2 * S, true, 2 * S, ok, fail));
        for (uint64_t t = 4; t <= 20; t += 2) {   // transfer on: strong every 2 s, router degraded
            h.strongUS = t * S - 500000;
            ok += 5; fail += 40;
            assert(h.step(t * S, true, h.strongUS, ok, fail) && h.state == PromiscGate32::Active);
        }
        assert(h.protects == 0);
        ok += 5; fail += 40;                     // transfer over (last strong 19.5 s): next bad sample protects
        h.step(22 * S, true, 19 * S, ok, fail);
        ok += 5; fail += 40;
        assert(!h.step(26 * S, true, 19 * S, ok, fail) && h.state == PromiscGate32::Protect);
        // without degraded/strongHoldUS: as before (only a dead router protects)
        PromiscGate32 o; memset(&o, 0, sizeof(o));
        o.noProbe = true; o.holdUS = 30 * S;
        ok = 1000; fail = 0;
        o.step(1 * S, true, 0, ok, fail);
        assert(o.step(2 * S, true, 2 * S, ok, fail));
        ok += 10; fail += 30;
        assert(o.step(4 * S, true, 2 * S, ok, fail) && o.state == PromiscGate32::Active);
    }
    puts("awdl_session39: ok");
    return 0;
}
