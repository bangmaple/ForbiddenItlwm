// awdl19: AWDL data frames from a peer that the parser refused (stage 16: 121 of the phone's unicast frames to us,
// matching 123 A-MSDU subframes; CoexDataRxMalformed 95). The hardware de-aggregates an A-MSDU and hands each
// subframe on as its own MPDU (Linux iwl_mvm_rx_mpdu_mq only clears the A-MSDU bit on AX210+). A subframe other than
// the last keeps the A-MSDU padding to a 4-byte boundary, so its IPv6 length (or the outer LLC length) is 1..3 bytes
// short of the frame, and parseIPv6DataPayload's exact length check calls it Malformed / Unsupported.
//  -itlawdlrxdiag (now): why each refused frame was refused, by how many bytes its declared length differs, whether
//                        it came as an A-MSDU subframe, and the first payload bytes of a few (LLC, AWDL header, IPv6
//                        version/length/next header/hop limit; never addresses).
//  -itlawdlrxpad (opt-in fix): a frame whose declared length is 1..3 bytes shorter than the frame is trimmed to it and
//                        parsed again; if valid, it goes to macOS at the trimmed length.
// Pure logic, host-tested.
#ifndef AWDLRxPad19_hpp
#define AWDLRxPad19_hpp

#include <stddef.h>
#include <stdint.h>
#include <string.h>

namespace ItlAWDL {

// The frame length the payload declares (802.11 header + the outer LLC header's length, or + 16 + 40 + the IPv6
// payload length), or 0 if it can't tell.
inline size_t rxDeclaredLength19(const uint8_t *f, size_t len)
{
    if (!f || len < 24 || (f[0] != 0x08 && f[0] != 0x88))
        return 0;
    const size_t h = f[0] == 0x88 ? 26 : 24;
    if (len < h + 8)
        return 0;
    const uint8_t *p = f + h;
    static const uint8_t outer[6] = {0xaa, 0xaa, 3, 0, 0, 0};
    if (!memcmp(p, outer, 6))
        return h + 8 + ((size_t(p[6]) << 8) | p[7]);
    if (len < h + 16 + 40)
        return 0;
    const uint8_t *ip = p + 16;
    if ((ip[0] >> 4) != 6)
        return 0;
    return h + 16 + 40 + ((size_t(ip[4]) << 8) | ip[5]);
}

// The trimmed length for a frame 1..3 bytes longer than it declares, else 0.
inline size_t rxPadTrim19(const uint8_t *f, size_t len)
{
    const size_t d = rxDeclaredLength19(f, len);
    return d && d < len && len - d <= 3 ? d : 0;
}

enum RxPadDelta19 : uint8_t { kRdUnknown = 0, kRdShort, kRdExact, kRdPad1to3, kRdLong4to7, kRdLong8, kRdCount };
inline uint8_t rxPadDelta19(const uint8_t *f, size_t len)
{
    const size_t d = rxDeclaredLength19(f, len);
    if (!d)
        return kRdUnknown;
    if (d > len)
        return kRdShort;
    const size_t x = len - d;
    return x == 0 ? kRdExact : x <= 3 ? kRdPad1to3 : x <= 7 ? kRdLong4to7 : kRdLong8;
}

struct RxRefused19 {
    uint32_t byResult[8];          // ParseResult value
    uint32_t delta[kRdCount];
    uint32_t amsdu[3];             // 0 not, 1 A-MSDU subframe, 2 unknown (released from the reorder buffer)
    uint32_t outer;                // carried the extra outer LLC header
    uint32_t trimmed, trimmedRefused;   // -itlawdlrxpad: delivered after trimming / still refused after trimming
    uint8_t sample[4][24];
    uint16_t sampleLen[4];
    uint8_t samples;
    // payload bytes kept: LLC (8) + AWDL header (8) + IPv6 bytes 0..7 (no addresses), or the outer header's 8 + 16
    void note(const uint8_t *f, size_t len, uint8_t result, uint8_t amsduState)
    {
        ++byResult[result & 7];
        ++delta[rxPadDelta19(f, len)];
        ++amsdu[amsduState < 3 ? amsduState : 2];
        if (!f || len < 24)
            return;
        const size_t h = f[0] == 0x88 ? 26 : 24;
        static const uint8_t o[6] = {0xaa, 0xaa, 3, 0, 0, 0};
        if (len >= h + 6 && !memcmp(f + h, o, 6))
            ++outer;
        if (samples < 4 && len > h) {
            // awdl20: a payload that doesn't start with LLC may start with an A-MSDU subframe header (DA, SA,
            // length): its 12 address bytes are never kept; the sample starts at the length field.
            const size_t skip = (len - h >= 3 && f[h] == 0xaa && f[h + 1] == 0xaa && f[h + 2] == 3) ? 0 :
                (len - h > 12 ? 12 : len - h);
            const size_t n = len - h - skip < 24 ? len - h - skip : 24;
            memset(sample[samples], 0, 24);
            memcpy(sample[samples], f + h + skip, n);
            sampleLen[samples] = uint16_t(len);
            ++samples;
        }
    }
};

} // namespace ItlAWDL

#endif
