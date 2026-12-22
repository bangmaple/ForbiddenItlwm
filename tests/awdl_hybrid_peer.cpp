// Host checks for the peer-aware hybrid and the 5 GHz own-channel picker (AWDLHybridPeer.hpp).
#include <AWDLHybridPeer.hpp>
#include <cassert>
#include <cstdio>
using namespace ItlAWDL;

int main() {
    unsigned cases = 0;
    uint8_t seq[16] = {6, 6, 149, 0, 0, 0, 153, 153, 6, 0, 149, 0, 0, 0, 153, 153};
    assert(peerWifiChannel(seq) == 153);
    seq[14] = 6;
    assert(peerWifiChannel(seq) == 0);
    const uint8_t idle[16] = {};
    assert(peerWifiChannel(idle) == 0);
    cases += 3;

    SameChannelEvidence ev;
    const uint64_t t = 1000000000;
    assert(!ev.fresh(t, kSameChannelLifeUS));
    ev.note(36, 153, t);   // another channel
    ev.note(0, 153, t);
    assert(!ev.fresh(t, kSameChannelLifeUS));
    ev.note(153, 153, t);
    assert(ev.fresh(t + 5000000, kSameChannelLifeUS) && !ev.fresh(t + kSameChannelLifeUS, kSameChannelLifeUS));
    cases += 3;

    ShareTrial s;
    assert(!s.step(false, true, t, 0));                 // switch off: GO as before
    assert(!s.step(true, false, t, 0));                 // no same-channel peer: GO as before
    assert(s.step(true, true, t, 0) && s.startUS == t);   // trial starts shared
    assert(s.step(true, true, t + 19000000, 0));
    assert(!s.step(true, true, t + kShareTrialUS, 0) && s.blockUntilUS == t + kShareTrialUS + kShareBlockUS);   // no data: GO, blocked
    assert(!s.step(true, true, t + kShareTrialUS + 1000000, 0));   // block holds
    const uint64_t u = t + kShareTrialUS + kShareBlockUS;
    assert(s.step(true, true, u, 0));                   // block over: another trial
    assert(s.step(true, true, u + 60000000, 5));        // data flowed: stays shared
    s.reset();
    assert(s.startUS == 0);
    cases += 8;

    const OwnCandidate a[2] = {{149, true, 3}, {44, true, 1}};
    assert(pickQuiet5G(a, 2) == 44);
    const OwnCandidate b[2] = {{149, true, 2}, {44, true, 2}};
    assert(pickQuiet5G(b, 2) == 149);
    const OwnCandidate c[2] = {{149, false, 0}, {44, false, 0}};   // this machine: 149 overlaps 153/80, 44 is passive
    assert(pickQuiet5G(c, 2) == 0);
    const OwnCandidate d[2] = {{149, false, 0}, {44, true, 9}};
    assert(pickQuiet5G(d, 2) == 44 && pickQuiet5G(d, 0) == 0);
    cases += 4;
    printf("awdl_hybrid_peer: %u checks ok\n", cases);
    return 0;
}
