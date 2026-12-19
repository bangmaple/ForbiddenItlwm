// -itlwm6g: 6 GHz Operation Information -> BSS width, and the HE 6 GHz Band Capabilities we send (He6Ghz.hpp).
#include <He6Ghz.hpp>
#include <cassert>
#include <cstdio>
using namespace ItlHe6;

static bool all(unsigned, unsigned) { return true; }
static bool none(unsigned, unsigned) { return false; }
// Only 80 MHz and narrower spans are usable (e.g. a card without 160 MHz channels set up).
static bool upTo80(unsigned, unsigned width) { return width <= 80; }

int main() {
    assert(mhz(1) == 5955 && mhz(37) == 6135 && mhz(2) == 5935 && mhz(233) == 7115);
    assert(validNumber(1) && validNumber(233) && !validNumber(2) && !validNumber(3) && !validNumber(237));

    // 80 MHz on 37 (block 33-45, CCFS0 39): no VHT info, no co-hosted BSS.
    const uint8_t op80[9] = {37, 2, 39, 0, 6};
    Chandef d = chandef(37, mhz(37), kOp6GhzInfo, op80, sizeof(op80), true, all);
    assert(d.ok && d.width == 80 && d.centre == mhz(39));
    // Same with VHT info (3 bytes) and co-hosted BSS indicator (1 byte) in front.
    const uint8_t op80b[9] = {0, 0, 0, 0, 37, 2, 39, 0, 6};
    d = chandef(37, mhz(37), kOp6GhzInfo | kOpVhtInfo | kOpCoHosted, op80b, sizeof(op80b), true, all);
    assert(d.ok && d.width == 80 && d.centre == mhz(39));
    // Truncated: the info would run past the stored bytes.
    d = chandef(37, mhz(37), kOp6GhzInfo | kOpVhtInfo | kOpCoHosted, op80b, 8, true, all);
    assert(!d.ok);
    // No 6 GHz information at all.
    d = chandef(37, mhz(37), 0, op80, sizeof(op80), true, all);
    assert(!d.ok);
    // Another primary than the channel we heard it on.
    d = chandef(33, mhz(33), kOp6GhzInfo, op80, sizeof(op80), true, all);
    assert(!d.ok);

    // 160 MHz on 37: CCFS0 39 (the 80 MHz half), CCFS1 47 (160 MHz centre, 33-61).
    const uint8_t op160[9] = {37, 3, 39, 47, 6};
    d = chandef(37, mhz(37), kOp6GhzInfo, op160, sizeof(op160), true, all);
    assert(d.ok && d.width == 160 && d.centre == mhz(47));
    // Without 160 MHz capability: the 80 MHz half.
    d = chandef(37, mhz(37), kOp6GhzInfo, op160, sizeof(op160), false, all);
    assert(d.ok && d.width == 80 && d.centre == mhz(39));
    // 160 MHz span not usable: 80 MHz half that holds the primary (centre 47 - 40 MHz = 39).
    d = chandef(37, mhz(37), kOp6GhzInfo, op160, sizeof(op160), true, upTo80);
    assert(d.ok && d.width == 80 && d.centre == mhz(39));
    // Primary in the upper half: 53 in 49-61, 80 MHz centre 55, 160 MHz centre 47.
    const uint8_t op160u[9] = {53, 3, 55, 47, 6};
    d = chandef(53, mhz(53), kOp6GhzInfo, op160u, sizeof(op160u), true, upTo80);
    assert(d.ok && d.width == 80 && d.centre == mhz(55));
    // Nothing wider than 20 usable.
    d = chandef(37, mhz(37), kOp6GhzInfo, op160, sizeof(op160), true, none);
    assert(d.ok && d.width == 20 && d.centre == mhz(37));
    // 40 MHz on 37 (pair 37-41, CCFS0 39).
    const uint8_t op40[9] = {37, 1, 39, 0, 6};
    d = chandef(37, mhz(37), kOp6GhzInfo, op40, sizeof(op40), true, all);
    assert(d.ok && d.width == 40 && d.centre == mhz(39));
    // A centre that doesn't hold the primary (bogus CCFS0): 20 MHz.
    const uint8_t opBad[9] = {37, 2, 55, 0, 6};
    d = chandef(37, mhz(37), kOp6GhzInfo, opBad, sizeof(opBad), true, all);
    assert(d.ok && d.width == 20 && d.centre == mhz(37));
    // 20 MHz.
    const uint8_t op20[9] = {5, 0, 5, 0, 6};
    d = chandef(5, mhz(5), kOp6GhzInfo, op20, sizeof(op20), true, all);
    assert(d.ok && d.width == 20 && d.centre == mhz(5));

    // Band capabilities: A-MPDU spacing 4 us (5 << 2), VHT exponent 7, max MPDU 11454 (2),
    // SM power save disabled (3 << 2), no antenna pattern bits.
    const uint16_t capa = bandCapa(5 << 2, (7u << 23) | 2u, 3 << 2);
    assert((capa & 7) == 5 && ((capa >> 3) & 7) == 7 && ((capa >> 6) & 3) == 2 && ((capa >> 9) & 3) == 3);
    assert(!(capa & 0x3000) && !(capa & 0x0100) && !(capa & 0xc800));
    assert(bandCapa(0, 0x30000000u, 0) == 0x3000);
    std::puts("HE 6 GHz operation chandef and band capabilities: passed");
    return 0;
}
