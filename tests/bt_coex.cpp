// wifi-btcoex-20261220 (include/ItlBtCoex.hpp): Linux iwlmvm BT coex rules for AX210-family firmware.
#include <ItlBtCoex.hpp>
#include <assert.h>
#include <stdio.h>
#include <string.h>

using namespace ItlBtCoex;

int main() {
    // SMPS per iwl_mvm_bt_notif_per_link
    assert(smpsFor(false, true, kVeryHighTraffic, true, false) == Smps::Off);    // 5 GHz: never
    assert(smpsFor(true, false, kVeryHighTraffic, true, false) == Smps::Off);    // not associated
    assert(smpsFor(true, true, kVeryHighTraffic, true, true) == Smps::Off);      // RRC on the PHY
    assert(smpsFor(true, true, kVeryHighTraffic, true, false) == Smps::Static);
    assert(smpsFor(true, true, kHighTraffic, true, false) == Smps::Dynamic);     // schema 2: static only at very high
    assert(smpsFor(true, true, kHighTraffic, false, false) == Smps::Static);     // old schema: static from high
    assert(smpsFor(true, true, kLowTraffic, true, false) == Smps::Dynamic);
    assert(smpsFor(true, true, kOnNoConnection, true, false) == Smps::Off);
    assert(smpsFor(true, true, kOff, true, false) == Smps::Off);
    // chains
    uint8_t s = 2, d = 2; bool div = false;
    chainsFor(Smps::Off, s, d, div); assert(s == 2 && d == 2 && div);
    s = 2; d = 2; chainsFor(Smps::Dynamic, s, d, div); assert(s == 1 && d == 2 && div);
    s = 2; d = 2; chainsFor(Smps::Static, s, d, div); assert(s == 1 && d == 1 && !div);
    // TX antenna (ANT_A 1, ANT_B 2)
    assert(txAntFor(true, kHighTraffic, 3, 2) == 2);
    assert(txAntFor(true, kVeryHighTraffic, 3, 2) == 2);
    assert(txAntFor(true, kLowTraffic, 3, 2) == 0);
    assert(txAntFor(false, kVeryHighTraffic, 3, 2) == 0);
    assert(txAntFor(true, kHighTraffic, 1, 2) == 0);   // no antenna B: keep the usual choice
    // SMPS action body
    uint8_t b[4];
    assert(buildSmpsBody(b, 4, Smps::Off) == 3 && b[0] == 7 && b[1] == 1 && b[2] == 0);
    assert(buildSmpsBody(b, 4, Smps::Static) == 3 && b[2] == 1);
    assert(buildSmpsBody(b, 4, Smps::Dynamic) == 3 && b[2] == 3);
    assert(!buildSmpsBody(b, 2, Smps::Off) && !buildSmpsBody(nullptr, 4, Smps::Off));
    // notification layout: grading at byte 32, ttc/rrc at 36/37
    uint8_t raw[40] = {};
    raw[32] = 3; raw[37] = 0x01;
    Notif n; memcpy(&n, raw, sizeof(n));
    assert(n.activityGrading == 3 && n.rrcStatus == 1 && n.ttcStatus == 0);
    assert(!strcmp(smpsName(Smps::Dynamic), "dynamic"));
    puts("bt_coex ok");
    return 0;
}
