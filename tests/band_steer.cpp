// wifi-btcoex-20261220 (include/ItlBandSteer.h): 0x200 roam back to 5 GHz.
#include <ItlBandSteer.h>
#include <assert.h>
#include <stdio.h>

int main() {
    // IWX: max_rssi 67 (-33 - -100), rssi = dBm + 100, net80211 5 GHz ratio threshold 40 %
    assert(!itl_steer_to_5ghz(1, 1, 34, 67, 40));   // -66 dBm: not yet
    assert(itl_steer_to_5ghz(1, 1, 35, 67, 40));    // -65 dBm: leave
    assert(itl_steer_to_5ghz(1, 1, 60, 67, 40));
    assert(!itl_steer_to_5ghz(0, 1, 60, 67, 40));   // already on 5 GHz
    assert(!itl_steer_to_5ghz(1, 0, 60, 67, 40));   // candidate is 2.4 GHz
    assert(!itl_steer_to_5ghz(1, 1, 60, 0, 40));
    // 12-20 01:28 case: 5 GHz node at -77 dBm (23) must not pull us back
    assert(!itl_steer_to_5ghz(1, 1, 23, 67, 40));
    // gap to the weak-node roam threshold (27 = -73 dBm) is 8 dB
    assert(27 + 8 == 35);
    // intervals
    assert(itl_steer_arm_ms(0) == ITL_STEER_FIRST_MS);
    assert(itl_steer_next_ms(0) == 240000u && itl_steer_next_ms(240000u) == 480000u);
    assert(itl_steer_next_ms(960000u) == ITL_STEER_MAX_MS && itl_steer_next_ms(ITL_STEER_MAX_MS) == ITL_STEER_MAX_MS);
    assert(itl_steer_arm_ms(5000000u) == ITL_STEER_MAX_MS);
    // wifi-btcoex2: candidate must transmit as its own BSSID (12-20 02:37 foreign 11a transmitter case)
    const uint8_t ap[6] = {0x02, 1, 2, 3, 4, 5}, other[6] = {0x02, 9, 9, 9, 9, 9}, lastByte[6] = {0x02, 1, 2, 3, 4, 6};
    assert(itl_bss_ta_ok(ap, ap));
    assert(!itl_bss_ta_ok(other, ap));
    assert(!itl_bss_ta_ok(lastByte, ap));
    puts("band_steer ok");
    return 0;
}
