// awdl17 (opt-in, with -itlawdlfixdfs2):
//  -itlawdlpktdiag  what the AWDL data frames carry, both ways: ND (NS/NA/RS/RA), mDNS query/response (unicast or
//                   multicast), TCP to/from AirDrop's port 8770 by flags (SYN, SYN-ACK, RST, FIN, data/ACK), other
//                   TCP/UDP (last port kept). Answers "did the peer's SYN to 8770 arrive, did we answer, are mDNS
//                   questions over awdl0 answered".
//  -itlawdlrxdiag   (awdl16) now also classifies frames from a known peer to an address that is neither ours, group
//                   nor the station's: AWDL BSSID in addr3, another known AWDL peer, one of our previous AWDL addresses,
//                   the AP's BSSID, locally administered, plus a salted 16-bit hash histogram (compare-only; no
//                   address is ever printed).
//
// Pure logic only, so the host test can check it.
#ifndef AWDLPktDiag17_hpp
#define AWDLPktDiag17_hpp

#include <stddef.h>
#include <stdint.h>
#include <string.h>

namespace ItlAWDL {

enum PktClass17 : uint8_t {
    kPkNs = 0, kPkNa, kPkRsRa, kPkIcmpOther,
    kPkMdnsQuery, kPkMdnsResponse, kPkUdpOther,
    kPkAdSyn, kPkAdSynAck, kPkAdRst, kPkAdFin, kPkAdData,   // TCP with port 8770 on either side
    kPkTcpOther, kPkOther, kPkCount,
};

struct PktInfo17 {
    uint8_t cls;
    uint16_t otherPort;   // the TCP/UDP destination port of an "other" packet (0 otherwise)
};

// ip: the IPv6 packet (header + payload), n bytes.
inline PktInfo17 classifyIPv6Packet17(const uint8_t *ip, size_t n)
{
    PktInfo17 r = {kPkOther, 0};
    if (!ip || n < 40 || (ip[0] >> 4) != 6)
        return r;
    uint8_t nh = ip[6];
    size_t off = 40;
    // hop-by-hop, routing, destination options: up to three
    for (unsigned i = 0; i < 3 && (nh == 0 || nh == 43 || nh == 60); ++i) {
        if (off + 8 > n)
            return r;
        const uint8_t next = ip[off];
        off += (size_t(ip[off + 1]) + 1) * 8;
        nh = next;
    }
    if (off > n)
        return r;
    const uint8_t *t = ip + off;
    const size_t tn = n - off;
    if (nh == 58) {
        if (tn < 1)
            return r;
        r.cls = t[0] == 135 ? kPkNs : t[0] == 136 ? kPkNa : (t[0] == 133 || t[0] == 134) ? kPkRsRa : kPkIcmpOther;
        return r;
    }
    if (nh == 17) {
        if (tn < 8)
            return r;
        const uint16_t sp = uint16_t(t[0] << 8 | t[1]), dp = uint16_t(t[2] << 8 | t[3]);
        if (sp == 5353 || dp == 5353) {
            // DNS header flags: QR is bit 7 of the third byte
            r.cls = tn >= 8 + 3 && (t[8 + 2] & 0x80) ? kPkMdnsResponse : kPkMdnsQuery;
            return r;
        }
        r.cls = kPkUdpOther;
        r.otherPort = dp;
        return r;
    }
    if (nh == 6) {
        if (tn < 20)
            return r;
        const uint16_t sp = uint16_t(t[0] << 8 | t[1]), dp = uint16_t(t[2] << 8 | t[3]);
        const uint8_t fl = t[13];
        if (sp == 8770 || dp == 8770) {
            r.cls = (fl & 0x04) ? kPkAdRst : (fl & 0x12) == 0x12 ? kPkAdSynAck : (fl & 0x02) ? kPkAdSyn :
                (fl & 0x01) ? kPkAdFin : kPkAdData;
            return r;
        }
        r.cls = kPkTcpOther;
        r.otherPort = dp;
        return r;
    }
    return r;
}

enum PktDir17 : uint8_t { kPdRxUcast = 0, kPdRxGroup, kPdTxUcast, kPdTxGroup, kPdCount };

struct PktDiag17 {
    uint32_t n[kPdCount][kPkCount];
    uint32_t unparsed[kPdCount];
    uint16_t lastTcpPort[kPdCount], lastUdpPort[kPdCount];
    uint32_t mdnsUnicastDst[kPdCount];   // mDNS packets to a unicast IPv6 address
    uint64_t lastAdUS[kPdCount];          // the last 8770 packet
    void note(uint8_t dir, const uint8_t *ip, size_t len, uint64_t now)
    {
        if (dir >= kPdCount)
            return;
        if (!ip || len < 40) {
            ++unparsed[dir];
            return;
        }
        const PktInfo17 p = classifyIPv6Packet17(ip, len);
        ++n[dir][p.cls];
        if (p.cls == kPkTcpOther)
            lastTcpPort[dir] = p.otherPort;
        else if (p.cls == kPkUdpOther)
            lastUdpPort[dir] = p.otherPort;
        if ((p.cls == kPkMdnsQuery || p.cls == kPkMdnsResponse) && ip[24] != 0xff)
            ++mdnsUnicastDst[dir];
        if (p.cls >= kPkAdSyn && p.cls <= kPkAdData)
            lastAdUS[dir] = now;
    }
};

// Frames from a known peer to "another" address: compare-only classes.
enum OtherDst17 : uint8_t {
    kOdAwdlBssid = 0,   // addr3 is AWDL's BSSID (an AWDL frame)
    kOdKnownPeer,       // addr1 is another AWDL peer we know
    kOdOldOurs,         // addr1 is one of our previous AWDL addresses
    kOdApBssid,         // addr1 is the AP's BSSID
    kOdLaa,             // addr1 has the locally administered bit
    kOdCount,
};

inline uint16_t saltedHash16(const uint8_t *a, uint32_t salt)
{
    uint32_t h = 2166136261U ^ salt;
    for (unsigned i = 0; i < 6; ++i) {
        h ^= a[i];
        h *= 16777619U;
    }
    return uint16_t(h ^ (h >> 16));
}

struct OtherDstDiag17 {
    uint32_t cls[kOdCount];
    uint32_t total, data;
    uint16_t hash[4];
    uint32_t hashCount[4];
    uint32_t hashOverflow;
    void note(bool awdlBssid, bool knownPeer, bool oldOurs, bool apBssid, const uint8_t *addr1, bool isData,
              uint32_t salt)
    {
        ++total;
        if (isData)
            ++data;
        if (awdlBssid) ++cls[kOdAwdlBssid];
        if (knownPeer) ++cls[kOdKnownPeer];
        if (oldOurs) ++cls[kOdOldOurs];
        if (apBssid) ++cls[kOdApBssid];
        if (addr1[0] & 0x02) ++cls[kOdLaa];
        const uint16_t h = saltedHash16(addr1, salt);
        for (unsigned i = 0; i < 4; ++i) {
            if (hashCount[i] && hash[i] == h) {
                ++hashCount[i];
                return;
            }
        }
        for (unsigned i = 0; i < 4; ++i) {
            if (!hashCount[i]) {
                hash[i] = h;
                hashCount[i] = 1;
                return;
            }
        }
        ++hashOverflow;
    }
};

// Our previous AWDL addresses (newest first), compare-only.
struct AddrHistory17 {
    uint8_t a[4][6];
    uint8_t count;
    void push(const uint8_t *old)
    {
        for (unsigned i = 0; i < count; ++i)
            if (!memcmp(a[i], old, 6))
                return;
        memmove(a[1], a[0], 6 * 3);
        memcpy(a[0], old, 6);
        if (count < 4)
            ++count;
    }
    bool has(const uint8_t *x) const
    {
        for (unsigned i = 0; i < count; ++i)
            if (!memcmp(a[i], x, 6))
                return true;
        return false;
    }
};

// AWDL action frames (category 127, Apple OUI 00:17:f2, type 8): subtype (0 PSF, 3 MIF), service-response TLVs
// (type 2) and the service update indicator (TLV 6, value bytes 3..4). For our TX: do the frames the phone hears
// carry the Mac's _airdrop._tcp records? For peers' RX: how often their records come.
struct ActInfo17 { bool awdl; uint8_t subtype; uint16_t svc; bool hasSui; uint16_t sui; uint16_t req; };   // awdl23: req = TLV 1 (service request)
inline ActInfo17 parseAwdlAction17(const uint8_t *f, size_t len)
{
    ActInfo17 r = {false, 0, 0, false, 0, 0};
    if (!f || len < 40 || f[0] != 0xd0 || f[24] != 0x7f || f[25] != 0x00 || f[26] != 0x17 || f[27] != 0xf2 || f[28] != 8)
        return r;
    r.awdl = true;
    r.subtype = f[30];
    size_t off = 40;
    while (len - off >= 3) {
        const size_t n = size_t(f[off + 1]) | (size_t(f[off + 2]) << 8);
        if (n > len - off - 3)
            break;
        if (f[off] == 2)
            ++r.svc;
        else if (f[off] == 1)
            ++r.req;
        else if (f[off] == 6 && n >= 5) {
            r.hasSui = true;
            r.sui = uint16_t(f[off + 6] | f[off + 7] << 8);
        }
        off += 3 + n;
    }
    return r;
}
enum ActDir17 : uint8_t { kAdTx = 0, kAdRxPeer = 1, kAdCount = 2 };
struct ActCensus17 {
    uint32_t frames[kAdCount][8];       // by subtype (8+ counted in 7)
    uint32_t withSvc[kAdCount], svcRecords[kAdCount], suiChanges[kAdCount];
    uint16_t lastSui[kAdCount];
    bool suiKnown[kAdCount];
    uint64_t lastSvcUS[kAdCount];
    uint32_t withReq[kAdCount], reqRecords[kAdCount];   // awdl23: frames with service requests (TLV 1)
    void note(uint8_t dir, const ActInfo17 &a, uint64_t now)
    {
        if (dir >= kAdCount || !a.awdl)
            return;
        ++frames[dir][a.subtype < 8 ? a.subtype : 7];
        if (a.req) {
            ++withReq[dir];
            reqRecords[dir] += a.req;
        }
        if (a.svc) {
            ++withSvc[dir];
            svcRecords[dir] += a.svc;
            lastSvcUS[dir] = now;
        }
        if (a.hasSui) {
            if (suiKnown[dir] && lastSui[dir] != a.sui)
                ++suiChanges[dir];
            lastSui[dir] = a.sui;
            suiKnown[dir] = true;
        }
    }
};

} // namespace ItlAWDL

#endif
