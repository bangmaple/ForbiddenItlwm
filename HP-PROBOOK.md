# ForbiddenItlwm for the HP ProBook 4 G1i (branch `hp-probook-4-g1i`)

This branch is the exact source of the Wi-Fi and Bluetooth LE kexts running on an
HP ProBook 4 G1i (Intel Core Ultra "Arrow Lake", Intel AX211 Wi-Fi 6E + Bluetooth 8087:0033)
with OpenCore and macOS Tahoe. Full machine project (EFI, SSDTs, notes):
https://github.com/bangmaple/HP-PROBOOK-4-G1i-HACKINTOSH

All credit for ForbiddenItlwm, itlwm, itl80211 and BTLEAdvFixup goes to their authors
(retropineaple, zxystd/OpenIntelWireless and contributors). The licence is unchanged (see `LICENSE`).
The wide-band HFP code is ported from mor3a/ForbiddenItlwmEnhanced (commit 88c6b8c, GPL-3.0).

## Base

Since 0.7.15 the tree also holds the changes of upstream `next-release` `32f39920` (one squashed commit, not a git merge).

Upstream `retropineaple/ForbiddenItlwm` commit `235714b` ("Prepare 0.8.0-alpha.1"), merged into this branch. Before that
the branch sat on `d11dfc9` (0.7.0-beta.4) and carried BTLEAdvFixup 0.9.14d3/d4 (wide-band HFP); that code is still in the
history before the merge commit but is not in the tree any more, because it conflicts with upstream 0.9.14's own software IRK
resolver (BTLEAdvFixup in this tree is upstream's). ForbiddenItlwm here is version 0.7.x (our line) on top of the 0.8.0-alpha.1 sources.

## Commits on top of upstream

| Commit | What | Why |
|---|---|---|
| AWDL/AirDrop and Wi-Fi perf (v5a..v5v) | AWDL listener/session fixes, variant 12 GO on 2.4 GHz with iwlmld-style bring-up, NekoRx handoff, Rx/A-MSDU/QoS fixes, roam bit 0x200, HE 6 GHz parsing, DMA constraint checks, Bz firmware images, host tests | AirDrop with an iPhone on cellular, Wi-Fi throughput on AX211 |
| btcoex1 | Handles firmware BT_PROFILE_NOTIFICATION (Linux iwlmvm coex.c): SMPS on 2.4 GHz, host-rated frames on the non-shared antenna, 2.4 -> 5 GHz band steer | AirPods A2DP drop-outs while the station sat on 2.4 GHz |
| btcoex2 | Join/roam candidates must transmit as their own BSSID (TA == BSSID) | A foreign 11a transmitter carrying the home BSSID in addr3 got the station a 54 Mbps join |
| btcoex3, 3b, 3c | btcoex1/2 re-applied on 0.8.0-alpha.1; the fragmented PNVM table is used for every BZ firmware (not only Meteor Lake 7E40); diagnostics for session-protection requests and the join node | The merge made 7740 Wi-Fi fail to attach until 3b |
| 0.7.1 hybrid | Variant 9 by default, variant 12 GO only while AWDL has demand (itlaudit 0x10000); `debug.itl_schedsp_conf`; ITLWakeTrace ring | Keeps Wi-Fi speed while AirDrop to a cellular iPhone still works |
| 0.7.2 psm-idle | Opt-in (itlaudit 0x20000) MAC power save with the AWDL listener present, quieter coex tick and LQM posts | Idle battery drain |
| 0.7.3 fatal-fast | Host commands of a dead firmware generation fail at once (ENXIO) | A fatal error held the restart back for 28 s |
| 0.7.4, 0.7.5 | BEACON_TEMPLATE v13 `tim_size`; the response of command 0x91 is now acknowledged | Every GO start timed out (err 35) |
| 0.7.6, 0.7.7 | GO multicast station: its queue is removed before the station and is admitted by `iwx_tvqm_enable_txq` (fw 92 is not the MLD API) | The GO ran without a multicast queue |
| 0.7.8, 0.7.9 | Session protection cancelled before the GO teardown; the GO link deactivate carries the link type last sent to the firmware | UMAC fatal `0x20003215` on every hybrid downswitch |
| 0.7.10 ucast-demand | Unicast AWDL data to this Mac refreshes the hybrid hold timer; ITLWakeTrace lines for the GO window | The GO left while a peer was still connecting, so the first AirDrop failed |
| 0.7.11 rxrates | `ITLAWDLRxRates` also filled on the GO data path (counter only; staged, not installed on its own) | AirDrop ran on channel 6, 20 MHz HT; needed the PHY rate histogram |
| 0.7.12 hybridpeer | `debug.itl_hybrid_peer` (off by default): bit 0 shared-first for a peer on the station's channel, bit 1 a 5 GHz own channel for the GO | Same-network AirDrop stayed on the slow GO |
| 0.7.13 hybridgap | A GO that is already up moves to the shared listener at a 1 s unicast gap; writing the sysctl re-judges at once | 0.7.12 only switched back within 15 s of the up-switch, so it never engaged |
| 0.7.14 hybridgap | `debug.itl_hybrid_peer` is 1 at every boot | Makes the tested setting permanent |
| 0.7.15 upstream merge | Upstream `next-release` 32f39920 merged (AirDrop stall timeline rate change, `-itlwmamsdutx` off), TLC counters and AirDrop changes kept | Take upstream fixes |
| 0.7.16 wifi-next | `itlaudit` bits 0x40000 (restart after firmware failure, max 3 per 60 s), 0x80000 (RSSI from the connected AP only), 0x100000 (missed-beacon link number), 0x200000 (keep first lost-frame deadline); key/security calls return not-ready while stopping | Fixes taken from the ideas in Ersiter/Eric-AirportItlwm (GPL-2.0) |

0.7.4 to 0.7.9 are fixes derived from firmware crash records and Linux iwlmld/iwlmvm behaviour; each commit message says what is proven and what is not.

## Builds running on the machine

| Kext | Version | Binary sha256 |
|---|---|---|
| ForbiddenItlwm.kext | 0.7.15 upstream merge (**installed**) | `8f6465984b111045efe72f76abf1675cbc13276be6f2c3e05afbc9d48447a342` |
| ForbiddenItlwm.kext | 0.7.16 `wifi-next` (**staged only, never run on hardware**) | `f445bc32822d576c368f2f438c7bbc0664275f51964b88267763bfc8de7db353` |

0.7.15: booting, sleep and AirDrop have no written test result; host tests fail 7 of 200 steps, the same as before the merge.
0.7.16: host tests fail 7 of 201 steps, the same as before; `tests/wifi_next.py` passes.
The `itlaudit` bits of 0.7.16 are not in `docs/BOOT-FLAGS.md`.
0.7.14 (previously installed): `cdfb468ee1232ebb9030743488970f9b05e91809fa23251de42e5a479503fb62`.

Status of the AirDrop work (0.7.10 to 0.7.14):

- 0.7.14: the only results are the owner's test (3 s detection, 5 s transfer to an iPhone on the same Wi-Fi, an iPhone on cellular equally fast). No trace or longer run is recorded.
- 0.7.11 and 0.7.13 were staged; no hardware result is recorded for either.
- Unverified: the 5 GHz own-channel pick (`debug.itl_hybrid_peer` bit 1, not set by default) and the 20 s no-data fallback after 0.7.13.
- Known limit: the peer evidence is per channel, not per phone. Another device on the station's channel can delay a cellular iPhone by about 20 s.
- `sysctl -w debug.itl_hybrid_peer=0` turns shared-first off until the next boot.

Earlier builds of this line (sha256 of the binary): 0.7.0 btcoex2 `12b7b3b2e968d8467c87ad468102bd0be9fbda36c5e803a831ecd2799e275602`,
0.7.1 btcoex3b `de5c1b1cdb5490adac1ac492b8e0865945de4082b6d438be0cf67e296ab473fd`, 0.7.1 hybrid+umac `ca93fdc085970aa0c420d3a8caddad7bec775cd74d884b907051371e93007a4d`,
0.7.2 `5f8e597bc833eee08fcc65f3b9bb95eb34cbb19095f3dcc5f4bf98ebce17e7ca`, 0.7.3 `77d54b798d7061230ec5d5d02357bc886195ee7400cdb1dffd2f5a5b02a62623`,
0.7.4 `7d70c3465d2ebc3dee5be7772ddcdb555a0b966770b03683a214796983713c2c`, 0.7.5 `d53d56cce3009109582ab03ba838447673e7dc9c1fa926ddcffd0f76374eb091`,
0.7.6 `014fc8c0cb707e5665fd0ff0091e8f9f25a56327c3c73afbf5914c7d32e9ab03`, 0.7.7 `77266c74e46b143869ebbbcbf5b8ea1a50048e5d9666034167263c1b167a8fe6`,
0.7.8 `050e1b0875510efb14496e972ad7c2f839ad8d02012240d99278b1cdf27e5874`, 0.7.9 `1c152709a3a6dacfb5725b82b7d295ca09c1e2b9eb01ba34fe900cbc80a41fbc`,
0.7.10 `ee8542ea00e14580de256189186769893d07bf8cf239ff6f2a0b24826e836b22`, 0.7.11 `e16356bf1c5277a3c8d45b149ee95b0a01b8bbf15dfd6c4f69ff5c09cdc515ce`,
0.7.12 `bbfef3fcd2e21c2df4c8014bfb3691a4b20e1b8237501afe50941fc71565a704`, 0.7.13 `be960957cc90f35f4ea8131180601ef92cb16b103903db2eb6322ccac2dc0aed`.
BTLEAdvFixup 0.9.14d3 (`6d5c5f5e678fe5bbb6c0d1f2df7342edf7055907a2198ace9861b2a4b5f0169f`) and d4 (`d1d55460e089e2c876f4438655e130b0ae3317e42f872846a7b69346003caca0`)
are built from commits `ca52f96` and `6dd07e2` (before the merge); the tree here builds upstream's BTLEAdvFixup.

## Build

```sh
# ForbiddenItlwm (needs MacKernelSDK in the tree root; FwBinary.cpp is generated)
python3 tools/build.py --target tahoe
# BTLEAdvFixup (a folder holding MacKernelSDK and a DEBUG Lilu.kext)
python3 tools/build_btleadv.py --out out --tree <dir> --target tahoe
```

Both builds are deterministic (same source, same sha256 on two clean builds).

## Boot-args used on the machine

```
itlwm_cc=<your country> itlwm_he=1 -itlfwcrashrec -itlwmwpa3 -itlwclscan -itlcmdreclaim
itlaudit=0x3ea8f itlnekovar=12 -itlawdlnocoexmulti itlfixdfs2rocucast=2 itlawdlrx153mac=1
itlawdlsuibump=2000 itlawdlmcastrep=3 itlawdlfilter=5 itlawdlboost=160 itlawdlcfg=0x3e33dffffff
-btleadv -btleadvhfpcodec -btleadvnodupfilter -btleadvlocalkeys -btleadvirklist
```

`-btleadvhfpcodec` is read only by BTLEAdvFixup 0.9.14d3/d4 (commits `ca52f96`, `6dd07e2`); upstream's BTLEAdvFixup in this tree ignores it.

`itlnekovar=12` (AirDrop to a cellular iPhone) costs about half of the Wi-Fi throughput on this card; it is a
deliberate trade-off. Remove it for full speed.

## Known open issues

- The variant 12 GO still hits UMAC fatal `0x2010300b` about once an hour; the driver falls back to variant 9.
- TX status `0x97` failures are not understood.
