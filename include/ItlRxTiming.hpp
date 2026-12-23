// Pure helpers for the itlaudit 0x40000 and 0x200000 switches; tested by tests/wifi_next.py.
#ifndef ItlRxTiming_hpp
#define ItlRxTiming_hpp
#include <stdint.h>
#include <sys/time.h>
namespace ItlRx {
// At most three restarts in any 60 s. Zero-filled storage is a valid empty budget.
struct RestartBudget {
    uint64_t at[3];      // uptime in seconds + 1; 0 = unused
    bool take(uint64_t now)
    {
        for (unsigned i = 0; i < 3; i++) {
            if (at[i] == 0 || now + 1 - at[i] >= 60) {
                at[i] = now + 1;
                return true;
            }
        }
        return false;
    }
};
// Time left until expiry; full when there is no deadline ahead, so a wrong expiry can never re-arm in a tight loop.
static inline int reorderRemainingUsec(const struct timeval &now, const struct timeval &expiry, int full)
{
    const int64_t left = (int64_t(expiry.tv_sec) - now.tv_sec) * 1000000 + (int64_t(expiry.tv_usec) - now.tv_usec);
    return left < 1 || left > full ? full : int(left);
}
}
#endif
