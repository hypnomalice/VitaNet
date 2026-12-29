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
 * Standard IEEE 802.3 CRC-32 (Const 256-Entry LUT, Thread-Safe)
 * ========================================================================= */

static const uint32_t k_crc32_lut[256] = {
    0x00000000u, 0x77073096u, 0xEE0E612Cu, 0x990951BAu, 0x076DC419u, 0x706AF48Fu, 0xE963A535u, 0x9E6495A3u,
    0x0EDB8832u, 0x79DCB8A4u, 0xE0D5E91Eu, 0x97D2D988u, 0x09B64C2Bu, 0x7EB17CBDu, 0xE7B82D07u, 0x90BF1D91u,
    0x1DB71064u, 0x6AB020F2u, 0xF3B97148u, 0x84BE41DEu, 0x1ADAD47Du, 0x6DDDE4EBu, 0xF4D4B551u, 0x83D385C7u,
    0x136C9856u, 0x646BA8C0u, 0xFD62F97Au, 0x8A65C9ECu, 0x14015C4Fu, 0x63066CD9u, 0xFA0F3D63u, 0x8D080DF5u,
    0x3B6E20C8u, 0x4C69105Eu, 0xD56041E4u, 0xA2677172u, 0x3C03E4D1u, 0x4B04D447u, 0xD20D85FDu, 0xA50AB56Bu,
    0x35B5A8FAu, 0x42B2986Cu, 0xDBBBC9D6u, 0xACBCF940u, 0x32D86CE3u, 0x45DF5C75u, 0xDCD60DCFu, 0xABD13D59u,
    0x26D930ACu, 0x51DE003Au, 0xC8D75180u, 0xBFD06116u, 0x21B4F4B5u, 0x56B3C423u, 0xCFBA9599u, 0xB8BDA50Fu,
    0x2802B89Eu, 0x5F058808u, 0xC60CD9B2u, 0xB10BE924u, 0x2F6F7C87u, 0x58684C11u, 0xC1611DABu, 0xB6662D3Du,
    0x76DC4190u, 0x01DB7106u, 0x98D220BCu, 0xEFD5102Au, 0x71B18589u, 0x06B6B51Fu, 0x9FBFE4A5u, 0xE8B8D433u,
    0x7807C9A2u, 0x0F00F934u, 0x9609A88Eu, 0xE10E9818u, 0x7F6A0DBBu, 0x086D3D2Du, 0x91646C97u, 0xE6635C01u,
    0x6B6B51F4u, 0x1C6C6162u, 0x856530D8u, 0xF262004Eu, 0x6C0695EDu, 0x1B01A57Bu, 0x8208F4C1u, 0xF50FC457u,
    0x65B0D9C6u, 0x12B7E950u, 0x8BBEB8EAu, 0xFCB9887Cu, 0x62DD1DDFu, 0x15DA2D49u, 0x8CD37CF3u, 0xFBD44C65u,
    0x4DB26158u, 0x3AB551CEu, 0xA3BC0074u, 0xD4BB30E2u, 0x4ADFA541u, 0x3DD895D7u, 0xA4D1C46Du, 0xD3D6F4FBu,
    0x4369E96Au, 0x346ED9FCu, 0xAD678846u, 0xDA60B8D0u, 0x44042D73u, 0x33031DE5u, 0xAA0A4C5Fu, 0xDD0D7CC9u,
    0x5005713Cu, 0x270241AAu, 0xBE0B1010u, 0xC90C2086u, 0x5768B525u, 0x206F85B3u, 0xB966D409u, 0xCE61E49Fu,
    0x5EDEF90Eu, 0x29D9C998u, 0xB0D09822u, 0xC7D7A8B4u, 0x59B33D17u, 0x2EB40D81u, 0xB7BD5C3Bu, 0xC0BA6CADu,
    0xEDB88320u, 0x9ABFB3B6u, 0x03B6E20Cu, 0x74B1D29Au, 0xEAD54739u, 0x9DD277AFu, 0x04DB2615u, 0x73DC1683u,
    0xE3630B12u, 0x94643B84u, 0x0D6D6A3Eu, 0x7A6A5AA8u, 0xE40ECF0Bu, 0x9309FF9Du, 0x0A00AE27u, 0x7D079EB1u,
    0xF00F9344u, 0x8708A3D2u, 0x1E01F268u, 0x6906C2FEu, 0xF762575Du, 0x806567CBu, 0x196C3671u, 0x6E6B06E7u,
    0xFED41B76u, 0x89D32BE0u, 0x10DA7A5Au, 0x67DD4ACCu, 0xF9B9DF6Fu, 0x8EBEEFF9u, 0x17B7BE43u, 0x60B08ED5u,
    0xD6D6A3E8u, 0xA1D1937Eu, 0x38D8C2C4u, 0x4FDFF252u, 0xD1BB67F1u, 0xA6BC5767u, 0x3FB506DDu, 0x48B2364Bu,
    0xD80D2BDAu, 0xAF0A1B4Cu, 0x36034AF6u, 0x41047A60u, 0xDF60EFC3u, 0xA867DF55u, 0x316E8EEFu, 0x4669BE79u,
    0xCB61B38Cu, 0xBC66831Au, 0x256FD2A0u, 0x5268E236u, 0xCC0C7795u, 0xBB0B4703u, 0x220216B9u, 0x5505262Fu,
    0xC5BA3BBEu, 0xB2BD0B28u, 0x2BB45A92u, 0x5CB36A04u, 0xC2D7FFA7u, 0xB5D0CF31u, 0x2CD99E8Bu, 0x5BDEAE1Du,
    0x9B64C2B0u, 0xEC63F226u, 0x756AA39Cu, 0x026D930Au, 0x9C0906A9u, 0xEB0E363Fu, 0x72076785u, 0x05005713u,
    0x95BF4A82u, 0xE2B87A14u, 0x7BB12BAEu, 0x0CB61B38u, 0x92D28E9Bu, 0xE5D5BE0Du, 0x7CDCEFB7u, 0x0BDBDF21u,
    0x86D3D2D4u, 0xF1D4E242u, 0x68DDB3F8u, 0x1FDA836Eu, 0x81BE16CDu, 0xF6B9265Bu, 0x6FB077E1u, 0x18B74777u,
    0x88085AE6u, 0xFF0F6A70u, 0x66063BCAu, 0x11010B5Cu, 0x8F659EFFu, 0xF862AE69u, 0x616BFFD3u, 0x166CCF45u,
    0xA00AE278u, 0xD70DD2EEu, 0x4E048354u, 0x3903B3C2u, 0xA7672661u, 0xD06016F7u, 0x4969474Du, 0x3E6E77DBu,
    0xAED16A4Au, 0xD9D65ADCu, 0x40DF0B66u, 0x37D83BF0u, 0xA9BCAE53u, 0xDEBB9EC5u, 0x47B2CF7Fu, 0x30B5FFE9u,
    0xBDBDF21Cu, 0xCABAC28Au, 0x53B39330u, 0x24B4A3A6u, 0xBAD03605u, 0xCDD70693u, 0x54DE5729u, 0x23D967BFu,
    0xB3667A2Eu, 0xC4614AB8u, 0x5D681B02u, 0x2A6F2B94u, 0xB40BBE37u, 0xC30C8EA1u, 0x5A05DF1Bu, 0x2D02EF8Du
};

static inline uint32_t crc32_update(uint32_t crc, const uint8_t *p, size_t len) {
    for (size_t i = 0; i < len; ++i) {
        crc = k_crc32_lut[(crc ^ p[i]) & 0xFFu] ^ (crc >> 8);
    }
    return crc;
}

uint32_t vnet_crc32(const void *data, size_t len) {
    if (!data && len > 0u) return 0u;
    return ~crc32_update(0xFFFFFFFFu, (const uint8_t *)data, len);
}

/* =========================================================================
 * Framed Packet Codec (18-Byte Big-Endian Header + Payload)
 * Wire layout (datagram-framed; payload_len = datagram_len - 18):
 *   [0..3]   Magic 'VNET' (0x564E4554)
 *   [4]      Protocol version (1)
 *   [5]      Packet type
 *   [6..7]   Sequence number (u16 BE)
 *   [8..9]   Ack sequence (u16 BE)
 *   [10..13] Selective-ACK bitmask (u32 BE)
 *   [14..17] IEEE 802.3 CRC-32 over entire packet with [14..17] zeroed (u32 BE)
 *   [18..]   Payload bytes (0..65535)
 * ========================================================================= */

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
    /* Piecewise LUT CRC over [0..13], four zero bytes, and payload [18..len) without mutating buf */
    static const uint8_t k_zero4[4] = { 0u, 0u, 0u, 0u };
    uint32_t crc = 0xFFFFFFFFu;
    crc = crc32_update(crc, buf, 14u);
    crc = crc32_update(crc, k_zero4, 4u);
    if (plen > 0u) {
        crc = crc32_update(crc, buf + VNET_PKT_HEADER_BYTES, plen);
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
        if (diff > 32u) {
            st->recv_bits = 0u;
        } else if (diff == 32u) {
            st->recv_bits = (1u << 31);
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
