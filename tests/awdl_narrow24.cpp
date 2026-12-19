// awdl24 (include/AWDLNarrow24.hpp): OMN encoding and the narrow/restore state machine.
#include <AWDLNarrow24.hpp>
#include <assert.h>
#include <stdio.h>
#include <string.h>

using namespace ItlAWDL;

int main() {
    uint8_t b[4];
    assert(buildOmnBody24(b, 4, kOmn20, 2) == 3 && b[0] == 21 && b[1] == 2 && b[2] == 0x10);   // 20 MHz, 2 NSS
    assert(buildOmnBody24(b, 4, kOmn80, 2) == 3 && b[2] == 0x12);                               // 80 MHz, 2 NSS
    assert(buildOmnBody24(b, 4, kOmn80, 1) == 3 && b[2] == 0x02);
    assert(buildOmnBody24(b, 4, kOmn40, 1) == 3 && b[2] == 0x01);
    assert(buildOmnBody24(b, 4, kOmn160, 2) == 3 && b[2] == 0x17);
    assert(!buildOmnBody24(b, 2, kOmn20, 1) && !buildOmnBody24(nullptr, 4, kOmn20, 1));
    assert(!buildOmnBody24(b, 4, 4, 1) && !buildOmnBody24(b, 4, kOmn20, 0) && !buildOmnBody24(b, 4, kOmn20, 9));
    assert(omnWidthFor24(0) == kOmn20 && omnWidthFor24(1) == kOmn20 && omnWidthFor24(2) == kOmn40);
    assert(omnWidthFor24(3) == kOmn80 && omnWidthFor24(4) == kOmn160 && omnWidthFor24(5) == kOmn160);
    assert(omnWidthFor24(6) == kOmn20 && omnWidthFor24(12) == kOmn20);

    Narrow24 n; memset(&n, 0, sizeof(n));
    const uint64_t S = 1000000;
    // off / not engaged / no overlap / not associated: nothing
    assert(n.decide(0, false, true, true, true, true) == NarrowAct24::None);
    assert(n.decide(0, true, true, false, true, true) == NarrowAct24::None);
    assert(n.decide(0, true, true, true, false, true) == NarrowAct24::None);
    assert(n.decide(0, true, false, true, true, true) == NarrowAct24::None);
    assert(n.decide(0, true, true, true, true, false) == NarrowAct24::None && n.skippedNotWide == 1);   // already 20
    // engaged with overlap: narrow
    NarrowAct24 a = n.decide(1 * S, true, true, true, true, true);
    assert(a == NarrowAct24::Narrow); n.noteResult(a, true); assert(n.narrow && n.narrows == 1);
    // stays narrow while engaged; windows stop: 30 s later restore
    assert(n.decide(5 * S, true, true, true, true, true) == NarrowAct24::None);
    assert(n.decide(10 * S, true, true, false, true, true) == NarrowAct24::None);
    assert(n.decide(34 * S, true, true, false, true, true) == NarrowAct24::None);
    a = n.decide(35 * S, true, true, false, true, true);
    assert(a == NarrowAct24::Restore); n.noteResult(a, true); assert(!n.narrow && n.restores == 1);
    // engaged again: narrow again
    a = n.decide(40 * S, true, true, true, true, true); assert(a == NarrowAct24::Narrow); n.noteResult(a, true);
    // the overlap goes away (listener moved): restore after the idle time too
    assert(n.decide(41 * S, true, true, true, false, true) == NarrowAct24::None);
    assert(n.decide(70 * S, true, true, true, false, true) == NarrowAct24::Restore);
    // disassociation while narrow: state forgets (the new association starts wide), no command
    assert(n.decide(71 * S, true, false, true, true, true) == NarrowAct24::None && !n.narrow);
    // flag off while narrow: restore at once
    a = n.decide(80 * S, true, true, true, true, true); n.noteResult(a, true);
    assert(n.decide(81 * S, false, true, true, true, true) == NarrowAct24::Restore);
    // three failures: off for the boot; while narrow it restores
    Narrow24 f; memset(&f, 0, sizeof(f));
    for (int i = 0; i < 3; ++i) { a = f.decide(i * S, true, true, true, true, true); assert(a == NarrowAct24::Narrow); f.noteResult(a, false); }
    assert(f.off && f.errors == 3 && f.decide(10 * S, true, true, true, true, true) == NarrowAct24::None);
    f.noteResult(NarrowAct24::None, false); assert(f.errors == 3);
    printf("awdl_narrow24: ok\n");
    return 0;
}
