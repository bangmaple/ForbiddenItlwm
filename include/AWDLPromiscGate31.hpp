// awdl31 (opt-in -itlawdlpromiscgate): when the AWDL listener may be promiscuous. Stages 39/47/48: without PROMISC the
// MLD firmware drops every AWDL action frame (no filter by MCAST port or link BSSID); stages 43/45: with PROMISC (even
// only while a ROC runs) the station's ACK/Block Ack handling breaks and the router link degrades. So PROMISC only
// while AirDrop may be in use: macOS has AWDL on (sharingd turns it on to browse, or on a peer's BLE advert), with
// hysteresis:
//   Off      macOS AWDL off: never.
//   Probe    AWDL just came on (or a backoff ended): allowed for kProbeUS.
//   Active   a peer's AWDL action frame or AWDL data was seen within kHoldUS: allowed.
//   Backoff  nothing heard: not allowed for kBackoffUS, then Probe again (AWDL data during it -> Active).
// Pure logic, host-tested.
#ifndef AWDLPromiscGate31_hpp
#define AWDLPromiscGate31_hpp

#include <stdint.h>

namespace ItlAWDL {

struct PromiscGate31 {
    enum State : uint8_t { Off = 0, Probe, Active, Backoff };
    static constexpr uint64_t kProbeUS = 15000000, kHoldUS = 30000000, kBackoffUS = 60000000;
    State state;
    uint64_t sinceUS;
    uint32_t probes, actives, backoffs;
    uint64_t allowedUS, deniedUS, lastStepUS;
    static bool recent(uint64_t t, uint64_t now, uint64_t span) { return t && now >= t && now - t < span; }
    // Returns whether PROMISC is allowed now. lastPeerUS: the last peer AWDL action frame; lastDataUS: last AWDL data.
    bool step(uint64_t now, bool awdlOn, uint64_t lastPeerUS, uint64_t lastDataUS)
    {
        if (lastStepUS && now > lastStepUS)
            (allowed() ? allowedUS : deniedUS) += now - lastStepUS;
        lastStepUS = now;
        const bool heard = recent(lastPeerUS, now, kHoldUS) || recent(lastDataUS, now, kHoldUS);
        if (!awdlOn) {
            state = Off;
            return false;
        }
        switch (state) {
        case Off:
            state = Probe;
            sinceUS = now;
            ++probes;
            break;
        case Probe:
            if (heard && (recent(lastPeerUS, now, now - sinceUS + 1) || recent(lastDataUS, now, now - sinceUS + 1))) {
                state = Active;
                ++actives;
            } else if (now - sinceUS >= kProbeUS) {
                state = Backoff;
                sinceUS = now;
                ++backoffs;
            }
            break;
        case Active:
            if (!heard) {
                state = Backoff;
                sinceUS = now;
                ++backoffs;
            }
            break;
        case Backoff:
            if (recent(lastDataUS, now, kHoldUS) && lastDataUS >= sinceUS) {
                state = Active;
                ++actives;
            } else if (now - sinceUS >= kBackoffUS) {
                state = Probe;
                sinceUS = now;
                ++probes;
            }
            break;
        }
        return allowed();
    }
    bool allowed() const { return state == Probe || state == Active; }
};

} // namespace ItlAWDL

#endif
