// awdl38 (opt-in -itlawdlsession, itlawdlcfg bit 38): an AirDrop "session" for the PROMISC gate.
// Stage 57 (00:10-00:13): Mac -> iPhone started with rapportd's on-demand discovery of _companion-link over AWDL, then
// AirDrop over _asquic (QUIC); neither named "_airdrop", so awdl34's activity never saw the start of a send. Now the
// service names "_airdrop", "_asquic" and "_companion-link" count wherever they appear:
//   - in an mDNS packet we send on awdl0 (UDP 5353),
//   - in the service-response TLVs (type 2) of an AWDL action frame we send (macOS advertising its AirDrop / CLink
//     server: the iPhone -> Mac direction starts here, triggered by BLE),
//   - in the service-response TLVs of a peer's AWDL action frame (the phone advertising AirDrop / CLink).
// "_airdrop" and "_asquic" count for as long as they are advertised; "_companion-link" only when it appears (macOS and
// phones may keep a CLink advertisement up for a while).
// Pure logic, host-tested.
#ifndef AWDLSession38_hpp
#define AWDLSession38_hpp

#include <stddef.h>
#include <stdint.h>
#include <string.h>

namespace ItlAWDL {

enum : uint8_t { kSess38Airdrop = 1, kSess38Asquic = 2, kSess38CLink = 4, kSess38Continuous = 3 };

// Length-prefixed DNS labels anywhere in p[0..n).
inline uint8_t labels38(const uint8_t *p, size_t n)
{
    static const char kAirdrop[] = "_airdrop", kAsquic[] = "_asquic", kCLink[] = "_companion-link";
    uint8_t r = 0;
    if (!p)
        return 0;
    for (size_t i = 0; i < n; ++i) {
        const size_t l = p[i];
        if (l != 8 && l != 7 && l != 15)
            continue;
        if (n - i - 1 < l)
            continue;
        const uint8_t *s = p + i + 1;
        if (l == 8 && !memcmp(s, kAirdrop, 8))
            r |= kSess38Airdrop;
        else if (l == 7 && !memcmp(s, kAsquic, 7))
            r |= kSess38Asquic;
        else if (l == 15 && !memcmp(s, kCLink, 15))
            r |= kSess38CLink;
    }
    return r;
}

// ip: an IPv6 packet; the labels in a UDP 5353 payload (after the 12-byte DNS header).
inline uint8_t mdnsLabels38(const uint8_t *ip, size_t n)
{
    if (!ip || n < 48 + 12 || (ip[0] >> 4) != 6 || ip[6] != 17)
        return 0;
    const uint8_t *u = ip + 40;
    const uint16_t sp = uint16_t(u[0] << 8 | u[1]), dp = uint16_t(u[2] << 8 | u[3]);
    if (sp != 5353 && dp != 5353)
        return 0;
    return labels38(u + 8 + 12, n - 48 - 12);
}

// f: an 802.11 AWDL action frame (as parseAwdlAction17 takes it). The labels in its service-response TLVs (type 2);
// *hasSvc tells whether it had any service TLV at all.
inline uint8_t actionLabels38(const uint8_t *f, size_t len, bool *hasSvc)
{
    if (hasSvc)
        *hasSvc = false;
    if (!f || len < 40 || f[0] != 0xd0 || f[24] != 0x7f || f[25] != 0x00 || f[26] != 0x17 || f[27] != 0xf2 || f[28] != 8)
        return 0;
    uint8_t r = 0;
    size_t off = 40;
    while (len - off >= 3) {
        const size_t n = size_t(f[off + 1]) | (size_t(f[off + 2]) << 8);
        if (n > len - off - 3)
            break;
        if (f[off] == 2) {
            if (hasSvc)
                *hasSvc = true;
            r |= labels38(f + off + 3, n);
        }
        off += 3 + n;
    }
    return r;
}

// Whether this sighting counts as activity: the continuous labels always, the others when they were not in the last
// frame with service TLVs (prev). Frames without service TLVs leave prev alone.
inline bool sessionCounts38(uint8_t labels, bool hasSvc, uint8_t &prev)
{
    if (!hasSvc)
        return false;
    const bool r = (labels & kSess38Continuous) || (labels & ~prev);
    prev = labels;
    return r;
}

} // namespace ItlAWDL

#endif
