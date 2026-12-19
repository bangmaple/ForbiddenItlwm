// awdl22 (opt-in itlawdlinfrawd=N, 1..3): the router link's watchdog. In most AirDrop-stage boots the station's TX to
// the router failed completely (14:25: 5832 of 5849; 16:40: data ok 0, 81 missed-beacon notices, up to 243 in a row,
// then "Not Associated"). While the station is associated, every kWindowUS the router-TX and missed-beacon counters
// are compared: no frame ACKed by the router and (>= kFailMin failures or >= kBmissMin missed-beacon notices) makes a
// dead window; kDeadWindows dead windows in a row trip the watchdog, and each trip takes the next AirDrop piece away,
// up to level N: 1 MAC 2 on the station's PHY (itlawdlrx153mac), 2 ROC windows (-itlfixdfs2roc), 3 the parked
// listener's windows altogether (-itlawdlfixdfs2). Pieces taken stay off for the boot. Pure logic, host-tested.
#ifndef AWDLInfraWd22_hpp
#define AWDLInfraWd22_hpp

#include <stdint.h>

namespace ItlAWDL {

struct InfraWd22 {
    static constexpr uint64_t kWindowUS = 10000000;
    static constexpr uint32_t kFailMin = 10, kBmissMin = 5;
    static constexpr unsigned kDeadWindows = 2;
    bool primed;
    uint64_t windowStartUS;
    uint32_t ok0, fail0, bmiss0;
    unsigned deadRun, level;
    uint32_t windows, deadWindowsTotal, trips;
    // Returns the level to apply now (1..maxLevel), or 0.
    unsigned step(uint64_t now, bool associated, uint32_t ok, uint32_t fail, uint32_t bmiss, unsigned maxLevel)
    {
        if (!associated) {
            primed = false;
            deadRun = 0;
            return 0;
        }
        if (!primed) {
            primed = true;
            windowStartUS = now;
            ok0 = ok;
            fail0 = fail;
            bmiss0 = bmiss;
            return 0;
        }
        if (now - windowStartUS < kWindowUS)
            return 0;
        ++windows;
        const bool dead = ok == ok0 && (fail - fail0 >= kFailMin || bmiss - bmiss0 >= kBmissMin);
        windowStartUS = now;
        ok0 = ok;
        fail0 = fail;
        bmiss0 = bmiss;
        if (!dead) {
            deadRun = 0;
            return 0;
        }
        ++deadWindowsTotal;
        if (++deadRun < kDeadWindows || level >= maxLevel)
            return 0;
        deadRun = 0;
        ++trips;
        return ++level;
    }
};

} // namespace ItlAWDL

#endif
