/* SPDX-License-Identifier: MIT */
#ifndef VITANET_H
#define VITANET_H

#include "vitanet_types.h"

#ifdef __cplusplus
extern "C" {
#endif

/* =========================================================================
 * Lifecycle & Wi-Fi / Ad-Hoc Status
 * ========================================================================= */

void       vnet_desc_defaults(VnetDesc *desc);
VnetResult vnet_init(const VnetDesc *desc);
void       vnet_shutdown(void);

VnetResult vnet_get_status(VnetStatus *out_status);
VnetResult vnet_resolve_ipv4(const char *hostname, uint32_t *out_ipv4_host);

/** Query local PS Vita Ad-Hoc connected peer IPv4 addresses (host byte order). */
VnetResult vnet_adhoc_get_peers(uint32_t *out_ipv4_hosts, uint32_t max_peers, uint32_t *out_count);

/* =========================================================================
 * Non-Blocking UDP & TCP Sockets
 * ========================================================================= */

VnetSocket vnet_udp_open(uint16_t bind_port, bool non_blocking, bool allow_broadcast);
int32_t    vnet_udp_sendto(VnetSocket sock, const VnetAddr *dst, const void *data, size_t len);
int32_t    vnet_udp_recvfrom(VnetSocket sock, VnetAddr *out_src, void *buf, size_t cap);

VnetSocket vnet_tcp_connect(const VnetAddr *dst, bool non_blocking);
VnetSocket vnet_tcp_listen(uint16_t bind_port, int backlog, bool non_blocking);
VnetSocket vnet_tcp_accept(VnetSocket listen_sock, VnetAddr *out_peer, bool non_blocking);
int32_t    vnet_tcp_send(VnetSocket sock, const void *data, size_t len);
int32_t    vnet_tcp_recv(VnetSocket sock, void *buf, size_t cap);

void       vnet_socket_close(VnetSocket sock);

/* =========================================================================
 * Simple HTTP / HTTPS Client (SceHttp + SceSsl)
 * ========================================================================= */

VnetResult vnet_http_request(const VnetHttpRequest *req,
                             void *out_body, size_t body_cap,
                             VnetHttpResponse *out_resp);

VnetResult vnet_http_get(const char *url, void *out_body, size_t body_cap,
                         VnetHttpResponse *out_resp);

/* =========================================================================
 * Portable IPv4 Helpers, Packet Framing (CRC-32), ACK Tracker & LAN Beacon
 * ========================================================================= */

bool       vnet_ipv4_parse(const char *str, uint32_t *out_ipv4_host);
void       vnet_ipv4_format(uint32_t ipv4_host, char out_str[16]);

uint32_t   vnet_crc32(const void *data, size_t len);

/** Encode a VNET framed packet (18-byte big-endian header + payload) with CRC-32. */
size_t     vnet_pkt_encode(uint8_t type, uint16_t seq, uint16_t ack, uint32_t ack_bits,
                           const void *payload, uint16_t payload_len,
                           uint8_t *out_buf, size_t out_cap);

/** Decode & verify CRC-32 of a VNET packet; sets `*out_payload` pointing inside `buf`. */
VnetResult vnet_pkt_decode(const uint8_t *buf, size_t len,
                           VnetPacketHeader *out_hdr,
                           const uint8_t **out_payload);

/** Wraparound-safe 16-bit sequence comparison (returns true if `s1` is newer than `s2`). */
bool       vnet_seq_newer(uint16_t s1, uint16_t s2);

/** Initialize and update a 16-bit sequence / 32-bit selective-ACK tracker. */
void       vnet_ack_init(VnetAckState *st);
uint16_t   vnet_ack_next_local(VnetAckState *st);
bool       vnet_ack_on_receive(VnetAckState *st, uint16_t remote_seq);

/** Encode / decode a 48-byte UDP LAN broadcast discovery beacon. */
size_t     vnet_lan_encode_beacon(const VnetLanBeacon *beacon, uint8_t out_buf[VNET_LAN_BEACON_BYTES]);
VnetResult vnet_lan_decode_beacon(const uint8_t *buf, size_t len, VnetLanBeacon *out_beacon);

#ifdef __cplusplus
}
#endif

#endif /* VITANET_H */
