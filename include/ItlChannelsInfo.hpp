// Shared 0x2720-byte native apple80211_channels_info layout (Ventura through Tahoe).
#ifndef ITL_CHANNELS_INFO_HPP
#define ITL_CHANNELS_INFO_HPP
#include <stddef.h>
#include <stdint.h>

namespace ItlChannelsInfo {

struct NativeChannelInfo {
    uint8_t reserved0[8];
    uint8_t country[4];
    uint16_t count;
    uint16_t channelSpec[400];
    uint8_t channel[400];
    uint8_t indoor[400];
    uint8_t dfs[400];
    uint8_t passive[400];
    uint8_t supports40MHz[400];
    uint8_t supports80MHz[400];
    uint8_t reserved1[2];
    uint32_t firmwareChannelSpec[400];
    uint32_t channelBitmap[400];
    uint8_t reserved2[400];
    // IO80211 takes any channel above 14 for 5 GHz unless this byte is set (Ersiter/Eric-AirportItlwm, 0x1aa0).
    uint8_t sixGHz[400];
    uint8_t reserved3[0x2720 - 0x1c30];
};
static_assert(sizeof(NativeChannelInfo) == 0x2720, "CHANNELS_INFO native size");
static_assert(offsetof(NativeChannelInfo, country) == 8, "CHANNELS_INFO country");
static_assert(offsetof(NativeChannelInfo, count) == 0xc, "CHANNELS_INFO count");
static_assert(offsetof(NativeChannelInfo, channelSpec) == 0xe, "CHANNELS_INFO chanspec");
static_assert(offsetof(NativeChannelInfo, channel) == 0x32e, "CHANNELS_INFO channel");
static_assert(offsetof(NativeChannelInfo, indoor) == 0x4be, "CHANNELS_INFO indoor");
static_assert(offsetof(NativeChannelInfo, dfs) == 0x64e, "CHANNELS_INFO DFS");
static_assert(offsetof(NativeChannelInfo, passive) == 0x7de, "CHANNELS_INFO passive");
static_assert(offsetof(NativeChannelInfo, supports40MHz) == 0x96e, "CHANNELS_INFO 40 MHz");
static_assert(offsetof(NativeChannelInfo, supports80MHz) == 0xafe, "CHANNELS_INFO 80 MHz");
static_assert(offsetof(NativeChannelInfo, firmwareChannelSpec) == 0xc90, "CHANNELS_INFO firmware chanspec");
static_assert(offsetof(NativeChannelInfo, channelBitmap) == 0x12d0, "CHANNELS_INFO bitmap");
static_assert(offsetof(NativeChannelInfo, sixGHz) == 0x1aa0, "CHANNELS_INFO 6 GHz flag");

// btcoex3 (from our 6 GHz work): band-aware chanspec. Band bits: 2.4 GHz 0x0000, 5 GHz 0xc000, 6 GHz 0x4000, 0x1000 = 20 MHz.
enum ChannelBandIndex : unsigned { kBand2GHz = 0, kBand5GHz = 1, kBand6GHz = 2 };
inline uint16_t channelSpec20(unsigned channel, unsigned band) {
    if (!channel || channel > 255)
        return 0;
    return uint16_t(channel | 0x1000 | (band == kBand5GHz ? 0xc000 : band == kBand6GHz ? 0x4000 : 0));
}

inline bool appendChannel(NativeChannelInfo &info, unsigned channel, unsigned band,
                          bool dfs, bool passive, bool supports40MHz, bool supports80MHz)
{
    if (!channel || channel > 255 || info.count >= 400)
        return false;
    const bool fiveGHz = band == kBand5GHz, sixGHz = band == kBand6GHz;
    unsigned index = info.count++;
    uint16_t spec = channelSpec20(channel, band);
    info.sixGHz[index] = sixGHz;
    info.channelSpec[index] = spec;
    info.firmwareChannelSpec[index] = spec;
    info.channel[index] = channel;
    info.dfs[index] = dfs;
    info.passive[index] = passive;
    info.supports40MHz[index] = supports40MHz;
    info.supports80MHz[index] = supports80MHz;
    info.channelBitmap[index] = 3U | (fiveGHz ? 4U : sixGHz ? 0x200U : 0U) |
        (dfs ? 8U : 0U) | (passive ? 32U : 0U);
    return true;
}

inline bool appendChannel(NativeChannelInfo &info, unsigned channel, bool fiveGHz,
                          bool dfs, bool passive, bool supports40MHz, bool supports80MHz)
{
    if (!channel || channel > 255 || info.count >= 400)
        return false;
    unsigned index = info.count++;
    uint16_t spec = uint16_t(channel | (fiveGHz ? 0xd000 : 0x1000));
    info.channelSpec[index] = spec;
    info.firmwareChannelSpec[index] = spec;
    info.channel[index] = channel;
    info.dfs[index] = dfs;
    info.passive[index] = passive;
    info.supports40MHz[index] = supports40MHz;
    info.supports80MHz[index] = supports80MHz;
    info.channelBitmap[index] = 3U | (fiveGHz ? 4U : 0U) |
        (dfs ? 8U : 0U) | (passive ? 32U : 0U);
    return true;
}

} // namespace ItlChannelsInfo
#endif
