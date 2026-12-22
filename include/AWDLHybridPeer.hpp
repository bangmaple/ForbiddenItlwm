// airdrop-hybrid-20261222 (0.7.13): peer-aware hybrid (var 9 <-> var 12) and the 5 GHz own-channel picker, as pure functions
// so the host tests can run them (tests/awdl_hybrid_peer.cpp). No firmware or radio here.
#pragma once
#include <stdint.h>

namespace ItlAWDL {

// Runtime switch (sysctl debug.itl_hybrid_peer): 0 = as before, bit 0 = shared-first for a peer on the station's
// channel, bit 1 = the own-channel (var 12) listener may pick a quiet 5 GHz channel instead of 6/20.
constexpr uint32_t kHybridPeerShare = 1, kHybridPeerPick5G = 2, kHybridPeerMask = 3;

// A device's Wi-Fi channel from its 16-slot sequence: Apple gives slots 6, 7, 14 and 15 to the device's own Wi-Fi
// (an iPhone on a router on 36 showed 36 exactly there). 0 when the four disagree or are empty.
inline unsigned peerWifiChannel(const uint8_t seq[16])
{
    const unsigned c = seq[6];
    return c && seq[7] == c && seq[14] == c && seq[15] == c ? c : 0U;
}

// Same-channel evidence: the last time a device was heard whose Wi-Fi channel is the station's channel.
struct SameChannelEvidence {
    uint64_t lastUS = 0;
    void note(unsigned peerWifi, unsigned stationCh, uint64_t now)
    {
        if (peerWifi && stationCh && peerWifi == stationCh)
            lastUS = now;
    }
    bool fresh(uint64_t now, uint64_t life) const { return lastUS && now >= lastUS && now - lastUS < life; }
};

constexpr uint64_t kSameChannelLifeUS = 10000000ULL;   // evidence counts for 10 s
constexpr uint64_t kShareTrialUS = 20000000ULL;        // the shared listener gets 20 s to see unicast data
constexpr uint64_t kShareBlockUS = 120000000ULL;       // then shared-first is off for 120 s (the GO runs as before)
// An up GO may go back to the shared listener at a safe point: no unicast data to us for this long. AWDL syncs every 110 TU
// (about 113 ms) and the 16-slot sequence is 16 x 16 TU (about 262 ms); a peer that is sending has data in every awake window, so
// 1 s is at least 8 sync periods and 3 full sequences without a single data frame. Mid-transfer the rate was never below 34/s.
constexpr uint64_t kShareGapUS = 1000000ULL;

// Shared-first trial: asked on each controller tick while macOS has demand. true = stay on / go to the shared
// listener (var 9); false = bring the GO up (var 12) as before. ucastSinceStart = unicast data frames to us since
// the trial began: once data flows on the shared listener the trial is a success and runs until the demand lapses.
struct ShareTrial {
    uint64_t startUS = 0, blockUntilUS = 0;
    void reset() { startUS = 0; }
    void clear() { startUS = 0; blockUntilUS = 0; }   // the switch was written: any old block is stale
    bool step(bool enabled, bool sameChannelFresh, uint64_t now, uint32_t ucastSinceStart)
    {
        if (!enabled || now < blockUntilUS) {
            startUS = 0;
            return false;
        }
        if (startUS && ucastSinceStart)   // data flows on the shared listener: keep it while macOS has demand
            return true;
        if (!sameChannelFresh) {
            startUS = 0;
            return false;
        }
        if (!startUS) {
            startUS = now;
            return true;
        }
        if (ucastSinceStart || now - startUS < kShareTrialUS)
            return true;
        startUS = 0;
        blockUntilUS = now + kShareBlockUS;
        return false;
    }
};

// Is an up GO (var 12) at a safe point to go back to shared? lastUcastUS = the last unicast data frame to us since the GO came up
// (0 = none yet: no transfer in flight). True when none yet, or none for kShareGapUS: a transfer in flight is never cut mid-burst.
inline bool goIdleGap(uint64_t now, uint64_t lastUcastUS)
{
    return !lastUcastUS || (now >= lastUcastUS && now - lastUcastUS >= kShareGapUS);
}

// The own-channel picker. Candidates are Apple's 5 GHz AWDL channels (149, 44), in that order; ok = usable here
// (active, not DFS, not no-IR), clear of the station's 80 MHz block, and named by the peer when it is known.
// bss = access points heard on that channel. The quietest wins, the first on a tie; 0 = none qualifies (use 6/20).
struct OwnCandidate {
    uint8_t channel;
    bool ok;
    uint8_t bss;
};
inline unsigned pickQuiet5G(const OwnCandidate *c, unsigned n)
{
    int best = -1;
    for (unsigned i = 0; i < n; ++i)
        if (c[i].ok && (best < 0 || c[i].bss < c[unsigned(best)].bss))
            best = int(i);
    return best < 0 ? 0U : c[unsigned(best)].channel;
}

}  // namespace ItlAWDL
