/* SPDX-License-Identifier: MIT */
#include "vitanet/vitanet.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>

static void test_ipv4_helpers(void) {
    uint32_t ip = 0u;
    assert(vnet_ipv4_parse("192.0.2.42", &ip));
    assert(ip == 0xC000022Au);

    char fmt[16];
    vnet_ipv4_format(ip, fmt);
    assert(strcmp(fmt, "192.0.2.42") == 0);

    assert(!vnet_ipv4_parse("256.0.0.1", &ip));
    assert(!vnet_ipv4_parse("192.168.0", &ip));
    assert(!vnet_ipv4_parse("192.168.0.1.", &ip));
    assert(!vnet_ipv4_parse("not.an.ip.addr", &ip));
}

static void test_packet_crc_and_tamper(void) {
    /* Standard IEEE 802.3 CRC-32 check value: "123456789" -> 0xCBF43926 */
    assert(vnet_crc32("123456789", 9u) == 0xCBF43926u);

    const char *msg = "VITA_ROLLBACK_FRAME_42";
    uint8_t wire[128];
    size_t sz = vnet_pkt_encode(0x07u, 1234u, 5678u, 0xA5A50001u,
                                msg, (uint16_t)strlen(msg), wire, sizeof(wire));
    assert(sz == VNET_PKT_HEADER_BYTES + strlen(msg));

    VnetPacketHeader hdr;
    const uint8_t *payload = NULL;
    assert(vnet_pkt_decode(wire, sz, &hdr, &payload) == VNET_OK);
    assert(hdr.version == 1u && hdr.type == 0x07u);
    assert(hdr.seq == 1234u && hdr.ack == 5678u && hdr.ack_bits == 0xA5A50001u);
    assert(hdr.payload_len == strlen(msg));
    assert(memcmp(payload, msg, hdr.payload_len) == 0);

    /* Flip 1 bit in payload -> CRC must reject */
    wire[sz - 1u] ^= 0x01u;
    assert(vnet_pkt_decode(wire, sz, &hdr, &payload) == VNET_ERR_BAD_PACKET);
}

static void test_ack_wraparound(void) {
    assert(vnet_seq_newer(1u, 0u));
    assert(!vnet_seq_newer(0u, 1u));
    assert(vnet_seq_newer(0u, 65535u));
    assert(vnet_seq_newer(5u, 65530u));
    assert(!vnet_seq_newer(65530u, 5u));

    VnetAckState st;
    vnet_ack_init(&st);
    assert(vnet_ack_on_receive(&st, 65534u) == true);
    assert(st.remote_seq == 65534u && st.recv_bits == 0u);

    /* Receive 0 (wraparound by +2, skipping 65535) */
    assert(vnet_ack_on_receive(&st, 0u) == true);
    assert(st.remote_seq == 0u);
    assert((st.recv_bits & 2u) != 0u); /* 65534 is 2 behind 0 -> bit 1 */
    assert((st.recv_bits & 1u) == 0u); /* 65535 missing -> bit 0 */

    /* Receive out-of-order 65535 -> fills bit 0 */
    assert(vnet_ack_on_receive(&st, 65535u) == true);
    assert((st.recv_bits & 3u) == 3u);

    /* Duplicate 65535 -> rejected */
    assert(vnet_ack_on_receive(&st, 65535u) == false);

    /* Regression: exact diff == 32 must set bit 31 (previous remote_seq still in window!) */
    vnet_ack_init(&st);
    assert(vnet_ack_on_receive(&st, 100u) == true);
    assert(vnet_ack_on_receive(&st, 132u) == true);
    assert(st.remote_seq == 132u);
    assert(st.recv_bits == (1u << 31));
    /* Duplicate of 100 (32 behind 132) must now be rejected */
    assert(vnet_ack_on_receive(&st, 100u) == false);

    /* diff == 33 clears all bits (132 fell out of 32-bit window) */
    assert(vnet_ack_on_receive(&st, 165u) == true);
    assert(st.remote_seq == 165u);
    assert(st.recv_bits == 0u);
}

static void test_lan_beacon(void) {
    VnetLanBeacon in;
    memset(&in, 0, sizeof(in));
    strcpy(in.game_id, "MLVGXM001");
    strcpy(in.room_name, "Final Destination");
    in.game_port   = 7777u;
    in.players     = 2u;
    in.max_players = 4u;
    in.flags       = 0x00000003u;

    uint8_t raw[VNET_LAN_BEACON_BYTES];
    assert(vnet_lan_encode_beacon(&in, raw) == VNET_LAN_BEACON_BYTES);

    VnetLanBeacon out;
    assert(vnet_lan_decode_beacon(raw, sizeof(raw), &out) == VNET_OK);
    assert(strcmp(out.game_id, "MLVGXM001") == 0);
    assert(strcmp(out.room_name, "Final Destination") == 0);
    assert(out.game_port == 7777u && out.players == 2u && out.max_players == 4u && out.flags == 3u);
}

int main(void) {
    VnetDesc d;
    vnet_desc_defaults(&d);
    assert(d.enable_http_ssl == false);
    test_ipv4_helpers();
    test_packet_crc_and_tamper();
    test_ack_wraparound();
    test_lan_beacon();
    printf("test_vitanet: ALL PASSED\n");
    return 0;
}
