// awdl22 (include/AWDLInfraWd22.hpp): the router-link watchdog trips on dead windows only, escalates, stops at max.
#include <AWDLInfraWd22.hpp>
#include <assert.h>
#include <stdio.h>
#include <string.h>

using namespace ItlAWDL;

int main() {
    InfraWd22 w; memset(&w, 0, sizeof(w));
    const uint64_t W = InfraWd22::kWindowUS;
    uint64_t t = 1;
    uint32_t ok = 100, fail = 0, bm = 0;
    assert(w.step(t, true, ok, fail, bm, 3) == 0);                         // primes
    // healthy windows: ok rises
    for (int i = 0; i < 3; ++i) { t += W; ok += 50; fail += 30; assert(w.step(t, true, ok, fail, bm, 3) == 0); }
    // idle windows (no failures, no beacon loss): not dead
    for (int i = 0; i < 3; ++i) { t += W; assert(w.step(t, true, ok, fail, bm, 3) == 0); }
    assert(w.deadWindowsTotal == 0);
    // dead: failures, no ok
    t += W; fail += 20; assert(w.step(t, true, ok, fail, bm, 3) == 0);   // 1st dead window
    t += W; fail += 20; assert(w.step(t, true, ok, fail, bm, 3) == 1);   // 2nd: trip, level 1
    // still dead via missed beacons: next trip after 2 more windows -> level 2
    t += W; bm += 5; assert(w.step(t, true, ok, fail, bm, 3) == 0);
    t += W; bm += 5; assert(w.step(t, true, ok, fail, bm, 3) == 2);
    // a healthy window in between resets the run
    t += W; fail += 20; assert(w.step(t, true, ok, fail, bm, 3) == 0);
    t += W; ok += 1; assert(w.step(t, true, ok, fail, bm, 3) == 0);
    t += W; fail += 20; assert(w.step(t, true, ok, fail, bm, 3) == 0);
    t += W; fail += 20; assert(w.step(t, true, ok, fail, bm, 3) == 3);
    // max reached: no further levels
    for (int i = 0; i < 4; ++i) { t += W; fail += 20; assert(w.step(t, true, ok, fail, bm, 3) == 0); }
    assert(w.trips == 3 && w.level == 3);
    // within a window nothing is decided; disassociation re-primes
    InfraWd22 v; memset(&v, 0, sizeof(v));
    assert(v.step(0, true, 0, 0, 0, 1) == 0);
    assert(v.step(W - 1, true, 0, 100, 100, 1) == 0 && v.windows == 0);
    assert(v.step(W, false, 0, 100, 100, 1) == 0 && !v.primed);
    assert(v.step(W + 1, true, 0, 100, 100, 1) == 0);                    // re-primed at the new baseline
    assert(v.step(2 * W + 1, true, 0, 100, 100, 1) == 0 && v.deadWindowsTotal == 0);
    // max level 1 stops after the first trip
    t = 2 * W + 1;
    for (int i = 0; i < 2; ++i) { t += W; assert(v.step(t, true, 0, 100 + 20 * (i + 1), 100, 1) == (i == 1 ? 1u : 0u)); }
    for (int i = 0; i < 4; ++i) { t += W; assert(v.step(t, true, 0, 200 + 20 * i, 100, 1) == 0); }
    printf("awdl_infra_wd22: ok\n");
    return 0;
}
