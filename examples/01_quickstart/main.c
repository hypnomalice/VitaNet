/* SPDX-License-Identifier: MIT */
/* VitaNet Quickstart: Wi-Fi status + framed CRC-32 UDP packet send */
#include <psp2/kernel/processmgr.h>
#include <string.h>
#include <vitanet/vitanet.h>

int main(void) {
    VnetDesc desc;
    vnet_desc_defaults(&desc);
    if (vnet_init(&desc) != VNET_OK) sceKernelExitProcess(1);

    VnetStatus st;
    if (vnet_get_status(&st) == VNET_OK && st.state == VNET_CONN_CONNECTED) {
        VnetSocket sock = vnet_udp_open(17770u, true, true);
        if (sock != VNET_INVALID_SOCKET) {
            VnetLanBeacon beacon;
            memset(&beacon, 0, sizeof(beacon));
            strncpy(beacon.game_id, "VNET00001", sizeof(beacon.game_id) - 1u);
            strncpy(beacon.room_name, "VitaLobby", sizeof(beacon.room_name) - 1u);
            beacon.game_port   = 17770u;
            beacon.players     = 1u;
            beacon.max_players = 4u;

            uint8_t raw[VNET_LAN_BEACON_BYTES];
            vnet_lan_encode_beacon(&beacon, raw);
            VnetAddr bcast = { 0xFFFFFFFFu, 17770u };
            vnet_udp_sendto(sock, &bcast, raw, sizeof(raw));
            vnet_socket_close(sock);
        }
    }

    vnet_shutdown();
    sceKernelExitProcess(0);
    return 0;
}
