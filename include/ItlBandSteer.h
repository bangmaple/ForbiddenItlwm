/*
 * wifi-btcoex-20261220, itlaudit 0x200 "roam": the way back to 5 GHz.
 * The 0x200 roam leaves a node only when its RSSI is below net80211's threshold, so after a weak 5 GHz node made it
 * leave for the same network's 2.4 GHz node (12-20 01:28: 5 GHz -77 dBm, 2.4 GHz -53 dBm), a strong 2.4 GHz link
 * never scanned again and stayed on 2.4 GHz for good, sharing the air and an antenna with Bluetooth audio. macOS
 * asks the driver for a dual-band roam profile with a 5 GHz boost (ROAM_PROFILE_CONFIG), which this driver cannot
 * apply (0xe00002c7), so the driver does the band check itself: while associated on 2.4 GHz with a good signal it
 * runs a roam scan every 2 minutes, doubling up to 32 minutes while no 5 GHz node qualifies, and leaves for a
 * 5 GHz/6 GHz node of the same network that is at least 12 points of net80211's RSSI ratio above its 5 GHz
 * threshold (40 % + 12 = 52 % of IWX's 67 dB span: about -65 dBm, Apple's ROAM_PROF_RSSI_BOOST_THRESH_5G region).
 * The 8-point gap to the weak-node roam (-73 dBm) keeps the two directions from ping-ponging.
 * Plain C (net80211 is C), host-tested in tests/band_steer.cpp.
 */
#ifndef ItlBandSteer_h
#define ItlBandSteer_h

#include <stdint.h>

#define ITL_STEER_FIRST_MS   120000u     /* first band check 2 min after the 2.4 GHz association */
#define ITL_STEER_MAX_MS     1920000u    /* back-off cap: 32 min */
#define ITL_STEER_5GHZ_MARGIN_PCT 12u    /* above net80211's 5 GHz RSSI ratio threshold */

/* Next interval after a band check that found no qualifying 5 GHz node (0 = never checked yet). */
static inline uint32_t itl_steer_next_ms(uint32_t cur)
{
    if (cur < ITL_STEER_FIRST_MS)
        return 2 * ITL_STEER_FIRST_MS;
    return cur >= ITL_STEER_MAX_MS / 2 ? ITL_STEER_MAX_MS : 2 * cur;
}

/* Interval to arm now. */
static inline uint32_t itl_steer_arm_ms(uint32_t cur)
{
    return cur < ITL_STEER_FIRST_MS ? ITL_STEER_FIRST_MS : (cur > ITL_STEER_MAX_MS ? ITL_STEER_MAX_MS : cur);
}

/* Leave the 2.4 GHz node for this candidate? rssi/maxRssi in net80211 units; thresholdPct = 5 GHz ratio threshold. */
static inline int itl_steer_to_5ghz(int cur24, int cand5, unsigned candRssi, unsigned maxRssi, unsigned thresholdPct)
{
    if (!cur24 || !cand5 || !maxRssi)
        return 0;
    return candRssi * 100u / maxRssi >= thresholdPct + ITL_STEER_5GHZ_MARGIN_PCT;
}

/* wifi-btcoex2: a join or roam candidate must be the BSS itself: its transmitter address equal to its BSSID. net80211
 * keys a node by the transmitter (addr2) and copies the BSSID from addr3 of every beacon/probe response, so a foreign
 * device that sends such frames with another BSS's BSSID in addr3 passes the pinned-BSSID check. On 12-20 02:37 a
 * legacy 11a device (no HT/VHT, no WME) did that for the home node and was the stronger candidate: we associated
 * through it at 54 Mbps OFDM without QoS. An infrastructure AP always sends with addr2 == addr3 (net80211 here builds
 * no nodes for nontransmitted multiple-BSSID profiles). */
static inline int itl_bss_ta_ok(const uint8_t *macaddr, const uint8_t *bssid)
{
    int i;
    for (i = 0; i < 6; i++)
        if (macaddr[i] != bssid[i])
            return 0;
    return 1;
}

#endif
