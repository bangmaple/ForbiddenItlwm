// awdl19 -itlawdlsvcmulti (opt-in, with -itlawdlsvcmerge's cache): one service cache per peer instead of one shared
// cache. PeerServiceCache::note() clears itself whenever a frame from another peer arrives, so with two or more Apple
// devices around (stage 16: the user's iPhone, a second iPhone, and another AWDL device) it kept resetting and the
// merge added little for anyone - one candidate for the second iPhone's resolveFailure / missingEndpoint.
// Pure logic, host-tested.
#ifndef AWDLSvcMulti19_hpp
#define AWDLSvcMulti19_hpp

#include <AWDLServiceMerge.hpp>

namespace ItlAWDL {

struct PeerServiceCacheSet {
    static constexpr unsigned kSlots = 4;
    PeerServiceCache slot[kSlots];
    uint64_t usedUS[kSlots];
    uint32_t takeovers;
    void clearAll()
    {
        for (unsigned i = 0; i < kSlots; ++i) {
            slot[i].clear();
            usedUS[i] = 0;
        }
    }
    // The peer's cache; a new peer takes an empty slot, else the least recently used one (cleared).
    PeerServiceCache &forPeer(const uint8_t *peer, uint64_t nowUS)
    {
        unsigned pick = 0;
        for (unsigned i = 0; i < kSlots; ++i) {
            if (slot[i].valid && !memcmp(slot[i].peer, peer, 6)) {
                usedUS[i] = nowUS;
                return slot[i];
            }
        }
        bool empty = false;
        for (unsigned i = 0; i < kSlots; ++i) {
            if (!slot[i].valid) {
                pick = i;
                empty = true;
                break;
            }
            if (usedUS[i] < usedUS[pick])
                pick = i;
        }
        if (!empty)
            ++takeovers;
        slot[pick].clear();
        usedUS[pick] = nowUS;
        return slot[pick];
    }
    unsigned peers() const
    {
        unsigned n = 0;
        for (unsigned i = 0; i < kSlots; ++i)
            n += slot[i].valid ? 1 : 0;
        return n;
    }
    uint32_t resets() const
    {
        uint32_t n = 0;
        for (unsigned i = 0; i < kSlots; ++i)
            n += slot[i].resets;
        return n;
    }
};

} // namespace ItlAWDL

#endif
