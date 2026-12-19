// awdl18 (opt-in itlawdlsuibump=<ms>): the service update indicator (SUI) in our MI frames.
// A peer's IO80211 parses another device's service records (TLV 2) only for a few frames after that device's SUI
// (TLV 6, value bytes 3..4; IO80211 reads offset 6 from the TLV start) changes. macOS's master-indication template
// kept one SUI for the whole stage 13 test (sui changes 0 in 927 frames) while the phone's changed 8 times. Our frames
// reach the phone only inside fixdfs2 windows, so a phone that missed the few frames after our last SUI change never
// reads the Mac's _airdrop._tcp records again. Here the outgoing SUI gets an offset that steps when the TLV 2 records
// change without the template's SUI changing, and, with a period, every <ms> while records exist, so peers re-read.
// Pure logic, host-tested.
#ifndef AWDLSuiBump18_hpp
#define AWDLSuiBump18_hpp

#include <stddef.h>
#include <stdint.h>

namespace ItlAWDL {

struct SuiBumpState {
    uint32_t svcHash;
    uint16_t lastTemplateSui;
    uint16_t offset;
    bool primed;
    uint64_t lastChangeUS;   // the last SUI change on the air (ours or the template's)
    uint32_t frames, rewritten, contentBumps, periodicBumps, templateChanges, noSui;
    uint16_t lastOut;
};

// tlvs: the MI TLVs of one outgoing frame (written in place). Returns true if the SUI bytes were changed.
inline bool suiBumpApply(uint8_t *tlvs, size_t len, SuiBumpState &s, uint64_t nowUS, uint64_t periodUS)
{
    if (!tlvs)
        return false;
    ++s.frames;
    size_t suiAt = 0;
    bool haveSui = false;
    uint32_t h = 2166136261U;
    unsigned records = 0;
    for (size_t off = 0; len - off >= 3;) {
        const size_t n = size_t(tlvs[off + 1]) | (size_t(tlvs[off + 2]) << 8);
        if (n > len - off - 3)
            break;
        if (tlvs[off] == 2) {
            ++records;
            for (size_t i = 0; i < 3 + n; ++i)
                h = (h ^ tlvs[off + i]) * 16777619U;
        } else if (tlvs[off] == 6 && n >= 5 && !haveSui) {
            haveSui = true;
            suiAt = off + 6;
        }
        off += 3 + n;
    }
    if (!haveSui) {
        ++s.noSui;
        return false;
    }
    const uint16_t tpl = uint16_t(tlvs[suiAt] | tlvs[suiAt + 1] << 8);
    if (!s.primed) {
        s.primed = true;
        s.svcHash = h;
        s.lastTemplateSui = tpl;
        s.lastChangeUS = nowUS;
    } else {
        const bool content = h != s.svcHash;
        const bool tplChanged = tpl != s.lastTemplateSui;
        if (tplChanged) {
            ++s.templateChanges;
            s.lastChangeUS = nowUS;
        } else if (content && records) {
            ++s.offset;
            ++s.contentBumps;
            s.lastChangeUS = nowUS;
        } else if (periodUS && records && nowUS - s.lastChangeUS >= periodUS) {
            ++s.offset;
            ++s.periodicBumps;
            s.lastChangeUS = nowUS;
        }
        s.svcHash = h;
        s.lastTemplateSui = tpl;
    }
    if (!s.offset || !records) {
        s.lastOut = tpl;
        return false;
    }
    uint16_t out = uint16_t(tpl + s.offset);
    if (!out)
        out = 1;   // never advertise 0 while records exist
    s.lastOut = out;
    if (out == tpl)
        return false;
    tlvs[suiAt] = uint8_t(out);
    tlvs[suiAt + 1] = uint8_t(out >> 8);
    ++s.rewritten;
    return true;
}

} // namespace ItlAWDL

#endif
