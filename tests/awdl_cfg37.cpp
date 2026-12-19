// awdl37 (include/AWDLCfg37.hpp): itlawdlcfg bit table - unique names and bits, and stage 59's value = stage 57's flags.
#include <AWDLCfg37.hpp>
#include <assert.h>
#include <stdio.h>

int main()
{
    using namespace AWDLCfg37;
    uint64_t seen = 0;
    for (unsigned i = 0; i < kCount; ++i) {
        assert(kTable[i].bit < 64 && !((seen >> kTable[i].bit) & 1));
        seen |= 1ULL << kTable[i].bit;
        for (unsigned j = i + 1; j < kCount; ++j)
            assert(strcmp(kTable[i].name, kTable[j].name));
        assert(bitOf(kTable[i].name) == kTable[i].bit);
    }
    assert(bitOf("-itlawdlfixdfs") == -1 && bitOf("-itlawdlfixdfs22") == -1 && bitOf(nullptr) == -1);
    // stage 57's on/off flags + the three diag flags (stage 59)
    static const char *const stage59[] = {
        "-itlawdlfix4", "-itlawdlfix5", "-itlawdlfixdfs2", "-itlawdlfixdfsapple", "-itlfixdfs2nosp", "-itlawdlfollow",
        "-itlawdlrx153", "-itlawdlfollowaw", "-itlawdlfollowhold", "-itlawdlwintx", "-itlfixdfs2roc", "-itlfixdfs2rocdata",
        "-itlawdlrxdiag", "-itlawdlpktdiag", "-itlperfdiag", "-itlawdlrxpad", "-itlawdlsvcmulti", "-itlmldqos",
        "-itlawdlamsdusplit", "-itlawdlmdnsqu", "-itlinfradiag", "-itlawdlpromiscgate2", "-itlawdlinfrarecover",
        "-itlawdlactivity", "-itlawdlnoprobe", "-itlawdlrebuild", "-itlawdlfilterkeep", "-itlawdlfilterwin",
        "-itlawdlfilterroc", "-itlawdlwindiag", "-itltxrate", "-itllog"};
    uint64_t v = 0;
    for (const char *n : stage59) {
        assert(bitOf(n) >= 0);
        v |= 1ULL << bitOf(n);
    }
    assert(v == 0x231FFFFFFFULL);
    for (const char *n : stage59)
        assert(inCfg(v, n));
    // not in stage 57: must stay off
    assert(!inCfg(v, "-itlawdlnopromisc") && !inCfg(v, "-itlawdlmcastport") && !inCfg(v, "-itlawdlpromiscgate") &&
           !inCfg(v, "-itlawdlfix4bssid") && !inCfg(v, "-itlfixdfs2nowin") && !inCfg(v, "-itlawdlnarrow"));
    assert(!inCfg(0, "-itlawdlfix4") && inCfg(1, "-itlawdlfix4") && inCfg(1ULL << 37, "-itllog"));
    puts("awdl_cfg37: ok");
    return 0;
}
