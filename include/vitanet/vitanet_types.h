/* SPDX-License-Identifier: MIT */
#ifndef VITANET_TYPES_H
#define VITANET_TYPES_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define VITANET_VERSION_MAJOR 1
#define VITANET_VERSION_MINOR 0
#define VITANET_VERSION_PATCH 0

#define VNET_PKT_MAGIC        0x564E4554u /* 'VNET' */
#define VNET_PKT_HEADER_BYTES 18u
#define VNET_LAN_BEACON_BYTES 48u

typedef enum {
    VNET_OK = 0,
    VNET_ERR_INVALID_ARG = -1,
    VNET_ERR_ALREADY_INIT = -2,
    VNET_ERR_NOT_INIT = -3,
    VNET_ERR_OUT_OF_MEMORY = -4,
    VNET_ERR_SYS = -5,
    VNET_ERR_WOULD_BLOCK = -6,
    VNET_ERR_DISCONNECTED = -7,
    VNET_ERR_DNS = -8,
    VNET_ERR_HTTP = -9,
    VNET_ERR_BAD_PACKET = -10,
    VNET_ERR_UNSUPPORTED = -11
} VnetResult;

typedef enum {
    VNET_CONN_DISCONNECTED = 0,
    VNET_CONN_CONNECTING   = 1,
    VNET_CONN_FINALIZING   = 2,
    VNET_CONN_CONNECTED    = 3
} VnetConnState;

typedef enum {
    VNET_HTTP_GET    = 0,
    VNET_HTTP_POST   = 1,
    VNET_HTTP_HEAD   = 2,
    VNET_HTTP_PUT    = 3,
    VNET_HTTP_DELETE = 4
} VnetHttpMethod;

typedef struct {
    uint32_t net_pool_bytes;  /* Default: 256 KiB for SceNet */
    uint32_t ssl_pool_bytes;  /* Default: 256 KiB for SceSsl */
    uint32_t http_pool_bytes; /* Default: 256 KiB for SceHttp */
    bool     enable_http_ssl; /* Default: true (set false for UDP/TCP-only low-RAM mode) */
    const char *user_agent;   /* Default: "VitaNet/1.0" */
} VnetDesc;

typedef struct {
    VnetConnState state;
    char          ip_str[16];
    char          ssid[36];
    uint8_t       mac[6];
    uint32_t      rssi_percent;
} VnetStatus;

typedef struct {
    uint32_t ipv4_host; /* Host-byte-order IPv4 (e.g. 0xC0A80001 = 192.168.0.1) */
    uint16_t port;      /* Host-byte-order port */
} VnetAddr;

typedef int VnetSocket;
#define VNET_INVALID_SOCKET ((VnetSocket)-1)

typedef struct {
    VnetHttpMethod method;
    const char    *url;
    const char    *content_type; /* Optional for POST/PUT */
    const void    *body;
    size_t         body_len;
    bool           verify_tls;   /* Default: true (set false for self-signed dev servers) */
    uint32_t       timeout_ms;   /* Default: 10000 ms */
} VnetHttpRequest;

typedef struct {
    int32_t  status_code;
    size_t   body_len;
} VnetHttpResponse;

/* =========================================================================
 * Portable Game Packet Framing, Sequence/ACK Tracker & LAN Discovery Beacon
 * ========================================================================= */

typedef struct {
    uint8_t  version;
    uint8_t  type;
    uint16_t seq;
    uint16_t ack;
    uint32_t ack_bits;
    uint16_t payload_len;
    uint32_t crc32;
} VnetPacketHeader;

typedef struct {
    uint16_t local_seq;
    uint16_t remote_seq;
    uint32_t recv_bits; /* Bit i = 1 if (remote_seq - 1 - i) was received */
    bool     has_remote;
} VnetAckState;

typedef struct {
    char     game_id[12];   /* e.g. "MLVGXM001" */
    char     room_name[24]; /* Null-terminated lobby name */
    uint16_t game_port;
    uint8_t  players;
    uint8_t  max_players;
    uint32_t flags;
} VnetLanBeacon;

#ifdef __cplusplus
}
#endif

#endif /* VITANET_TYPES_H */
