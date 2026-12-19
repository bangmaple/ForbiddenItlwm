// awdl11 -itlawdlfollow: the follow mask, window timing and advertised plan (include/AWDLFollowWindows.hpp),
// plus a host simulation of the fixdfs2 tick in follow mode against a phone on its own (master) clock.
#include <AWDLFollowWindows.hpp>
#include <AWDLLocalSchedule.hpp>
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>

using namespace ItlAWDL;

static const uint64_t kEaw = 64 * 1024;

// A PeerSyncInfo as a peer on clock `c` would send it at `t` (counter and down counter in whole TU, as on the wire).
static PeerSyncInfo syncAt(const Clock &c, uint64_t t, const uint8_t (&seq)[16]) {
    uint64_t into = 0;
    const uint32_t eaw = clockEawAt(c, t, &into);
    PeerSyncInfo s{};
    const uint64_t intoTU = into / 1024;
    s.awCounter = uint16_t((eaw * 4 + intoTU / 16) & 0xffff);
    s.downCounterTU = uint16_t(64 - intoTU);
    s.awPeriodTU = 16;
    s.awExtTU = 16;
    s.awCommonTU = 16;
    s.presenceMode = 4;
    memcpy(s.channels, seq, 16);
    return s;
}

static void unitTests() {
    // Present / window masks.
    const uint8_t idle[16] = {153, 0, 149, 0, 0, 0, 0, 0, 6, 0, 149, 0, 0, 0, 0, 0};
    assert(followPresentMask(idle, 149) == ((1u << 2) | (1u << 10)));
    assert(followWindowMask(0x0404, 4) == 0x0404);
    // Data mode: 149 in entries 1-15; gap 4 -> 4 picks, spaced >= 4 cyclically.
    const uint16_t data = 0xfffe;
    const uint16_t m = followWindowMask(data, 4);
    unsigned n = 0, prev = 99, first = 99;
    for (unsigned k = 0; k < 16; ++k)
        if (m & (1u << k)) {
            assert(data & (1u << k));
            if (prev != 99) assert(k - prev >= 4);
            if (first == 99) first = k;
            prev = k;
            ++n;
        }
    assert(n == 4 && (first + 16 - prev) >= 4);
    assert(followWindowMask(0x0003, 4) == 0x0001 || followWindowMask(0x0003, 4) == 0x0002);
    assert(followWindowMask(0x0003, 1) == 0x0003);
    assert(followGapEntries(256) == 4 && followGapEntries(200) == 4 && followGapEntries(128) == 2);

    // Clock comparison across the 16-bit AW counter wrap (our uptime clock vs a peer's copy of it).
    const Clock own = ownClock();
    const uint64_t t = 3600ULL * 1000000ULL;   // 1 h of uptime: EAW ~54931, beyond 16384
    uint64_t into = 0;
    const uint32_t e = clockEawAt(own, t, &into);
    assert(e > kFollowEawWrap);
    const Clock copy{clockEawStart(own, e + 1), e % kFollowEawWrap, kEaw};
    assert(!clockSameWithin(own, copy, 4000));         // the plain comparison fails on the wrap
    assert(followClockSame(own, copy, 4000));           // the follow comparison doesn't
    const Clock late{copy.anchorEndUS + 3000, copy.anchorEaw, kEaw};
    assert(followClockSame(own, late, 4000) && !followClockSame(own, late, 2000));
    const Clock other{copy.anchorEndUS + 20000, copy.anchorEaw, kEaw};
    assert(!followClockSame(own, other, 4000));

    // Windows on a clock: entry 2 and 10 of a clock whose entry 0 starts at t0.
    const uint64_t t0 = 50000000;
    const Clock c{t0 + kEaw, 16 * 100, kEaw};   // EAW 1600 (entry 0) ends at t0 + kEaw -> starts at t0
    FollowWindow w{};
    assert(nextFollowWindow(c, 0x0404, t0, 64 * 1024, 16 * 1024, &w) && w.startUS == t0 + 2 * kEaw &&
           w.endUS == t0 + 3 * kEaw && w.eaw % 16 == 2);
    assert(nextFollowWindow(c, 0x0404, t0 + 2 * kEaw + 1000, 64 * 1024, 16 * 1024, &w) && w.startUS == t0 + 2 * kEaw + 1000);
    // too little left of entry 2: entry 10.
    assert(nextFollowWindow(c, 0x0404, t0 + 3 * kEaw - 10000, 64 * 1024, 16 * 1024, &w) && w.startUS == t0 + 10 * kEaw);
    // window shorter than the entry.
    assert(nextFollowWindow(c, 0x0404, t0, 32 * 1024, 16 * 1024, &w) && w.endUS == t0 + 2 * kEaw + 32 * 1024);
    // wraps into the next sequence.
    assert(nextFollowWindow(c, 0x0404, t0 + 11 * kEaw, 64 * 1024, 16 * 1024, &w) && w.startUS == t0 + 18 * kEaw);

    // Advertised plan.
    uint8_t out[16];
    assert(followAdvertisedPlan(0x0404, 149, 153, out) && out[0] == 153 && out[2] == 149 && out[10] == 149 &&
           out[1] == 0 && out[3] == 0 && encodableSchedule(out));
    assert(followAdvertisedPlan(0x0405, 149, 153, out) && out[0] == 149);
    assert(followAdvertisedPlan(0x0404, 149, 116, out) && out[0] == 149);   // DFS 116 can't be encoded
    assert(!followAdvertisedPlan(0, 149, 153, out));

    // Our sync TLV built on the followed clock (clockEpoch + buildLocalFixedSchedule) decodes, at the receiver,
    // to the same clock (within the 1-TU truncation of the down counter).
    const uint64_t now = t0 + 5 * kEaw + 12345;
    uint64_t epoch = 0;
    uint16_t initialAW = 0;
    clockEpoch(c, now, &epoch, &initialAW);
    SyncPrefix settings = {149, 149, 0, 0, 16, 110, 0x1800, 16, 16, 0, 3, 3, 3, 3, {2, 0, 0, 0, 0, 9}};
    uint8_t sync[73];
    size_t len = 0;
    assert(buildLocalFixedSchedule(settings, epoch, now, initialAW, sync, sizeof(sync), &len, out) == BuildResult::Ready);
    PeerSyncInfo rx{};
    rx.downCounterTU = uint16_t(sync[1] | sync[2] << 8);
    rx.awPeriodTU = 16;
    rx.awCounter = uint16_t(sync[29] | sync[30] << 8);
    const Clock decoded = clockFromSync(rx, now);
    assert(followClockSame(c, decoded, 1100));
    assert((decoded.anchorEaw % 16) == (clockEawAt(c, now, nullptr) % 16));

    // Election: a phone with a higher root metric than ours is followed (runApple), and its clock taken.
    Election el{};
    el.reset();
    const uint8_t self[6] = {2, 0, 0, 0, 0, 1}, phone[6] = {2, 0, 0, 0, 0, 2};
    ElectionView v{};
    memcpy(v.master, phone, 6);
    memcpy(v.sync, phone, 6);
    v.masterCounter = 7;
    v.masterMetric = 600;
    v.selfMetric = 600;
    v.height = 0;
    const PeerSyncInfo ps = syncAt(c, now, idle);
    el.note(phone, &v, &ps, now, -50, true, 0x3e);
    AppleElectionInputs in{};
    in.selfMetric = 500;
    in.minRssi5Dbm = -65;
    in.hostEdgeDbm = -45;
    ElectionResult r = el.runApple(self, in, now + 1000);
    assert(r.following && r.clockValid && followClockSame(c, r.clock, 1100));
    in.selfMetric = 700;   // ours higher: own master ...
    r = el.runApple(self, in, now + 1000);
    assert(!r.following);
    in.selfMetric = 0;     // ... unless yielding (-itlawdlfollowyield)
    r = el.runApple(self, in, now + 1000);
    assert(r.following);
}

// ---- host simulation of the fixdfs2 tick in follow mode ----
// The phone is master on its own clock (a random offset from our uptime), idle schedule (149 in entries 2 and 10)
// or a data schedule. It sends one sync frame at a random time in the first AW (16 TU) of each 149 entry and
// unicast frames throughout the entries where, by its reading of our frames, both of us are on 149. We hear a
// frame only inside an open window; the RX time stamp has a residual error (on-air correction) of 0-1.5 ms.
// Before anything is heard, windows search (awdl10: golden-ratio steps of 391 TU). After the first sync frame,
// the election follows the phone (its metric is higher) and windows go on the follow mask on its clock.
struct SimResult {
    double acquireS;           // time to the first follow-timed window
    unsigned phoneEntries, phoneEntriesCovered;   // phone 149 entries (after acquisition) / covered >= 75 %
    unsigned advertisedNotOpen;  // advertised 149 entries (on the phone's clock) with no window open
    unsigned windows;
    double airShare;
    double maxClockErrUS;
};

static SimResult simulate(unsigned seed, const uint8_t (&phoneSeq)[16], double seconds, uint32_t gapTU) {
    srand(seed);
    const uint64_t startUS = 20ULL * 1000000 + uint64_t(rand() % 1000000);
    const Clock phoneClock{startUS + uint64_t(rand() % 65536), uint32_t(rand() % 16384), kEaw};
    const uint64_t endUS = startUS + uint64_t(seconds * 1e6);
    const uint64_t winUS = 64 * 1024, minUS = 16 * 1024, gapUS = uint64_t(gapTU) * 1024;
    const uint64_t leadUS = 8000;
    SimResult res{};
    res.acquireS = -1;
    bool haveClock = false;
    Clock clock{};
    uint64_t lastStart = 0, airUS = 0;
    struct Win { uint64_t s, e; bool follow; } wins[4096];
    unsigned nw = 0;
    uint64_t armedSend = 0, armedStart = 0, armedEnd = 0;
    bool armed = false, armedFollow = false;
    uint64_t openUntil = 0;
    uint16_t mask = 0;
    const uint16_t present = followPresentMask(phoneSeq, 149);
    // The phone's sync frames: one per 149 entry, in its first AW.
    for (uint64_t t = startUS; t < endUS; t += 1000) {
        // tick every 113 ms
        static uint64_t nextTick;
        if (t == startUS) nextTick = startUS;
        // deliver the phone's sync frames heard in an open window
        {
            uint64_t into = 0;
            const uint32_t pe = clockEawAt(phoneClock, t, &into);
            if ((present >> (pe % 16)) & 1) {
                // a frame at a pseudo-random offset in the first 16 TU of the entry, sampled once per entry
                const uint64_t txOff = (uint64_t(pe) * 2654435761u) % (16 * 1024);
                if (into <= txOff && txOff < into + 1000) {
                    const uint64_t txAt = t - into + txOff;
                    bool heard = false;
                    for (unsigned i = nw ? nw - 1 : 0; i < nw; ++i)
                        heard |= wins[i].s <= txAt && txAt < wins[i].e;
                    if (heard) {
                        const uint64_t err = uint64_t(rand() % 1500);
                        const PeerSyncInfo s = syncAt(phoneClock, txAt, phoneSeq);
                        clock = clockFromSync(s, txAt + err);
                        haveClock = true;
                        const int64_t ce = followClockShiftUS(phoneClock, clock);
                        const double a = double(ce < 0 ? -ce : ce);
                        if (a > res.maxClockErrUS) res.maxClockErrUS = a;
                        mask = followWindowMask(followPresentMask(s.channels, 149), followGapEntries(gapTU));
                    }
                }
            }
        }
        if (armed && t >= armedSend) {
            armed = false;
            const uint64_t s = armedStart, e = armedEnd;
            if (e > t + minUS) {
                wins[nw++] = {s > t ? s : t, e, armedFollow};
                openUntil = e;
                lastStart = s;
                airUS += e - (s > t ? s : t);
                if (armedFollow && res.acquireS < 0) res.acquireS = double(t - startUS) / 1e6;
            }
        }
        if (t < nextTick) continue;
        nextTick += 113000;
        if (armed || t < openUntil || nw >= 4090) continue;
        uint64_t s = 0, e = 0;
        bool follow = false;
        if (haveClock && mask) {
            FollowWindow w{};
            const uint64_t from = lastStart && lastStart + winUS > t ? lastStart + winUS : t;
            if (nextFollowWindow(clock, mask, from, winUS, minUS, &w)) {
                s = w.startUS;
                e = w.endUS;
                follow = true;
            }
        }
        if (!follow) {
            const uint64_t step = (gapTU <= 391 ? 391 : gapTU <= 633 ? 633 : 1415) * 1024ULL;
            const uint64_t from = lastStart && lastStart + step > t ? lastStart + step : t;
            const uint64_t g = lastStart && lastStart + gapUS > t ? lastStart + gapUS : t;
            s = from > g ? from : g;
            e = s + winUS;
        }
        const uint64_t sendAt = s > leadUS ? s - leadUS : 0;
        if (sendAt <= t) {
            wins[nw++] = {s > t ? s : t, e, follow};
            openUntil = e;
            lastStart = s;
            airUS += e - (s > t ? s : t);
            if (follow && res.acquireS < 0) res.acquireS = double(t - startUS) / 1e6;
        } else if (sendAt - t <= 250000) {
            armed = true;
            armedSend = sendAt;
            armedStart = s;
            armedEnd = e;
            armedFollow = follow;
        }
    }
    res.windows = nw;
    res.airShare = double(airUS) / double(endUS - startUS);
    // Coverage of the phone's 149 entries after acquisition, and of our advertised entries.
    if (res.acquireS >= 0) {
        const uint64_t from = startUS + uint64_t((res.acquireS + 1.0) * 1e6);
        for (uint32_t pe = clockEawAt(phoneClock, from, nullptr) + 1; clockEawStart(phoneClock, pe + 1) < endUS; ++pe) {
            const uint64_t es = clockEawStart(phoneClock, pe), ee = es + kEaw;
            uint64_t cov = 0;
            for (unsigned i = 0; i < nw; ++i) {
                const uint64_t a = wins[i].s > es ? wins[i].s : es, b = wins[i].e < ee ? wins[i].e : ee;
                if (b > a) cov += b - a;
            }
            if ((present >> (pe % 16)) & 1) {
                ++res.phoneEntries;
                if (cov * 4 >= kEaw * 3) ++res.phoneEntriesCovered;
            }
            if ((mask >> (pe % 16)) & 1 && cov * 4 < kEaw * 3) ++res.advertisedNotOpen;
        }
    }
    return res;
}

int main() {
    unitTests();
    const uint8_t idle[16] = {153, 0, 149, 0, 0, 0, 0, 0, 6, 0, 149, 0, 0, 0, 0, 0};
    const uint8_t data[16] = {153, 149, 149, 149, 149, 149, 149, 149, 6, 149, 149, 149, 149, 149, 149, 149};
    double worstAcq = 0, sumAcq = 0;
    unsigned covered = 0, entries = 0, notOpen = 0, runs = 0;
    double worstClock = 0, air = 0;
    for (unsigned seed = 1; seed <= 200; ++seed) {
        const SimResult r = simulate(seed, idle, 30.0, 256);
        assert(r.acquireS >= 0);
        if (r.acquireS > worstAcq) worstAcq = r.acquireS;
        sumAcq += r.acquireS;
        covered += r.phoneEntriesCovered;
        entries += r.phoneEntries;
        notOpen += r.advertisedNotOpen;
        if (r.maxClockErrUS > worstClock) worstClock = r.maxClockErrUS;
        air += r.airShare;
        ++runs;
    }
    printf("follow sim idle phone (200 runs x 30 s, gap 256): acquire mean %.2f s worst %.2f s; phone 149 entries "
           "covered %u/%u; advertised-but-closed %u; clock error max %.0f us; air %.1f %%\n",
           sumAcq / runs, worstAcq, covered, entries, notOpen, worstClock, 100.0 * air / runs);
    assert(covered == entries && notOpen == 0 && worstClock < 2600);
    covered = entries = notOpen = 0;
    air = 0;
    for (unsigned seed = 1; seed <= 100; ++seed) {
        const SimResult r = simulate(seed, data, 20.0, 256);
        assert(r.acquireS >= 0);
        notOpen += r.advertisedNotOpen;
        covered += r.phoneEntriesCovered;
        entries += r.phoneEntries;
        air += r.airShare;
    }
    printf("follow sim data phone (100 runs x 20 s): phone 149 entries covered %u/%u (mask: 4 of 14 by the gap); "
           "advertised-but-closed %u; air %.1f %%\n", covered, entries, notOpen, 100.0 * air / 100);
    assert(notOpen == 0);
    printf("awdl_follow_windows: ok\n");
    return 0;
}
