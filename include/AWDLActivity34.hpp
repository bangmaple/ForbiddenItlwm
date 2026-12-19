// awdl34 (opt-in -itlawdlactivity): what counts as "AirDrop in use" for the PROMISC gate and the router recovery.
// Stage 53: the gate keyed on unicast AWDL data only, so a Mac -> iPhone send (22:08:30) spent its whole resolve phase
// (no data yet) with PROMISC off and failed (resolveFailure). Besides unicast data, these now count:
//   - an mDNS packet we send on awdl0 that names "_airdrop" (the Mac browsing/resolving AirDrop; AirPlay's own awdl0
//     browses don't count),
//   - an AWDL action frame we send that carries a service-request TLV (type 1: the D2D resolve),
//   - a unicast AWDL action/management frame addressed to us (a peer talking to us).
// Pure logic, host-tested.
#ifndef AWDLActivity34_hpp
#define AWDLActivity34_hpp

#include <stddef.h>
#include <stdint.h>
#include <string.h>

namespace ItlAWDL {

// ip: an IPv6 packet. True for UDP to or from port 5353 whose payload holds the DNS label "_airdrop".
inline bool mdnsNamesAirdrop34(const uint8_t *ip, size_t n)
{
    if (!ip || n < 48 + 12 || (ip[0] >> 4) != 6 || ip[6] != 17)
        return false;
    const uint8_t *u = ip + 40;
    const uint16_t sp = uint16_t(u[0] << 8 | u[1]), dp = uint16_t(u[2] << 8 | u[3]);
    if (sp != 5353 && dp != 5353)
        return false;
    static const uint8_t label[9] = {8, '_', 'a', 'i', 'r', 'd', 'r', 'o', 'p'};
    const uint8_t *d = u + 8;
    const size_t dl = n - 48;
    for (size_t i = 12; i + sizeof(label) <= dl; ++i)
        if (d[i] == 8 && !memcmp(d + i, label, sizeof(label)))
            return true;
    return false;
}

} // namespace ItlAWDL

#endif
