// awdl20 (opt-in -itlawdlamsdusplit): AWDL A-MSDUs from a peer, split into one data frame per subframe.
// Stage 22 (15:57): the phone's A-MSDUs reach the driver whole: after the QoS header comes a 14-byte subframe header
// (DA 6, SA 6, big-endian length), the subframe (LLC, AWDL header, IPv6), padding to a 4-byte boundary, the next
// subframe... (the A-MSDU bit is cleared in iwx_rx_mpdu_mq, so the parser saw the DA as payload: "not AWDL").
// Each subframe becomes an ordinary AWDL data frame: the MPDU's header with addr1 = DA and addr2 = SA, then the
// subframe body. Pure logic, host-tested.
#ifndef AWDLAmsdu20_hpp
#define AWDLAmsdu20_hpp

#include <stddef.h>
#include <stdint.h>
#include <string.h>

namespace ItlAWDL {

struct AmsduSub20 { uint16_t off, len; };   // the subframe header's offset in the frame, the subframe body's length
constexpr unsigned kAmsduMaxSub20 = 16;

// Subframes of an A-MSDU QoS data frame (802.11 header 26 bytes, no HT control), or 0 if it isn't one: the first
// subframe's DA/SA must be the MPDU's addr1/addr2 and its body must start with LLC/SNAP; every subframe must fit.
inline unsigned amsduSplit20(const uint8_t *f, size_t len, AmsduSub20 *out, unsigned max)
{
    if (!f || !out || !max || len < 26 + 14 + 8 || f[0] != 0x88 || (f[1] & 0x80))
        return 0;
    const size_t h = 26;
    if (memcmp(f + h, f + 4, 6) || memcmp(f + h + 6, f + 10, 6))
        return 0;
    unsigned n = 0;
    size_t off = h;
    while (off < len) {
        if (len - off < 14 + 8 || n >= max)
            return 0;
        const size_t l = (size_t(f[off + 12]) << 8) | f[off + 13];
        if (l < 8 || l > len - off - 14)
            return 0;
        if (f[off + 14] != 0xaa || f[off + 15] != 0xaa || f[off + 16] != 0x03)
            return 0;
        out[n].off = uint16_t(off);
        out[n].len = uint16_t(l);
        ++n;
        const size_t next = off + ((14 + l + 3) & ~size_t(3));
        if (next >= len)
            break;
        // what's left after the padding is either the next subframe or nothing
        off = next;
    }
    return n;
}

// One subframe as an AWDL data frame in out: header (addr1 = DA, addr2 = SA), then the body. Returns its length.
inline size_t amsduBuild20(const uint8_t *f, const AmsduSub20 &s, uint8_t *out, size_t cap)
{
    const size_t h = 26;
    if (!f || !out || cap < h + s.len)
        return 0;
    memcpy(out, f, h);
    out[24] &= uint8_t(~0x80);              // no A-MSDU bit
    memcpy(out + 4, f + s.off, 6);          // DA
    memcpy(out + 10, f + s.off + 6, 6);     // SA
    memcpy(out + h, f + s.off + 14, s.len);
    return h + s.len;
}

} // namespace ItlAWDL

#endif
