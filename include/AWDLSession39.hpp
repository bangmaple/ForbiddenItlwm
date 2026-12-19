// awdl39 (opt-in -itlawdlsession2, itlawdlcfg bit 39): the AirDrop session, with idle background AWDL left out.
// Stage 60 (boot 00:21:33): awdl38's session was held open from boot. ITLInfraCtl: peers' _asquic 157 and
// _companion-link 58, our mDNS _asquic|_companion-link 52, plus unicast AWDL data every few seconds (rapportd and
// the like). So PROMISC stayed on and the router link degraded. Now there are two kinds of signal:
//   weak   - discovery: our _airdrop mDNS, our service request, a unicast action frame to us, and a service name
//            (_airdrop/_asquic/_companion-link) in our mDNS, our advertised services or a peer's. A name counts only
//            when it APPEARS (not seen for kEdgeQuietUS). A weak session lasts kWeakHoldUS after the last weak
//            signal, but at most kCapUS from its start; after the cap, weak signals are ignored until there has been
//            kRearmQuietUS without one.
//   strong - a transfer: unicast AWDL data (to or from us) of at least kStrongBytes in one kBinUS bin. Held
//            kStrongHoldUS after the last strong bin, never capped; it also restarts the weak cap.
// activityUS() is what the PROMISC gate gets as "last activity"; lastStrongUS is what holds off its Protect.
// Pure logic, host-tested.
#ifndef AWDLSession39_hpp
#define AWDLSession39_hpp

#include <stdint.h>

namespace ItlAWDL {

struct Session39 {
    static constexpr uint64_t kWeakHoldUS = 30000000, kCapUS = 120000000, kRearmQuietUS = 60000000,
        kStrongHoldUS = 30000000, kBinUS = 1000000, kEdgeQuietUS = 60000000;
    static constexpr uint32_t kStrongBytes = 65536;
    // weak sources
    enum Weak : uint8_t {
        kWOurAirdropMdns = 0, kWSvcRequest, kWUcastAction, kWOurAirdrop, kWOurAsquic, kWOurCLink, kWPeerAirdrop,
        kWPeerAsquic, kWPeerCLink, kWMdnsAsquic, kWMdnsCLink, kWOurUcast, kWPeerUcast, kWCount   // awdl48: +ucast
    };
    uint64_t startUS, lastWeakUS, lastStrongUS, binStartUS;
    uint32_t binBytes, lastBinBytes;
    bool capped;
    uint64_t seenUS[kWCount];      // a name's last sighting (for the "appears" rule); any source's last count
    uint64_t weakLastUS[kWCount];
    uint32_t weakCount[kWCount], weakSeen[kWCount], weakIgnored, strongBins, caps;

    static bool within(uint64_t t, uint64_t now, uint64_t span) { return t && now >= t && now - t < span; }

    // a name sighting: counts only when it was not seen for kEdgeQuietUS
    bool sighting(Weak w, uint64_t now)
    {
        if (w >= kWCount)
            return false;
        ++weakSeen[w];
        const bool appears = !within(seenUS[w], now, kEdgeQuietUS);
        seenUS[w] = now;
        if (appears)
            weak(w, now);
        return appears;
    }
    void weak(Weak w, uint64_t now)
    {
        if (w >= kWCount)
            return;
        update(now);
        if (capped) {
            if (!within(lastWeakUS, now, kRearmQuietUS)) {
                capped = false;
            } else {
                lastWeakUS = now;   // still noisy: stay capped
                ++weakIgnored;
                return;
            }
        }
        if (!within(lastWeakUS, now, kWeakHoldUS) || !startUS)
            startUS = now;
        lastWeakUS = now;
        weakLastUS[w] = now;
        ++weakCount[w];
    }
    // unicast AWDL data to or from us
    void data(uint64_t now, uint32_t bytes)
    {
        if (!binStartUS || now < binStartUS || now - binStartUS >= kBinUS) {
            lastBinBytes = binBytes;
            binStartUS = now;
            binBytes = 0;
        }
        binBytes += bytes;
        if (binBytes >= kStrongBytes) {
            if (!within(lastStrongUS, now, kBinUS))
                ++strongBins;
            lastStrongUS = now;
            startUS = now;   // a transfer restarts the discovery cap
            capped = false;
        }
    }
    // the weak cap
    void update(uint64_t now)
    {
        if (!capped && startUS && within(lastWeakUS, now, kWeakHoldUS) && now >= startUS && now - startUS >= kCapUS &&
            !within(lastStrongUS, now, kStrongHoldUS)) {
            capped = true;
            ++caps;
        }
    }
    bool weakActive(uint64_t now) const
    {
        return !capped && startUS && within(lastWeakUS, now, kWeakHoldUS) && now >= startUS && now - startUS < kCapUS;
    }
    bool strongActive(uint64_t now) const { return within(lastStrongUS, now, kStrongHoldUS); }
    // the gate's "last activity": recent enough for its 30 s hold only while a session is on
    uint64_t activityUS(uint64_t now)
    {
        update(now);
        uint64_t a = strongActive(now) ? lastStrongUS : 0;
        if (weakActive(now) && lastWeakUS > a)
            a = lastWeakUS;
        return a;
    }
};

} // namespace ItlAWDL

#endif
