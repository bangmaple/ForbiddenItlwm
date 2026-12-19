// awdl33 (include/AWDLInfraRecover33.hpp): router-link recovery in any state.
#include <AWDLInfraRecover33.hpp>
#include <assert.h>
#include <stdio.h>
#include <string.h>

using namespace ItlAWDL;

int main() {
    const uint64_t S = 1000000;
    InfraRecover33 r; memset(&r, 0, sizeof(r));
    uint32_t ok = 66, fail = 100;
    uint64_t t = 1;
    assert(r.step(t, ok, fail, 0, true) == 0);                         // primes
    t += 2 * S; fail += 10; assert(r.step(t, ok, fail, 0, true) == 0);  // dead 1
    t += 2 * S; fail += 10; assert(r.step(t, ok, fail, 0, true) == 1);  // dead 2 -> level 1
    t += 2 * S; fail += 10; assert(r.step(t, ok, fail, 0, true) == 0);
    t += 2 * S; fail += 10; assert(r.step(t, ok, fail, 0, true) == 0);  // run 2, but cooldown (20 s)
    for (int i = 0; i < 8; ++i) { t += 2 * S; fail += 10; r.step(t, ok, fail, 0, true); }   // to 24 s: past the 20 s cooldown
    assert(r.level == 2 && r.level2s == 1);                             // still dead after cooldown -> level 2
    // a live sample resets
    t += 2 * S; ok += 1; fail += 10; assert(r.step(t, ok, fail, 0, true) == 0 && r.level == 0 && r.deadRun == 0);
    // a transfer (unicast AWDL data in the sample) is left alone
    InfraRecover33 q; memset(&q, 0, sizeof(q));
    q.step(1, 0, 0, 0, true);
    for (int i = 1; i <= 4; ++i) assert(q.step(1 + i * 2 * S, 0, i * 20, 1 + i * 2 * S - 1000, true) == 0);
    assert(q.deadSamples == 0);
    // few failures: not dead
    InfraRecover33 w; memset(&w, 0, sizeof(w));
    w.step(1, 0, 0, 0, true);
    for (int i = 1; i <= 4; ++i) assert(w.step(1 + i * 2 * S, 0, i * 3, 0, true) == 0);
    // disassociated: reset
    assert(r.step(t + 3 * S, ok, fail + 100, 0, false) == 0 && !r.primed);
    // within a sample nothing is decided
    InfraRecover33 v; memset(&v, 0, sizeof(v));
    v.step(10, 0, 0, 0, true);
    assert(v.step(10 + S, 0, 100, 0, true) == 0 && v.samples == 0);
    printf("awdl_infra_recover33: ok\n");
    return 0;
}
