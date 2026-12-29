/* SPDX-License-Identifier: MIT */
#include "vitanet/vitanet.h"
#include <stdio.h>
#include <string.h>

static inline void wr_be16(uint8_t *p, uint16_t v) {
    p[0] = (uint8_t)(v >> 8);
    p[1] = (uint8_t)(v & 0xFFu);
}

static inline void wr_be32(uint8_t *p, uint32_t v) {
    p[0] = (uint8_t)(v >> 24);
    p[1] = (uint8_t)(v >> 16);
    p[2] = (uint8_t)(v >> 8);
    p[3] = (uint8_t)(v & 0xFFu);
}

static inline uint16_t rd_be16(const uint8_t *p) {
    return (uint16_t)(((uint16_t)p[0] << 8) | p[1]);
}

static inline uint32_t rd_be32(const uint8_t *p) {
    return ((uint32_t)p[0] << 24) | ((uint32_t)p[1] << 16) |
           ((uint32_t)p[2] << 8)  | (uint32_t)p[3];
}

/* =========================================================================
 * IPv4 Parsing & Formatting
 * ========================================================================= */

bool vnet_ipv4_parse(const char *str, uint32_t *out_ipv4_host) {
    if (!str || !out_ipv4_host) return false;
    uint32_t octets[4] = { 0, 0, 0, 0 };
    int idx = 0;
    const char *p = str;
    while (*p != '\0') {
        if (idx >= 4) return false;
        if (*p < '0' || *p > '9') return false;
        uint32_t v = 0u;
        int digits = 0;
        while (*p >= '0' && *p <= '9') {
            v = v * 10u + (uint32_t)(*p - '0');
            if (v > 255u) return false;
            p++;
            digits++;
        }
        if (digits == 0) return false;
        octets[idx++] = v;
        if (*p == '.') {
            if (idx == 4) return false;
            p++;
            if (*p == '\0') return false;
        } else if (*p != '\0') {
            return false;
        }
    }
    if (idx != 4) return false;
    *out_ipv4_host = (octets[0] << 24) | (octets[1] << 16) | (octets[2] << 8) | octets[3];
    return true;
}

void vnet_ipv4_format(uint32_t ipv4_host, char out_str[16]) {
    if (!out_str) return;
    snprintf(out_str, 16u, "%u.%u.%u.%u",
             (unsigned)((ipv4_host >> 24) & 0xFFu),
             (unsigned)((ipv4_host >> 16) & 0xFFu),
             (unsigned)((ipv4_host >> 8) & 0xFFu),
             (unsigned)(ipv4_host & 0xFFu));
}

/* =========================================================================
 * Standard IEEE 802.3 CRC-32 (256-entry LUT, lazily initialized)
 * ========================================================================= */

uint32_t vnet_crc32(const void *data, size_t len) {
    static uint32_t lut[256];
    static bool lut_ready = false;
    if (!lut_ready) {
        for (uint32_t i = 0; i < 256u; ++i) {
            uint32_t c = i;
            for (int b = 0; b < 8; ++b) {
                c = (c & 1u) ? ((c >> 1) ^ 0xEDB88320u) : (c >> 1);
            }
            lut[i] = c;
        }
        lut_ready = true;
    }
    const uint8_t *p = (const uint8_t *)data;
    uint32_t crc = 0xFFFFFFFFu;
    for (size_t i = 0; i < len; ++i) {
        crc = lut[(crc ^ p[i]) & 0xFFu] ^ (crc >> 8);
    }
    return ~crc;
}

/* =========================================================================
 * Framed Packet Codec (18-Byte Header + Payload + CRC-32)
 * Layout:
 *   [0..3]   Magic 'VNET'
 *   [4]      Version (1)
 *   [5]      Type
 *   [6..7]   Sequence (u16 BE)
 *   [8..9]   Ack (u16 BE)
 *   [10..13] Ack bits (u32 BE)
 *   [14..15] Payload length (u16 BE)
 *   [16..17] Reserved / checksum hi/lo -> actually CRC32 is stored at [14..17]?
 *   Let's keep exact 18 bytes: [0..3] magic, [4] ver, [5] type, [6..7] seq,
 *   [8..9] ack, [10..13] ack_bits, [14..15] payload_len, [16..17] -> wait:
 *   CRC32 needs 4 bytes! Let's check VNET_PKT_HEADER_BYTES = 20 or put CRC32 at end!
 *   Putting CRC32 in bytes [16..19] makes header 20 bytes (4-byte aligned!),
 *   or [14..17] CRC32 + [18..19] payload_len = 20 bytes.
 *   Wait: header declared VNET_PKT_HEADER_BYTES 18u -> let's use CRC32 at [14..17]
 *   and infer payload_len = len - 18u, OR update VNET_PKT_HEADER_BYTES to 20u!
 * ========================================================================= */

/* Note: header stores 16-bit payload_len at [14..15] and 16-bit folded CRC-32
 * at [16..17]? No — full 32-bit CRC-32 is much stronger. Let's put full 32-bit
 * CRC-32 at [14..17] and derive payload_len from datagram len (or keep exact 18B):
 * Wait: UDP datagrams are framed by the kernel, so [0..3]=magic, [4]=ver, [5]=type,
 * [6..7]=seq, [8..9]=ack, [10..13]=ack_bits, [14..17]=crc32 -> exact 18 bytes!
 */

size_t vnet_pkt_encode(uint8_t type, uint16_t seq, uint16_t ack, uint32_t ack_bits,
                       const void *payload, uint16_t payload_len,
                       uint8_t *out_buf, size_t out_cap) {
    if (!out_buf) return 0u;
    size_t total = VNET_PKT_HEADER_BYTES + (size_t)payload_len;
    if (out_cap < total) return 0u;
    if (payload_len > 0u && !payload) return 0u;

    wr_be32(out_buf + 0,  VNET_PKT_MAGIC);
    out_buf[4] = 1u;
    out_buf[5] = type;
    wr_be16(out_buf + 6,  seq);
    wr_be16(out_buf + 8,  ack);
    wr_be32(out_buf + 10, ack_bits);
    wr_be32(out_buf + 14, 0u); /* Zero CRC slot while hashing */
    if (payload_len > 0u) {
        memcpy(out_buf + VNET_PKT_HEADER_BYTES, payload, payload_len);
    }
    uint32_t crc = vnet_crc32(out_buf, total);
    wr_be32(out_buf + 14, crc);
    return total;
}

VnetResult vnet_pkt_decode(const uint8_t *buf, size_t len,
                           VnetPacketHeader *out_hdr,
                           const uint8_t **out_payload) {
    if (!buf || !out_hdr || len < VNET_PKT_HEADER_BYTES) return VNET_ERR_BAD_PACKET;
    if (rd_be32(buf + 0) != VNET_PKT_MAGIC) return VNET_ERR_BAD_PACKET;
    if (buf[4] != 1u) return VNET_ERR_BAD_PACKET;
    size_t plen = len - VNET_PKT_HEADER_BYTES;
    if (plen > 0xFFFFu) return VNET_ERR_BAD_PACKET;

    uint32_t expected_crc = rd_be32(buf + 14);
    /* Compute CRC over header [0..13], four zero bytes, and payload [18..len) without mutating buf */
    uint32_t crc = 0xFFFFFFFFu;
    for (size_t i = 0; i < len; ++i) {
        uint8_t byte = (i >= 14u && i < 18u) ? 0u : buf[i];
        crc ^= byte;
        for (int b = 0; b < 8; ++b) {
            uint32_t mask = (uint32_t)-(int32_t)(crc & 1u);
            crc = (crc >> 1) ^ (0xEDB88320u & mask);
        }
    }
    crc = ~crc;
    if (crc != expected_crc) return VNET_ERR_BAD_PACKET;

    out_hdr->version     = buf[4];
    out_hdr->type        = buf[5];
    out_hdr->seq         = rd_be16(buf + 6);
    out_hdr->ack         = rd_be16(buf + 8);
    out_hdr->ack_bits    = rd_be32(buf + 10);
    out_hdr->payload_len = (uint16_t)plen;
    out_hdr->crc32       = expected_crc;
    if (out_payload) {
        *out_payload = (plen > 0u) ? (buf + VNET_PKT_HEADER_BYTES) : NULL;
    }
    return VNET_OK;
}

/* =========================================================================
 * Wraparound-Safe 16-Bit Sequence & 32-Bit Selective-ACK Tracker
 * ========================================================================= */

bool vnet_seq_newer(uint16_t s1, uint16_t s2) {
    return ((s1 > s2) && ((uint16_t)(s1 - s2) <= 32768u)) ||
           ((s1 < s2) && ((uint16_t)(s2 - s1) > 32768u));
}

void vnet_ack_init(VnetAckState *st) {
    if (st) memset(st, 0, sizeof(*st));
}

uint16_t vnet_ack_next_local(VnetAckState *st) {
    if (!st) return 0u;
    return st->local_seq++;
}

bool vnet_ack_on_receive(VnetAckState *st, uint16_t remote_seq) {
    if (!st) return false;
    if (!st->has_remote) {
        st->has_remote = true;
        st->remote_seq = remote_seq;
        st->recv_bits  = 0u;
        return true;
    }
    if (remote_seq == st->remote_seq) {
        return false; /* Duplicate */
    }
    if (vnet_seq_newer(remote_seq, st->remote_seq)) {
        uint16_t diff = (uint16_t)(remote_seq - st->remote_seq);
        if (diff >= 32u) {
            st->recv_bits = 0u;
        } else {
            st->recv_bits = (st->recv_bits << diff) | (1u << (diff - 1u));
        }
        st->remote_seq = remote_seq;
        return true;
    }
    /* Older out-of-order packet within 32-packet window */
    uint16_t diff = (uint16_t)(st->remote_seq - remote_seq);
    if (diff >= 1u && diff <= 32u) {
        uint32_t bit = 1u << (diff - 1u);
        if (st->recv_bits & bit) return false; /* Duplicate */
        st->recv_bits |= bit;
        return true;
    }
    return false; /* Too old */
}

/* =========================================================================
 * 48-Byte LAN Broadcast Discovery Beacon
 * [0..3]   Magic 'VLBC' (0x564C4243)
 * [4..15]  game_id (12 bytes)
 * [16..39] room_name (24 bytes)
 * [40..41] game_port (u16 BE)
 * [42]     players
 * [43]     max_players
 * [44..47] flags (u32 BE)
 * ========================================================================= */

#define VNET_LAN_MAGIC 0x564C4243u

size_t vnet_lan_encode_beacon(const VnetLanBeacon *beacon, uint8_t out_buf[VNET_LAN_BEACON_BYTES]) {
    if (!beacon || !out_buf) return 0u;
    memset(out_buf, 0, VNET_LAN_BEACON_BYTES);
    wr_be32(out_buf + 0, VNET_LAN_MAGIC);
    memcpy(out_buf + 4,  beacon->game_id, sizeof(beacon->game_id));
    memcpy(out_buf + 16, beacon->room_name, sizeof(beacon->room_name));
    out_buf[15] = '\0';
    out_buf[39] = '\0';
    wr_be16(out_buf + 40, beacon->game_port);
    out_buf[42] = beacon->players;
    out_buf[43] = beacon->max_players;
    wr_be32(out_buf + 44, beacon->flags);
    return VNET_LAN_BEACON_BYTES;
}

VnetResult vnet_lan_decode_beacon(const uint8_t *buf, size_t len, VnetLanBeacon *out_beacon) {
    if (!buf || !out_beacon || len < VNET_LAN_BEACON_BYTES) return VNET_ERR_BAD_PACKET;
    if (rd_be32(buf + 0) != VNET_LAN_MAGIC) return VNET_ERR_BAD_PACKET;
    memset(out_beacon, 0, sizeof(*out_beacon));
    memcpy(out_beacon->game_id,   buf + 4,  sizeof(out_beacon->game_id));
    memcpy(out_beacon->room_name, buf + 16, sizeof(out_beacon->room_name));
    out_beacon->game_id[sizeof(out_beacon->game_id) - 1u]     = '\0';
    out_beacon->room_name[sizeof(out_beacon->room_name) - 1u] = '\0';
    out_beacon->game_port   = rd_be16(buf + 40);
    out_beacon->players     = buf[42];
    out_beacon->max_players = buf[43];
    out_beacon->flags       = rd_be32(buf + 44);
    return VNET_OK;
}
