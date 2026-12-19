// awdl38 (include/AWDLSession38.hpp + PromiscGate32 sessionHoldUS): AirDrop session labels and no Protect during it.
#include <AWDLSession38.hpp>
#include <AWDLPromiscGate32.hpp>
#include <assert.h>
#include <stdio.h>
#include <string.h>

using namespace ItlAWDL;

static size_t label(uint8_t *p, const char *s)
{
    const size_t n = strlen(s);
    p[0] = uint8_t(n);
    memcpy(p + 1, s, n);
    return n + 1;
}

// an AWDL action frame with one TLV of the given type holding `body`
static size_t action(uint8_t *f, uint8_t type, const uint8_t *body, size_t bl)
{
    memset(f, 0, 40);
    f[0] = 0xd0; f[24] = 0x7f; f[25] = 0x00; f[26] = 0x17; f[27] = 0xf2; f[28] = 8; f[30] = 3;
    f[40] = type; f[41] = uint8_t(bl); f[42] = uint8_t(bl >> 8);
    memcpy(f + 43, body, bl);
    return 43 + bl;
}

int main()
{
    uint8_t b[64];
    size_t n = label(b, "_airdrop"); b[n++] = 0xc0; b[n++] = 0x0c;
    assert(labels38(b, n) == kSess38Airdrop);
    n = label(b, "x"); n += label(b + n, "_asquic"); n += label(b + n, "_companion-link");
    assert(labels38(b, n) == (kSess38Asquic | kSess38CLink));
    assert(labels38(b, 3) == 0 && labels38(nullptr, 5) == 0);
    uint8_t t[8] = {8, '_', 'a', 'i', 'r', 'd', 'r', 'o'};   // truncated label
    assert(labels38(t, sizeof(t)) == 0);
    n = label(b, "_airplay");
    assert(labels38(b, n) == 0);

    // mDNS over IPv6/UDP 5353
    uint8_t ip[128] = {0};
    ip[0] = 0x60; ip[6] = 17;
    ip[40] = 0x14; ip[41] = 0xe9; ip[42] = 0x14; ip[43] = 0xe9;
    size_t q = 48 + 12;
    q += label(ip + q, "_companion-link");
    assert(mdnsLabels38(ip, q + 4) == kSess38CLink);
    ip[40] = 0; ip[42] = 0x01;   // not 5353
    assert(mdnsLabels38(ip, q + 4) == 0);

    // action frames: service response TLV (2) counts, request (1) / other TLVs do not
    uint8_t f[128];
    bool hs = false;
    n = label(b, "_asquic");
    size_t fl = action(f, 2, b, n);
    assert(actionLabels38(f, fl, &hs) == kSess38Asquic && hs);
    fl = action(f, 1, b, n);
    assert(actionLabels38(f, fl, &hs) == 0 && !hs);
    f[26] = 0x18;   // not AWDL
    assert(actionLabels38(f, fl, &hs) == 0);
    fl = action(f, 2, b, n);
    assert(actionLabels38(f, fl - 1, &hs) == 0);   // TLV longer than the frame: ignored

    // edges: CLink only when it appears, AirDrop/asquic while present, frames without services ignored
    uint8_t prev = 0;
    assert(sessionCounts38(kSess38CLink, true, prev));
    assert(!sessionCounts38(kSess38CLink, true, prev));
    assert(!sessionCounts38(0, false, prev) && prev == kSess38CLink);
    assert(!sessionCounts38(0, true, prev) && prev == 0);
    assert(sessionCounts38(kSess38CLink, true, prev));
    assert(sessionCounts38(kSess38Asquic | kSess38CLink, true, prev));
    assert(sessionCounts38(kSess38Asquic | kSess38CLink, true, prev));
    assert(sessionCounts38(kSess38Airdrop, true, prev));

    // gate: router failing during a session -> no Protect while activity is within sessionHoldUS
    const uint64_t S = 1000000;
    PromiscGate32 g; memset(&g, 0, sizeof(g));
    g.noProbe = true; g.holdUS = 30 * S; g.sessionHoldUS = 30 * S;
    uint32_t ok = 100, fail = 0;
    g.step(1 * S, true, 0, ok, fail);                 // Off -> Backoff (no activity)
    assert(g.state == PromiscGate32::Backoff);
    uint64_t act = 2 * S;
    assert(g.step(2 * S, true, act, ok, fail) && g.state == PromiscGate32::Active);
    for (uint64_t now = 4 * S; now <= 30 * S; now += 2 * S) {   // activity ends at 2 s; router dead from here on
        fail += 20;
        assert(g.step(now, true, act, ok, fail));
        assert(g.state == PromiscGate32::Active);
    }
    assert(g.protects == 0 && g.protectsHeld >= 10);
    fail += 20;
    assert(!g.step(34 * S, true, act, ok, fail));     // 32 s after the last activity: hold over
    assert(g.state == PromiscGate32::Backoff || g.state == PromiscGate32::Protect);
    // without sessionHoldUS: Protect as before
    PromiscGate32 h; memset(&h, 0, sizeof(h));
    h.noProbe = true; h.holdUS = 30 * S;
    ok = 100; fail = 0;
    h.step(1 * S, true, 0, ok, fail);
    assert(h.step(2 * S, true, 2 * S, ok, fail));
    fail += 20;
    assert(h.step(4 * S, true, 2 * S, ok, fail));      // the sample still holds the activity
    fail += 20;
    assert(!h.step(6 * S, true, 2 * S, ok, fail) && h.state == PromiscGate32::Protect && h.protectsHeld == 0);
    puts("awdl_session38: ok");
    return 0;
}
