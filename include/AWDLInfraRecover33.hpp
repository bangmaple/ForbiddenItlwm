// awdl33 (opt-in -itlawdlinfrarecover): the router link's recovery, in every PROMISC-gate state. Stage 52: after
// PROMISC had been on once, router TX stayed dead (ok frozen, long failures rising) through the gate's backoff, where
// PROMISC was already off, so the gate's Protect (which needs PROMISC on) never acted. Sampled every kSampleUS: a dead
// sample = no router frame ACKed, >= kFailMin failed, and no unicast AWDL data in it (a transfer is left alone).
// kDeadRun dead samples in a row -> an action, then kCooldownUS before the next one:
//   level 1: re-send the listener's MAC context (its filter as the gate wants it now) and the station's.
//   level 2: (the link still dead after a level 1) also pause the fixdfs2 windows for kPauseUS.
// A live sample (any ACK) resets the run and the level. Pure logic, host-tested.
#ifndef AWDLInfraRecover33_hpp
#define AWDLInfraRecover33_hpp

#include <stdint.h>

namespace ItlAWDL {

struct InfraRecover33 {
    static constexpr uint64_t kSampleUS = 2000000, kCooldownUS = 20000000, kPauseUS = 60000000;
    static constexpr uint32_t kFailMin = 8;
    static constexpr unsigned kDeadRun = 2;
    bool primed;
    uint64_t sampleUS, lastActionUS;
    uint32_t ok0, fail0;
    unsigned deadRun, level;
    uint32_t samples, deadSamples, level1s, level2s;
    // Returns the action level now (0 none, 1, 2).
    unsigned step(uint64_t now, uint32_t ok, uint32_t fail, uint64_t lastUcastUS, bool associated)
    {
        if (!associated) {
            primed = false;
            deadRun = 0;
            level = 0;
            return 0;
        }
        if (!primed) {
            primed = true;
            sampleUS = now;
            ok0 = ok;
            fail0 = fail;
            return 0;
        }
        if (now - sampleUS < kSampleUS)
            return 0;
        ++samples;
        const uint32_t dOk = ok - ok0, dFail = fail - fail0;
        const bool data = lastUcastUS && lastUcastUS >= sampleUS && lastUcastUS <= now;
        sampleUS = now;
        ok0 = ok;
        fail0 = fail;
        if (dOk) {
            deadRun = 0;
            level = 0;
            return 0;
        }
        if (dFail < kFailMin || data)
            return 0;
        ++deadSamples;
        if (++deadRun < kDeadRun)
            return 0;
        if (lastActionUS && now - lastActionUS < kCooldownUS)
            return 0;
        deadRun = 0;
        lastActionUS = now;
        level = level >= 1 ? 2 : 1;
        ++(level == 1 ? level1s : level2s);
        return level;
    }
};

} // namespace ItlAWDL

#endif
