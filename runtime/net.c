// sceNet / sceWlan / ad-hoc: there is no wireless network. The WLAN switch reads "off", so the game's
// ad-hoc mode ("Tennis für Jedermann") reports that wireless play is unavailable; everything else fails
// cleanly. (Two players on one PC: see versus.c.)
#include <stdio.h>
#include <string.h>
#include "hle.h"
#include "log.h"

#define E_INVALID_SOCKET 0x80410701
#define E_NO_NETWORK 0x80410D01
#define E_MATCH_INVALID_ID 0x80410807

static const uint8_t g_mac[6] = { 0x02, 0x00, 0x54, 0x45, 0x4E, 0x31 };

static void ok(Ctx *c) { RET(0); }
static void no_network(Ctx *c) { RET(E_NO_NETWORK); }
static void bad_socket(Ctx *c) { RET(E_INVALID_SOCKET); }
static void bad_matching(Ctx *c) { RET(E_MATCH_INVALID_ID); }

static void sceNetGetLocalEtherAddr(Ctx *c) { memcpy(ADDR(A0), g_mac, 6); RET(0); }
static void sceNetEtherStrton(Ctx *c) {
    unsigned v[6] = { 0 };
    sscanf((const char *)ADDR(A0), "%x:%x:%x:%x:%x:%x", &v[0], &v[1], &v[2], &v[3], &v[4], &v[5]);
    for (int i = 0; i < 6; i++) WR8(A1 + i, v[i]);
    RET(0);
}
static void sceWlanGetSwitchState(Ctx *c) { RET(0); }  // switched off
static void sceNetAdhocctlAddHandler(Ctx *c) { RET(0); }

// netconf dialog (ad-hoc connection): cancelled
void net_netconf_start(uint32_t params) { WR32(params + 0x1C, 1); }

void net_register(void) {
    static const HleReg regs[] = {
        { 0x39AF39A6, ok }, { 0x281928A9, ok },  // sceNetInit, sceNetTerm
        { 0x0BF0A3AE, sceNetGetLocalEtherAddr }, { 0xD27961C9, sceNetEtherStrton },
        { 0xD7763699, sceWlanGetSwitchState },
        { 0xE26F226E, no_network }, { 0x9D689E13, ok }, { 0x0AD043ED, no_network },  // Adhocctl Init/Term/Connect
        { 0x34401D65, ok }, { 0x20B317A0, sceNetAdhocctlAddHandler }, { 0x6402490B, ok },
        { 0xE1D621D7, no_network }, { 0xA62C6F57, ok },  // sceNetAdhocInit/Term
        { 0x6F92741B, bad_socket }, { 0xABED3790, bad_socket }, { 0xDFE53E03, bad_socket }, { 0x7F27BB5E, bad_socket },
        { 0x877F6D66, bad_socket }, { 0xFC6FC07B, bad_socket }, { 0xE08BDAC1, bad_socket }, { 0x9DF81198, bad_socket },
        { 0x4DA4C788, bad_socket }, { 0x8BEA2B3E, bad_socket }, { 0x9AC2EEAC, bad_socket }, { 0x157E6225, bad_socket },
        { 0x2A2A1E07, ok }, { 0x7945ECDA, ok },  // Matching Init/Term
        { 0xCA5EDA6F, bad_matching }, { 0x93EF3843, bad_matching }, { 0x32B156B3, bad_matching },
        { 0xF16EAF4F, bad_matching }, { 0xB58E61B7, bad_matching }, { 0x5E3D4B79, bad_matching },
        { 0xEA3C6108, bad_matching }, { 0x8F58BEDF, bad_matching }, { 0xC58BCD9E, bad_matching },
    };
    hle_register(regs, sizeof(regs) / sizeof(regs[0]));
}
