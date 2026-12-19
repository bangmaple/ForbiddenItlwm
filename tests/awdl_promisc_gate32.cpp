// awdl32 (include/AWDLPromiscGate32.hpp): Active only on unicast AWDL data; probe/backoff duty cycle; router protect.
#include <AWDLPromiscGate32.hpp>
#include <assert.h>
#include <stdio.h>
#include <string.h>

using namespace ItlAWDL;

int main() {
    const uint64_t S = 1000000;
    PromiscGate32 g; memset(&g, 0, sizeof(g));
    uint32_t ok = 100, fail = 0;
    assert(!g.step(1 * S, false, 0, ok, fail) && g.state == PromiscGate32::Off);
    assert(g.step(2 * S, true, 0, ok, fail) && g.state == PromiscGate32::Probe);
    // peer action frames don't matter any more: only data. Router fine (ok rising).
    ok += 10; assert(g.step(10 * S, true, 0, ok, fail));
    ok += 10; assert(!g.step(17 * S, true, 0, ok, fail) && g.state == PromiscGate32::Backoff);   // 15 s probe over
    ok += 10; assert(!g.step(40 * S, true, 0, ok, fail));
    ok += 10; assert(g.step(62 * S, true, 0, ok, fail) && g.state == PromiscGate32::Probe);      // 45 s backoff over
    // unicast data during the probe: active, held 10 s after the last frame
    ok += 10; assert(g.step(64 * S, true, 63 * S, ok, fail) && g.state == PromiscGate32::Active);
    assert(g.step(70 * S, true, 69 * S, ok, fail));
    assert(g.step(78 * S, true, 69 * S, ok, fail));
    assert(!g.step(80 * S, true, 69 * S, ok, fail) && g.state == PromiscGate32::Backoff);
    // data again during backoff (an ongoing session): active
    assert(g.step(82 * S, true, 81 * S, ok, fail) && g.state == PromiscGate32::Active);
    // protect: allowed, router failing and nothing ACKed, no data in the sample -> off for 30 s
    PromiscGate32 p; memset(&p, 0, sizeof(p));
    ok = 50; fail = 0;
    p.step(0, true, 0, ok, fail);                       // primes the sample
    p.step(1 * S, true, 0, ok, fail);                   // probe
    fail += 10; assert(!p.step(2 * S + 1, true, 0, ok, fail) && p.state == PromiscGate32::Protect);
    assert(!p.step(20 * S, true, 0, ok, fail));
    assert(p.step(33 * S, true, 0, ok, fail) && p.state == PromiscGate32::Probe);   // cooldown over
    // failures while unicast data flows (a transfer): no protect
    PromiscGate32 q; memset(&q, 0, sizeof(q));
    q.step(0, true, 0, 0, 0);
    q.step(1 * S, true, 1 * S, 0, 0);
    assert(q.state == PromiscGate32::Active);
    assert(q.step(2 * S + 1, true, 2 * S, 0, 20) && q.state == PromiscGate32::Active);
    // failures with some ACKs: no protect
    PromiscGate32 r; memset(&r, 0, sizeof(r));
    r.step(0, true, 0, 0, 0); r.step(1 * S, true, 0, 0, 0);
    assert(r.step(2 * S + 1, true, 0, 1, 20) && r.state == PromiscGate32::Probe);
    // denied states never trigger protect
    assert(g.probes == 2 && g.actives == 2 && g.backoffs == 2 && p.protects == 1 && g.allowedUS && g.deniedUS);
    assert(!g.step(90 * S, false, 81 * S, ok, fail) && g.state == PromiscGate32::Off);
    {   // awdl34: a configurable hold (30 s): activity at 100 s keeps it active until 130 s
        PromiscGate32 a; memset(&a, 0, sizeof(a));
        a.holdUS = 30 * S;
        a.step(0, true, 0, 0, 0);
        assert(a.step(100 * S, true, 100 * S, 1, 0) && a.state == PromiscGate32::Active);
        assert(a.step(101 * S, true, 100 * S, 2, 0) && a.state == PromiscGate32::Active);
        assert(a.step(125 * S, true, 100 * S, 3, 0) && a.state == PromiscGate32::Active);
        assert(!a.step(131 * S, true, 100 * S, 4, 0) && a.state == PromiscGate32::Backoff);
    }
    {   // awdl35: no probes without activity
        PromiscGate32 n; memset(&n, 0, sizeof(n));
        n.noProbe = true; n.holdUS = 30 * S;
        assert(!n.step(1 * S, true, 0, 0, 0) && n.state == PromiscGate32::Backoff);   // AWDL on: denied
        assert(!n.step(200 * S, true, 0, 0, 0) && n.state == PromiscGate32::Backoff); // stays denied, no probe
        assert(n.step(201 * S, true, 201 * S, 0, 0) && n.state == PromiscGate32::Active);   // activity
        assert(n.step(230 * S, true, 201 * S, 0, 0));                                       // 30 s hold
        assert(!n.step(232 * S, true, 201 * S, 0, 0) && n.state == PromiscGate32::Backoff);
        assert(n.probes == 0);
        // protect ends in backoff, not probe
        PromiscGate32 q; memset(&q, 0, sizeof(q)); q.noProbe = true;
        q.step(0, true, 0, 10, 0);
        q.step(1 * S, true, 1 * S, 10, 0);                       // active
        assert(q.state == PromiscGate32::Active);
        q.step(13 * S, true, 1 * S, 10, 0);                      // hold 10 s over -> backoff
        assert(q.state == PromiscGate32::Backoff);
        // a listen probe: 2 s every 60 s
        PromiscGate32 l; memset(&l, 0, sizeof(l));
        l.noProbe = true; l.listenProbeUS = 2 * S; l.listenPeriodUS = 60 * S;
        assert(!l.step(1 * S, true, 0, 0, 0) && l.state == PromiscGate32::Backoff);
        assert(!l.step(60 * S, true, 0, 0, 0));
        assert(l.step(61 * S, true, 0, 0, 0) && l.state == PromiscGate32::Probe);
        assert(!l.step(63 * S, true, 0, 0, 0) && l.state == PromiscGate32::Backoff);
        // off on AWDL off; AWDL on with activity at once -> active
        assert(!l.step(70 * S, false, 0, 0, 0) && l.state == PromiscGate32::Off);
        PromiscGate32 m; memset(&m, 0, sizeof(m)); m.noProbe = true;
        m.sinceUS = 0;
        assert(m.step(5 * S, true, 5 * S, 0, 0) && m.state == PromiscGate32::Active);
    }
    printf("awdl_promisc_gate32: ok\n");
    return 0;
}
