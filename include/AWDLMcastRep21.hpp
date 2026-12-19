// awdl21 (opt-in itlawdlmcastrep=N, 2..4, with -itlfixdfs2rocdata): our mDNS group frames repeated in the next
// fixdfs2/ROC windows. With the listener parked, our group frames go out only inside ROC windows (about 25 % of the
// air, timed to the peer's runs on the listener's channel); a peer that isn't listening in that one window never
// hears the query or answer (16:14: 10 queries sent, 1 response heard; Mac -> iPhone resolveFailure). Each mDNS group
// frame (addr1 33:33:00:00:00:fb, UDP 5353) is kept and sent once more in each of the next N-1 windows, at most
// kMcastRepMaxAgeUS after the original (as Eric-AirportItlwm a452e2d repeats multicast across peer windows).
// Pure bookkeeping (the driver keeps the mbufs alongside), host-tested.
#ifndef AWDLMcastRep21_hpp
#define AWDLMcastRep21_hpp

#include <stddef.h>
#include <stdint.h>
#include <string.h>
#include <AWDLDataFrame.hpp>
#include <AWDLPktDiag17.hpp>

namespace ItlAWDL {

constexpr unsigned kMcastRepSlots = 8;
constexpr uint64_t kMcastRepMaxAgeUS = 2000000;

inline bool isMdnsGroupFrame21(const uint8_t *f, size_t len)
{
    static const uint8_t mdns[6] = {0x33, 0x33, 0x00, 0x00, 0x00, 0xfb};
    if (!f || len < 24 || memcmp(f + 4, mdns, 6))
        return false;
    DataFrameView v;
    if (parseDataFrame(f, len, false, &v) != ParseResult::Valid)
        return false;
    const uint8_t c = classifyIPv6Packet17(v.ip.bytes, v.ip.length).cls;
    return c == kPkMdnsQuery || c == kPkMdnsResponse;
}

struct McastRep21 {
    struct Slot { bool used; uint8_t left; uint32_t window; uint64_t addedUS; };
    Slot slot[kMcastRepSlots];
    uint32_t captured, repeated, full, expired;
    // a new frame sent in window w: kept for repeats-1 more windows. Returns its slot or -1 (none free).
    int add(uint32_t w, unsigned repeats, uint64_t now)
    {
        if (repeats < 2)
            return -1;
        for (unsigned i = 0; i < kMcastRepSlots; ++i) {
            if (!slot[i].used) {
                slot[i] = Slot{true, uint8_t(repeats - 1), w, now};
                ++captured;
                return int(i);
            }
        }
        ++full;
        return -1;
    }
    // what to do with slot i in window w now: 0 nothing, 1 send (then noteSent), 2 drop (expired)
    int due(unsigned i, uint32_t w, uint64_t now) const
    {
        if (i >= kMcastRepSlots || !slot[i].used)
            return 0;
        if (now - slot[i].addedUS > kMcastRepMaxAgeUS)
            return 2;
        return slot[i].window != w ? 1 : 0;
    }
    // after a send in window w: true if the slot is now free (its last repeat)
    bool noteSent(unsigned i, uint32_t w)
    {
        ++repeated;
        slot[i].window = w;
        if (--slot[i].left == 0) {
            slot[i].used = false;
            return true;
        }
        return false;
    }
    void drop(unsigned i)
    {
        if (i < kMcastRepSlots && slot[i].used) {
            slot[i].used = false;
            ++expired;
        }
    }
};

} // namespace ItlAWDL

#endif
