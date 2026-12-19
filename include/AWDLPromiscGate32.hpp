// awdl32 (opt-in -itlawdlpromiscgate2): the listener's PROMISC gate, second version. Stage 50 (gate v1): a nearby iPhone
// with AWDL up sends action frames all the time, so "a peer frame in the last 30 s" kept the gate Active and the router
// link died for as long as the phone was near. Now:
//   Off      macOS AWDL off.
//   Probe    PROMISC for kProbeUS when AWDL comes on and after every backoff (discovery keeps working).
//   Active   only while unicast AWDL DATA to or from us was seen within kHoldUS (a real AirDrop session).
//   Backoff  PROMISC off for kBackoffUS (so without data at most 15 s of every 60 s), then Probe.
//   Protect  the router-link safety net: sampled every kSampleUS, PROMISC on, no router frame ACKed but >= kFailMin
//            failed, and no unicast AWDL data in the sample -> PROMISC off for kProtectUS, then Probe.
// Pure logic, host-tested.
#ifndef AWDLPromiscGate32_hpp
#define AWDLPromiscGate32_hpp

#include <stdint.h>

namespace ItlAWDL {

struct PromiscGate32 {
    enum State : uint8_t { Off = 0, Probe, Active, Backoff, Protect };
    static constexpr uint64_t kProbeUS = 15000000, kBackoffUS = 45000000, kHoldUS = 10000000, kProtectUS = 30000000,
        kSampleUS = 2000000;
    static constexpr uint32_t kFailMin = 8;
    State state;
    uint64_t sinceUS, sampleUS, lastStepUS, allowedUS, deniedUS;
    uint32_t ok0, fail0;
    bool samplePrimed;
    uint64_t holdUS;   // awdl34: the Active hold (0 = kHoldUS)
    // awdl35: noProbe - no periodic probe without activity (AWDL on -> Backoff, a protect ends in Backoff);
    // listenProbeUS/listenPeriodUS - with noProbe, an optional short probe every listenPeriodUS (0 = none).
    bool noProbe;
    uint64_t listenProbeUS, listenPeriodUS;
    uint32_t probes, actives, backoffs, protects;
    // awdl38: no Protect while the last activity is within sessionHoldUS (0 = Protect as before); counted
    uint64_t sessionHoldUS;
    uint32_t protectsHeld;
    // awdl39: with strongHoldUS set, only a transfer (strongUS, set by the caller before step) holds off Protect, and
    // only it counts as "data in the sample"; degraded: also Protect when failures outnumber 2x the ACKed frames
    uint64_t strongUS, strongHoldUS;
    bool degraded;
    uint32_t degradedProtects;
    static bool recent(uint64_t t, uint64_t now, uint64_t span) { return t && now >= t && now - t < span; }
    bool allowed() const { return state == Probe || state == Active; }
    void enter(State s, uint64_t now)
    {
        state = s;
        sinceUS = now;
        if (s == Probe) ++probes;
        else if (s == Active) ++actives;
        else if (s == Backoff) ++backoffs;
        else if (s == Protect) ++protects;
    }
    // lastUcastUS: the last unicast AWDL data frame to or from us; infraOk/infraFail: cumulative router-TX counters.
    bool step(uint64_t now, bool awdlOn, uint64_t lastUcastUS, uint32_t infraOk, uint32_t infraFail)
    {
        if (lastStepUS && now > lastStepUS)
            (allowed() ? allowedUS : deniedUS) += now - lastStepUS;
        lastStepUS = now;
        // the safety net, before anything else
        if (!samplePrimed) {
            samplePrimed = true;
            sampleUS = now;
            ok0 = infraOk;
            fail0 = infraFail;
        } else if (now - sampleUS >= kSampleUS) {
            const uint32_t dOk = infraOk - ok0, dFail = infraFail - fail0;
            const bool dataInSample = recent(strongHoldUS ? strongUS : lastUcastUS, now, now - sampleUS + 1);
            sampleUS = now;
            ok0 = infraOk;
            fail0 = infraFail;
            const bool dead = !dOk && dFail >= kFailMin;
            const bool bad = dead || (degraded && dFail >= kFailMin && dFail > 2 * dOk);
            if (allowed() && bad && !dataInSample) {
                if (strongHoldUS ? recent(strongUS, now, strongHoldUS)
                                 : (sessionHoldUS && recent(lastUcastUS, now, sessionHoldUS))) {
                    ++protectsHeld;   // awdl38: an AirDrop session goes on; the router waits
                } else {
                    if (!dead)
                        ++degradedProtects;
                    enter(Protect, now);
                    return false;
                }
            }
        }
        if (!awdlOn) {
            state = Off;
            return false;
        }
        const bool data = recent(lastUcastUS, now, holdUS ? holdUS : kHoldUS);
        switch (state) {
        case Off:
            if (noProbe && !(data && lastUcastUS >= sinceUS))
                enter(Backoff, now);
            else if (noProbe)
                enter(Active, now);
            else
                enter(Probe, now);
            break;
        case Probe:
            if (data && lastUcastUS >= sinceUS)
                enter(Active, now);
            else if (now - sinceUS >= (noProbe && listenProbeUS ? listenProbeUS : kProbeUS))
                enter(Backoff, now);
            break;
        case Active:
            if (!data)
                enter(Backoff, now);
            break;
        case Backoff:
            if (data && lastUcastUS >= sinceUS)
                enter(Active, now);   // a session goes on (its data reaches us by address)
            else if (!noProbe && now - sinceUS >= kBackoffUS)
                enter(Probe, now);
            else if (noProbe && listenPeriodUS && listenProbeUS && now - sinceUS >= listenPeriodUS)
                enter(Probe, now);
            break;
        case Protect:
            if (now - sinceUS >= kProtectUS)
                enter(noProbe ? Backoff : Probe, now);
            break;
        }
        return allowed();
    }
};

} // namespace ItlAWDL

#endif
