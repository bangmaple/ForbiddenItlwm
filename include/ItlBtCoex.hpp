// wifi-btcoex-20261220: Bluetooth coexistence per link, as Linux iwlmvm does it for AX210-family firmware
// (drivers/net/wireless/intel/iwlwifi/mvm/coex.c iwl_mvm_rx_bt_coex_old_notif / iwl_mvm_bt_notif_per_link,
// mvm/tx.c iwl_mvm_get_tx_ant, cfg/rf-gf.c .non_shared_ant = ANT_B).
// The firmware reports Bluetooth activity in BT_PROFILE_NOTIFICATION (0xce). Until this build the driver dropped it
// ("unhandled firmware response 0xce"), so on 2.4 GHz the station kept both receive chains busy (no SMPS) and sent
// its host-rated frames on antenna A, the antenna it shares with Bluetooth, while AirPods A2DP was streaming.
// Pure logic, host-tested (tests/bt_coex.cpp).
#ifndef ItlBtCoex_hpp
#define ItlBtCoex_hpp

#include <stddef.h>
#include <stdint.h>

namespace ItlBtCoex {

// enum iwl_bt_activity_grading (fw/api/coex.h)
enum : uint32_t { kOff = 0, kOnNoConnection = 1, kLowTraffic = 2, kHighTraffic = 3, kVeryHighTraffic = 4 };

// struct iwl_bt_coex_prof_old_notif, BT_COEX_PROFILE_NTFY_API_S_VER_4/5 (little endian).
struct Notif {
    uint32_t mboxMsg[4];
    uint32_t msgIdx;
    uint32_t ciCompliance;
    uint32_t primaryChLut;
    uint32_t secondaryChLut;
    uint32_t activityGrading;
    uint8_t ttcStatus;
    uint8_t rrcStatus;
    uint8_t wifiLossLowRssi;
    uint8_t wifiLossMidHighRssi;
} __attribute__((packed));
static_assert(sizeof(Notif) == 40, "BT_COEX_PROFILE_NTFY layout");

// Our receive-side spatial multiplexing power save, as signalled to the AP.
enum class Smps : uint8_t { Off = 0, Dynamic = 1, Static = 2 };

// iwl_mvm_bt_notif_per_link for a station link: SMPS only on 2.4 GHz while associated; static from very high
// Bluetooth traffic with Coex Schema 2 firmware (high traffic without it), dynamic from low traffic; off when the
// firmware runs RRC on the link's PHY.
inline Smps smpsFor(bool station24, bool associated, uint32_t grading, bool schema2, bool rrcOnPhy)
{
    if (!station24 || !associated || rrcOnPhy)
        return Smps::Off;
    if (grading >= (schema2 ? kVeryHighTraffic : kHighTraffic))
        return Smps::Static;
    if (grading >= kLowTraffic)
        return Smps::Dynamic;
    return Smps::Off;
}

// mac80211's receive chains for an SMPS mode (ieee80211_recalc_smps_chanctx): off = as given, dynamic = one idle
// chain, all chains for MIMO, static = one chain. Under static the firmware may not widen one chain back to two for
// diversity (iwl_mvm_rx_diversity_allowed is false while Bluetooth coex asks for static SMPS).
inline void chainsFor(Smps s, uint8_t &chainsStatic, uint8_t &chainsDynamic, bool &diversityAllowed)
{
    diversityAllowed = s != Smps::Static;
    if (s == Smps::Off)
        return;
    chainsStatic = 1;
    if (s == Smps::Static)
        chainsDynamic = 1;
}

// iwl_mvm_get_tx_ant: on 2.4 GHz, while Bluetooth traffic is high, host-rated frames go out on the antenna Wi-Fi
// does not share with Bluetooth. Returns the antenna mask to use, or 0 to keep the usual (toggling) choice.
inline uint8_t txAntFor(bool band24, uint32_t grading, uint8_t validTxAnt, uint8_t nonSharedAnt)
{
    return band24 && grading >= kHighTraffic && (validTxAnt & nonSharedAnt) ? nonSharedAnt : 0;
}

// HT action frame body (after the 24-byte header): category HT (7), action SM Power Save (1), SM Power Control
// field (802.11-2020 9.4.1.23): B0 SM power save enabled, B1 SM mode (1 dynamic, 0 static). Returns 3 or 0.
inline size_t buildSmpsBody(uint8_t *out, size_t cap, Smps s)
{
    if (!out || cap < 3)
        return 0;
    out[0] = 7;
    out[1] = 1;
    out[2] = s == Smps::Off ? 0x00 : s == Smps::Static ? 0x01 : 0x03;
    return 3;
}

inline const char *smpsName(Smps s)
{
    return s == Smps::Off ? "off" : s == Smps::Static ? "static" : "dynamic";
}

}   // namespace ItlBtCoex

#endif
