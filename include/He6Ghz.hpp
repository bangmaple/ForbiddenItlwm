// -itlwm6g: pure 6 GHz helpers shared by net80211 and the host test (tests/he_6ghz.cpp).
//
// 1. The BSS width from the 6 GHz Operation Information of an HE Operation element
//    (IEEE 802.11ax-2021 9.4.2.249; Linux ieee80211_chandef_he_6ghz_oper()).
// 2. The HE 6 GHz Band Capabilities value we send (9.4.2.263, element extension 59;
//    Linux ieee80211_put_he_6ghz_cap()).
#ifndef HE6GHZ_HPP
#define HE6GHZ_HPP

#include <stddef.h>
#include <stdint.h>

namespace ItlHe6 {

constexpr uint32_t kOpVhtInfo = 0x00004000;     // IEEE80211_HE_OPERATION_VHT_OPER_INFO
constexpr uint32_t kOpCoHosted = 0x00008000;    // IEEE80211_HE_OPERATION_CO_HOSTED_BSS
constexpr uint32_t kOp6GhzInfo = 0x00020000;    // IEEE80211_HE_OPERATION_6GHZ_OP_INFO

// 6 GHz channel number to centre frequency (channel 2 is the odd one at 5935 MHz).
constexpr unsigned mhz(unsigned channel) { return channel == 2 ? 5935 : 5950 + 5 * channel; }
constexpr bool validNumber(unsigned channel) { return channel >= 1 && channel <= 233 && (channel - 1) % 4 == 0; }

struct Chandef {
    bool ok;            // false: no usable 6 GHz Operation Information (HE is then not used)
    unsigned width;     // 20, 40, 80 or 160
    unsigned centre;    // MHz
};

// opt/optLen: the optional part of the HE Operation element after the basic HE-MCS set.
// usable(centre, width): every 20 MHz channel of that span is one we may use.
template <class Usable>
inline Chandef chandef(unsigned primary, unsigned primaryMHz, uint32_t params, const uint8_t *opt, size_t optLen,
                       bool cap160, Usable usable) {
    Chandef out{false, 20, primaryMHz};
    if (!(params & kOp6GhzInfo) || !opt)
        return out;
    size_t off = ((params & kOpVhtInfo) ? 3 : 0) + ((params & kOpCoHosted) ? 1 : 0);
    if (off + 5 > optLen)
        return out;
    const uint8_t *op = opt + off;   // primary, control, ccfs0, ccfs1, minimum rate
    if (op[0] != primary)
        return out;
    out.ok = true;
    const unsigned ccfs0 = op[2], ccfs1 = op[3];
    switch (op[1] & 3) {
    case 1: out.width = 40; out.centre = mhz(ccfs0); break;
    case 2: out.width = 80; out.centre = mhz(ccfs0); break;
    case 3:
        // CCFS1 is the 160 MHz centre, CCFS0 the 80 MHz half that holds the primary.
        out.width = 80; out.centre = mhz(ccfs0);
        if (cap160 && ccfs1 && (ccfs1 > ccfs0 ? ccfs1 - ccfs0 : ccfs0 - ccfs1) == 8) {
            out.width = 160; out.centre = mhz(ccfs1);
        }
        break;
    default: break;
    }
    // The primary has to sit inside the span.
    if (out.width > 20 && (primaryMHz + 10 > out.centre + out.width / 2 || primaryMHz + out.width / 2 < out.centre + 10)) {
        out.width = 20; out.centre = primaryMHz;
    }
    if (out.width == 160 && !usable(out.centre, 160u)) {
        out.width = 80;
        out.centre = primaryMHz < out.centre ? out.centre - 40 : out.centre + 40;
    }
    if (out.width >= 40 && !usable(out.centre, out.width)) {
        out.width = 20; out.centre = primaryMHz;
    }
    return out;
}

// ampduParams: HT A-MPDU parameters byte; vhtcaps/htcaps: our VHT/HT capability fields.
inline uint16_t bandCapa(uint8_t ampduParams, uint32_t vhtcaps, uint16_t htcaps) {
    uint16_t capa = uint16_t((ampduParams & 0x1c) >> 2);         // minimum MPDU start spacing, bits 0-2
    capa |= uint16_t(((vhtcaps >> 23) & 7) << 3);                // maximum A-MPDU length exponent, bits 3-5
    capa |= uint16_t((vhtcaps & 3) << 6);                         // maximum MPDU length, bits 6-7
    capa |= uint16_t(((htcaps & 0x000c) >> 2) << 9);              // SM power save, bits 9-10
    if (vhtcaps & 0x10000000) capa |= 0x1000;                     // RX antenna pattern consistency
    if (vhtcaps & 0x20000000) capa |= 0x2000;                     // TX antenna pattern consistency
    return capa;
}

}  // namespace ItlHe6

#endif
