// awdl31 (include/AWDLPromiscGate31.hpp): PROMISC only while AirDrop may be in use, with hysteresis.
#include <AWDLPromiscGate31.hpp>
#include <assert.h>
#include <stdio.h>
#include <string.h>

using namespace ItlAWDL;

int main() {
    const uint64_t S = 1000000;
    PromiscGate31 g; memset(&g, 0, sizeof(g));
    assert(!g.step(1 * S, false, 0, 0) && g.state == PromiscGate31::Off);          // AWDL off: never
    assert(g.step(2 * S, true, 0, 0) && g.state == PromiscGate31::Probe);          // AWDL on: probe
    assert(g.step(10 * S, true, 0, 0));                                            // still probing
    assert(!g.step(17 * S, true, 0, 0) && g.state == PromiscGate31::Backoff);      // 15 s, nothing heard
    assert(!g.step(50 * S, true, 0, 0));
    assert(g.step(77 * S, true, 0, 0) && g.state == PromiscGate31::Probe);         // 60 s backoff over
    assert(g.step(80 * S, true, 79 * S, 0) && g.state == PromiscGate31::Active);   // a peer's frame
    assert(g.step(100 * S, true, 79 * S, 0));                                      // within 30 s
    assert(g.step(105 * S, true, 79 * S, 104 * S));                                // data keeps it
    assert(!g.step(135 * S, true, 79 * S, 104 * S) && g.state == PromiscGate31::Backoff);   // 31 s quiet
    // AWDL data during backoff (unicast still flows without promisc) -> active at once
    assert(g.step(140 * S, true, 79 * S, 139 * S) && g.state == PromiscGate31::Active);
    // an old frame from before the probe doesn't count as heard in it
    PromiscGate31 h; memset(&h, 0, sizeof(h));
    h.step(100 * S, true, 95 * S, 0);
    assert(h.state == PromiscGate31::Probe);
    h.step(101 * S, true, 95 * S, 0);
    assert(h.state == PromiscGate31::Probe);
    h.step(102 * S, true, 101 * S + 500000, 0);
    assert(h.state == PromiscGate31::Active);
    // AWDL off from any state
    assert(!h.step(103 * S, false, 102 * S, 0) && h.state == PromiscGate31::Off);
    assert(g.probes == 2 && g.actives == 2 && g.backoffs == 2);
    assert(g.allowedUS > 0 && g.deniedUS > 0);
    printf("awdl_promisc_gate31: ok\n");
    return 0;
}
