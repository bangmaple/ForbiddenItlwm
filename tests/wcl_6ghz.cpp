// 6 GHz in the WCL helpers (WCL.hpp): chanspec band bits, CHANNELS_INFO entries, and scan requests whose
// 6 GHz channels (APPLE80211_C_FLAG_6GHZ, 0x2000) land in the HAL-index bitmap (181 + (N + 3) / 4).
#include <WCL.hpp>
#include <cassert>
#include <cstdio>
#include <cstring>
#include <vector>
using namespace AirportWCL;

static void put32(uint8_t *p, uint32_t v) { memcpy(p, &v, 4); }
static bool bit(const uint8_t *map, unsigned i) { return map[i / 8] & (1U << (i % 8)); }

int main() {
    assert(channelSpec20(6, kBand2GHz) == 0x1006);
    assert(channelSpec20(36, kBand5GHz) == 0xd024);
    assert(channelSpec20(37, kBand6GHz) == 0x5025);
    assert(channelSpec20(0, kBand6GHz) == 0);

    static NativeChannelInfo info;
    memset(&info, 0, sizeof(info));
    assert(appendChannel(info, 149, kBand5GHz, false, false, true, true));
    assert(appendChannel(info, 149, kBand6GHz, false, true, false, false));
    assert(info.count == 2);
    assert(info.channelSpec[0] == 0xd095 && !info.sixGHz[0] && (info.channelBitmap[0] & 4));
    assert(info.channelSpec[1] == 0x5095 && info.sixGHz[1] && (info.channelBitmap[1] & 0x200) &&
           !(info.channelBitmap[1] & 4) && (info.channelBitmap[1] & 32));

    // A scan request: 2.4 GHz 1, 5 GHz 149, 6 GHz 1 and 149, an invalid 6 GHz 2, and a mislabelled 2.4 GHz 36.
    const struct { uint32_t channel, flags; } entries[] = {
        {1, 0x8}, {149, 0x10}, {1, 0x2000}, {149, 0x2000}, {2, 0x2000}, {36, 0x8}};
    const uint32_t count = sizeof(entries) / sizeof(entries[0]);
    std::vector<uint8_t> buffer(0x58 + count * 12);
    put32(&buffer[0x40], 1);          // type
    put32(&buffer[0x54], count);
    for (uint32_t i = 0; i < count; ++i) {
        put32(&buffer[0x58 + i * 12 + 4], entries[i].channel);
        put32(&buffer[0x58 + i * 12 + 8], entries[i].flags);
    }
    ScanRequest scan;
    assert(decodeScan(buffer.data(), buffer.size(), scan));
    assert(bit(scan.channels, 1) && bit(scan.channels, 149));
    assert(bit(scan.channels, 182));               // 6 GHz 1
    assert(bit(scan.channels, 181 + (149 + 3) / 4)); // 6 GHz 149 -> 219
    assert(!bit(scan.channels, 36));               // 2.4 GHz flag with a 5 GHz number
    unsigned set = 0;
    for (unsigned i = 0; i < 256; ++i) set += bit(scan.channels, i);
    assert(set == 4);                              // 6 GHz 2 is not a 20 MHz channel
    assert(scanChannelSelected(scan.channels, true, 219) && !scanChannelSelected(scan.channels, true, 183));
    std::puts("WCL 6 GHz chanspecs, channel info and scan channel bitmap: passed");
    return 0;
}
