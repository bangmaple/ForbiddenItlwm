// awdl37: itlawdlcfg=0x<hex> - one numeric boot-arg that stands for many on/off flags, to keep boot-args under the
// kernel's 1023-byte limit. A flag counts as set when its own boot-arg is present OR its bit is set in itlawdlcfg
// (the old flags keep working). The bit numbers are fixed: never renumber, only append.
#ifndef AWDLCfg37_hpp
#define AWDLCfg37_hpp

#include <stdint.h>
#include <string.h>

namespace AWDLCfg37 {

struct Entry { const char *name; uint8_t bit; };

static const Entry kTable[] = {
    {"-itlawdlfix4", 0},          {"-itlawdlfix5", 1},          {"-itlawdlfixdfs2", 2},
    {"-itlawdlfixdfsapple", 3},   {"-itlfixdfs2nosp", 4},       {"-itlawdlfollow", 5},
    {"-itlawdlrx153", 6},         {"-itlawdlfollowaw", 7},      {"-itlawdlfollowhold", 8},
    {"-itlawdlwintx", 9},         {"-itlfixdfs2roc", 10},       {"-itlfixdfs2rocdata", 11},
    {"-itlawdlrxdiag", 12},       {"-itlawdlpktdiag", 13},      {"-itlperfdiag", 14},
    {"-itlawdlrxpad", 15},        {"-itlawdlsvcmulti", 16},     {"-itlmldqos", 17},
    {"-itlawdlamsdusplit", 18},   {"-itlawdlmdnsqu", 19},       {"-itlinfradiag", 20},
    {"-itlawdlpromiscgate2", 21}, {"-itlawdlinfrarecover", 22}, {"-itlawdlactivity", 23},
    {"-itlawdlnoprobe", 24},      {"-itlawdlrebuild", 25},      {"-itlawdlfilterkeep", 26},
    {"-itlawdlfilterwin", 27},    {"-itlawdlfilterroc", 28},    {"-itlawdlnopromisc", 29},
    {"-itlawdlmcastport", 30},    {"-itlawdlpromiscgate", 31},  {"-itlawdlwindiag", 32},
    {"-itltxrate", 33},           {"-itlawdlfix4bssid", 34},    {"-itlfixdfs2nowin", 35},
    {"-itlawdlnarrow", 36},       {"-itllog", 37},              {"-itlawdlsession", 38},   // awdl38
    {"-itlawdlsession2", 39},   // awdl39
    {"-itlawdlbootguard", 40},  {"-itlawdlrestart", 41},   // awdl40
    {"-itlawdlidlepark", 42},   // awdl41
    {"-itlnops", 43},           {"-itlawdlpsoff", 44},   // awdl42
    {"-itlawdlbaoff", 45},   // awdl45
    {"-itlawdlpulse", 46},   // awdl46
    {"-itlawdlnooverlap", 47},   // awdl47
    {"-itlawdlgateopen", 48},   // awdl48
};
static const unsigned kCount = sizeof(kTable) / sizeof(kTable[0]);

// Bit for a flag name, or -1 when the name has no bit.
static inline int bitOf(const char *name)
{
    if (!name)
        return -1;
    for (unsigned i = 0; i < kCount; ++i)
        if (!strcmp(kTable[i].name, name))
            return kTable[i].bit;
    return -1;
}

// true when the flag is selected by the cfg value (the caller ORs this with the flag's own boot-arg).
static inline bool inCfg(uint64_t cfg, const char *name)
{
    const int bit = bitOf(name);
    return bit >= 0 && bit < 64 && (cfg >> bit) & 1;
}

}   // namespace AWDLCfg37

#endif
