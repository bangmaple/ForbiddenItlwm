// awdl22 (opt-in -itlawdlmdnsqu): our mDNS questions over AWDL ask for unicast answers (QU, RFC 6762 5.4).
// Stage 26 (16:40): unicast from the phone arrives reliably (A-MSDU split: 538 subframes delivered), but its multicast
// mDNS hardly ever (rx-group mDNS responses 1 in the whole boot), so the Mac's own resolve of the phone failed
// (resolveFailure / missingEndpoint) while the phone's resolve of the Mac, answered by us, worked. With the top bit
// of each question's class set, the phone answers to our link-local address by unicast.
// Only queries (QR 0) to UDP port 5353 with no IPv6 extension headers are touched; the UDP checksum is recomputed.
// Pure logic, host-tested.
#ifndef AWDLMdnsQu22_hpp
#define AWDLMdnsQu22_hpp

#include <stddef.h>
#include <stdint.h>

namespace ItlAWDL {

// The UDP checksum over the IPv6 pseudo header and the UDP header + payload (checksum field taken as is).
inline uint16_t udp6Checksum22(const uint8_t *ip, size_t n)
{
    uint32_t sum = 0;
    for (size_t i = 8; i < 40; i += 2)              // source and destination addresses
        sum += uint32_t(ip[i]) << 8 | ip[i + 1];
    const size_t ul = n - 40;
    sum += uint32_t(ul >> 16) + uint32_t(ul & 0xffff);
    sum += 17;
    const uint8_t *u = ip + 40;
    for (size_t i = 0; i + 1 < ul; i += 2)
        sum += uint32_t(u[i]) << 8 | u[i + 1];
    if (ul & 1)
        sum += uint32_t(u[ul - 1]) << 8;
    while (sum >> 16)
        sum = (sum & 0xffff) + (sum >> 16);
    return uint16_t(~sum);
}

struct MdnsQuResult22 { unsigned questions, changed; bool rewritten; };

// ip: an IPv6 packet of n bytes, written in place. Sets QU on every question of an mDNS query and fixes the checksum.
inline MdnsQuResult22 mdnsSetQu22(uint8_t *ip, size_t n)
{
    MdnsQuResult22 r = {0, 0, false};
    if (!ip || n < 40 + 8 + 12 || (ip[0] >> 4) != 6 || ip[6] != 17)
        return r;
    if (((size_t(ip[4]) << 8) | ip[5]) != n - 40)
        return r;
    uint8_t *u = ip + 40;
    if ((uint16_t(u[2] << 8 | u[3])) != 5353 || ((size_t(u[4]) << 8) | u[5]) != n - 40)
        return r;
    uint8_t *d = u + 8;
    const size_t dl = n - 48;
    if (d[2] & 0x80)
        return r;   // a response
    const unsigned qd = unsigned(d[4] << 8 | d[5]);
    size_t off = 12;
    // walk all questions first; change nothing unless every one parses
    size_t classAt[32];
    unsigned found = 0;
    for (unsigned q = 0; q < qd; ++q) {
        for (unsigned guard = 0;; ++guard) {
            if (off >= dl || guard > 128)
                return r;
            const uint8_t c = d[off];
            if (c == 0) {
                ++off;
                break;
            }
            if ((c & 0xc0) == 0xc0) {
                off += 2;
                break;
            }
            if (c & 0xc0)
                return r;
            off += 1 + size_t(c);
        }
        if (off + 4 > dl || found >= 32)
            return r;
        classAt[found++] = off + 2;
        off += 4;
    }
    r.questions = found;
    for (unsigned i = 0; i < found; ++i) {
        if (!(d[classAt[i]] & 0x80)) {
            d[classAt[i]] |= 0x80;
            ++r.changed;
        }
    }
    if (!r.changed)
        return r;
    u[6] = u[7] = 0;
    uint16_t c = udp6Checksum22(ip, n);
    if (!c)
        c = 0xffff;
    u[6] = uint8_t(c >> 8);
    u[7] = uint8_t(c);
    r.rewritten = true;
    return r;
}

} // namespace ItlAWDL

#endif
