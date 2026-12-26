/* SPDX-License-Identifier: MIT */
#include "vitanet/vitanet.h"
#include <stdlib.h>
#include <string.h>

void vnet_desc_defaults(VnetDesc *desc) {
    if (!desc) return;
    memset(desc, 0, sizeof(*desc));
    desc->net_pool_bytes  = 256u * 1024u;
    desc->ssl_pool_bytes  = 256u * 1024u;
    desc->http_pool_bytes = 256u * 1024u;
    desc->enable_http_ssl = true;
    desc->user_agent      = "VitaNet/1.0";
}

#ifdef VITANET_HOST_ONLY

VnetResult vnet_init(const VnetDesc *desc) { (void)desc; return VNET_OK; }
void       vnet_shutdown(void) {}
VnetResult vnet_get_status(VnetStatus *out_status) {
    if (!out_status) return VNET_ERR_INVALID_ARG;
    memset(out_status, 0, sizeof(*out_status));
    return VNET_OK;
}
VnetResult vnet_resolve_ipv4(const char *hostname, uint32_t *out_ipv4_host) {
    return vnet_ipv4_parse(hostname, out_ipv4_host) ? VNET_OK : VNET_ERR_UNSUPPORTED;
}
VnetResult vnet_adhoc_get_peers(uint32_t *out_ipv4_hosts, uint32_t max_peers, uint32_t *out_count) {
    (void)out_ipv4_hosts; (void)max_peers;
    if (out_count) *out_count = 0u;
    return VNET_OK;
}
VnetSocket vnet_udp_open(uint16_t bind_port, bool non_blocking, bool allow_broadcast) {
    (void)bind_port; (void)non_blocking; (void)allow_broadcast; return VNET_INVALID_SOCKET;
}
int32_t    vnet_udp_sendto(VnetSocket sock, const VnetAddr *dst, const void *data, size_t len) {
    (void)sock; (void)dst; (void)data; (void)len; return VNET_ERR_UNSUPPORTED;
}
int32_t    vnet_udp_recvfrom(VnetSocket sock, VnetAddr *out_src, void *buf, size_t cap) {
    (void)sock; (void)out_src; (void)buf; (void)cap; return VNET_ERR_UNSUPPORTED;
}
VnetSocket vnet_tcp_connect(const VnetAddr *dst, bool non_blocking) {
    (void)dst; (void)non_blocking; return VNET_INVALID_SOCKET;
}
VnetSocket vnet_tcp_listen(uint16_t bind_port, int backlog, bool non_blocking) {
    (void)bind_port; (void)backlog; (void)non_blocking; return VNET_INVALID_SOCKET;
}
VnetSocket vnet_tcp_accept(VnetSocket listen_sock, VnetAddr *out_peer, bool non_blocking) {
    (void)listen_sock; (void)out_peer; (void)non_blocking; return VNET_INVALID_SOCKET;
}
int32_t    vnet_tcp_send(VnetSocket sock, const void *data, size_t len) {
    (void)sock; (void)data; (void)len; return VNET_ERR_UNSUPPORTED;
}
int32_t    vnet_tcp_recv(VnetSocket sock, void *buf, size_t cap) {
    (void)sock; (void)buf; (void)cap; return VNET_ERR_UNSUPPORTED;
}
void       vnet_socket_close(VnetSocket sock) { (void)sock; }
VnetResult vnet_http_request(const VnetHttpRequest *req, void *out_body, size_t body_cap, VnetHttpResponse *out_resp) {
    (void)req; (void)out_body; (void)body_cap; (void)out_resp; return VNET_ERR_UNSUPPORTED;
}
VnetResult vnet_http_get(const char *url, void *out_body, size_t body_cap, VnetHttpResponse *out_resp) {
    (void)url; (void)out_body; (void)body_cap; (void)out_resp; return VNET_ERR_UNSUPPORTED;
}

#else /* PS Vita Hardware Backend (SceNet / SceNetCtl / SceSsl / SceHttp) */

#include <psp2/libssl.h>
#include <psp2/net/http.h>
#include <psp2/net/net.h>
#include <psp2/net/netctl.h>
#include <psp2/sysmodule.h>
#include <stdio.h>

static struct {
    bool     initialized;
    bool     http_ssl_inited;
    void    *net_pool;
    VnetDesc desc;
    char     user_agent[64];
} s_net;

static inline uint32_t swap_u32(uint32_t v) {
    return ((v & 0x000000FFu) << 24) | ((v & 0x0000FF00u) << 8) |
           ((v & 0x00FF0000u) >> 8)  | ((v & 0xFF000000u) >> 24);
}

static void fill_sockaddr_in(SceNetSockaddrIn *sa, uint32_t ipv4_host, uint16_t port) {
    memset(sa, 0, sizeof(*sa));
    sa->sin_len         = (unsigned char)sizeof(*sa);
    sa->sin_family      = SCE_NET_AF_INET;
    sa->sin_port        = sceNetHtons(port);
    sa->sin_addr.s_addr = swap_u32(ipv4_host);
}

VnetResult vnet_init(const VnetDesc *desc) {
    if (s_net.initialized) return VNET_ERR_ALREADY_INIT;
    memset(&s_net, 0, sizeof(s_net));
    if (desc) {
        s_net.desc = *desc;
    } else {
        vnet_desc_defaults(&s_net.desc);
    }
    if (s_net.desc.net_pool_bytes < 64u * 1024u) s_net.desc.net_pool_bytes = 256u * 1024u;
    if (s_net.desc.ssl_pool_bytes < 64u * 1024u) s_net.desc.ssl_pool_bytes = 256u * 1024u;
    if (s_net.desc.http_pool_bytes < 64u * 1024u) s_net.desc.http_pool_bytes = 256u * 1024u;
    const char *ua = s_net.desc.user_agent ? s_net.desc.user_agent : "VitaNet/1.0";
    strncpy(s_net.user_agent, ua, sizeof(s_net.user_agent) - 1u);

    if (sceSysmoduleIsLoaded(SCE_SYSMODULE_NET) != SCE_SYSMODULE_LOADED) {
        if (sceSysmoduleLoadModule(SCE_SYSMODULE_NET) < 0) return VNET_ERR_SYS;
    }

    s_net.net_pool = malloc(s_net.desc.net_pool_bytes);
    if (!s_net.net_pool) return VNET_ERR_OUT_OF_MEMORY;

    SceNetInitParam param;
    param.memory = s_net.net_pool;
    param.size   = (int)s_net.desc.net_pool_bytes;
    param.flags  = 0;
    int r = sceNetInit(&param);
    if (r < 0 && r != (int)SCE_NET_ERROR_EEXIST) {
        free(s_net.net_pool);
        s_net.net_pool = NULL;
        return VNET_ERR_SYS;
    }
    if (sceNetCtlInit() < 0) {
        sceNetTerm();
        free(s_net.net_pool);
        s_net.net_pool = NULL;
        return VNET_ERR_SYS;
    }

    if (s_net.desc.enable_http_ssl) {
        if (sceSysmoduleIsLoaded(SCE_SYSMODULE_SSL) != SCE_SYSMODULE_LOADED) {
            sceSysmoduleLoadModule(SCE_SYSMODULE_SSL);
        }
        if (sceSysmoduleIsLoaded(SCE_SYSMODULE_HTTP) != SCE_SYSMODULE_LOADED) {
            sceSysmoduleLoadModule(SCE_SYSMODULE_HTTP);
        }
        if (sceSslInit(s_net.desc.ssl_pool_bytes) >= 0 ||
            sceHttpInit(s_net.desc.http_pool_bytes) >= 0) {
            /* Ensure Http is initialized even if Ssl succeeded */
            sceHttpInit(s_net.desc.http_pool_bytes);
            s_net.http_ssl_inited = true;
        }
    }

    s_net.initialized = true;
    return VNET_OK;
}

void vnet_shutdown(void) {
    if (!s_net.initialized) return;
    if (s_net.http_ssl_inited) {
        sceHttpTerm();
        sceSslTerm();
        s_net.http_ssl_inited = false;
    }
    sceNetCtlTerm();
    sceNetTerm();
    free(s_net.net_pool);
    memset(&s_net, 0, sizeof(s_net));
}

VnetResult vnet_get_status(VnetStatus *out_status) {
    if (!s_net.initialized) return VNET_ERR_NOT_INIT;
    if (!out_status) return VNET_ERR_INVALID_ARG;
    memset(out_status, 0, sizeof(*out_status));

    int state = SCE_NETCTL_STATE_DISCONNECTED;
    if (sceNetCtlInetGetState(&state) >= 0) {
        out_status->state = (VnetConnState)state;
    }
    SceNetCtlInfo info;
    if (sceNetCtlInetGetInfo(SCE_NETCTL_INFO_GET_IP_ADDRESS, &info) >= 0) {
        snprintf(out_status->ip_str, sizeof(out_status->ip_str), "%.*s",
                 (int)(sizeof(out_status->ip_str) - 1u), info.ip_address);
    }
    if (sceNetCtlInetGetInfo(SCE_NETCTL_INFO_GET_SSID, &info) >= 0) {
        snprintf(out_status->ssid, sizeof(out_status->ssid), "%.*s",
                 (int)(sizeof(out_status->ssid) - 1u), info.ssid);
    }
    if (sceNetCtlInetGetInfo(SCE_NETCTL_INFO_GET_RSSI_PERCENTAGE, &info) >= 0) {
        out_status->rssi_percent = info.rssi_percentage;
    }
    SceNetEtherAddr mac;
    if (sceNetGetMacAddress(&mac, 0) >= 0) {
        memcpy(out_status->mac, mac.data, 6u);
    }
    return VNET_OK;
}

VnetResult vnet_resolve_ipv4(const char *hostname, uint32_t *out_ipv4_host) {
    if (!hostname || !out_ipv4_host) return VNET_ERR_INVALID_ARG;
    if (vnet_ipv4_parse(hostname, out_ipv4_host)) return VNET_OK;
    if (!s_net.initialized) return VNET_ERR_NOT_INIT;

    int rid = sceNetResolverCreate("VnetRes", NULL, 0);
    if (rid < 0) return VNET_ERR_DNS;
    SceNetInAddr addr;
    int r = sceNetResolverStartNtoa(rid, hostname, &addr, 5 * 1000 * 1000, 2, 0);
    sceNetResolverDestroy(rid);
    if (r < 0) return VNET_ERR_DNS;
    *out_ipv4_host = swap_u32(addr.s_addr);
    return VNET_OK;
}

VnetResult vnet_adhoc_get_peers(uint32_t *out_ipv4_hosts, uint32_t max_peers, uint32_t *out_count) {
    if (!s_net.initialized) return VNET_ERR_NOT_INIT;
    if (out_count) *out_count = 0u;
    if (!out_ipv4_hosts || max_peers == 0u) return VNET_ERR_INVALID_ARG;

    unsigned int buflen = max_peers * (unsigned int)sizeof(SceNetCtlAdhocPeerInfo);
    SceNetCtlAdhocPeerInfo *peers = (SceNetCtlAdhocPeerInfo *)malloc(buflen);
    if (!peers) return VNET_ERR_OUT_OF_MEMORY;

    int r = sceNetCtlAdhocGetPeerList(&buflen, peers);
    if (r < 0) {
        free(peers);
        return VNET_ERR_SYS;
    }

    uint32_t count = buflen / (uint32_t)sizeof(SceNetCtlAdhocPeerInfo);
    if (count > max_peers) count = max_peers;
    for (uint32_t i = 0; i < count; ++i) {
        out_ipv4_hosts[i] = swap_u32(peers[i].inet_addr.s_addr);
    }
    free(peers);
    if (out_count) *out_count = count;
    return VNET_OK;
}

VnetSocket vnet_udp_open(uint16_t bind_port, bool non_blocking, bool allow_broadcast) {
    if (!s_net.initialized) return VNET_INVALID_SOCKET;
    int s = sceNetSocket("VnetUDP", SCE_NET_AF_INET, SCE_NET_SOCK_DGRAM, 0);
    if (s < 0) return VNET_INVALID_SOCKET;

    int one = 1;
    sceNetSetsockopt(s, SCE_NET_SOL_SOCKET, SCE_NET_SO_REUSEADDR, &one, sizeof(one));
    if (non_blocking) {
        sceNetSetsockopt(s, SCE_NET_SOL_SOCKET, SCE_NET_SO_NBIO, &one, sizeof(one));
    }
    if (allow_broadcast) {
        sceNetSetsockopt(s, SCE_NET_SOL_SOCKET, SCE_NET_SO_BROADCAST, &one, sizeof(one));
    }

    if (bind_port != 0u) {
        SceNetSockaddrIn sa;
        fill_sockaddr_in(&sa, SCE_NET_INADDR_ANY, bind_port);
        if (sceNetBind(s, (const SceNetSockaddr *)&sa, sizeof(sa)) < 0) {
            sceNetSocketClose(s);
            return VNET_INVALID_SOCKET;
        }
    }
    return (VnetSocket)s;
}

int32_t vnet_udp_sendto(VnetSocket sock, const VnetAddr *dst, const void *data, size_t len) {
    if (sock < 0 || !dst || (!data && len > 0u)) return VNET_ERR_INVALID_ARG;
    SceNetSockaddrIn sa;
    fill_sockaddr_in(&sa, dst->ipv4_host, dst->port);
    int r = sceNetSendto(sock, data, (unsigned int)len, 0, (const SceNetSockaddr *)&sa, sizeof(sa));
    if (r < 0) {
        if ((uint32_t)r == (uint32_t)SCE_NET_ERROR_EWOULDBLOCK) return VNET_ERR_WOULD_BLOCK;
        return VNET_ERR_SYS;
    }
    return (int32_t)r;
}

int32_t vnet_udp_recvfrom(VnetSocket sock, VnetAddr *out_src, void *buf, size_t cap) {
    if (sock < 0 || !buf || cap == 0u) return VNET_ERR_INVALID_ARG;
    SceNetSockaddrIn sa;
    unsigned int slen = sizeof(sa);
    int r = sceNetRecvfrom(sock, buf, (unsigned int)cap, 0, (SceNetSockaddr *)&sa, &slen);
    if (r < 0) {
        if ((uint32_t)r == (uint32_t)SCE_NET_ERROR_EWOULDBLOCK) return VNET_ERR_WOULD_BLOCK;
        return VNET_ERR_SYS;
    }
    if (out_src) {
        out_src->ipv4_host = swap_u32(sa.sin_addr.s_addr);
        out_src->port      = sceNetNtohs(sa.sin_port);
    }
    return (int32_t)r;
}

VnetSocket vnet_tcp_connect(const VnetAddr *dst, bool non_blocking) {
    if (!s_net.initialized || !dst) return VNET_INVALID_SOCKET;
    int s = sceNetSocket("VnetTCP", SCE_NET_AF_INET, SCE_NET_SOCK_STREAM, 0);
    if (s < 0) return VNET_INVALID_SOCKET;

    int one = 1;
    sceNetSetsockopt(s, SCE_NET_IPPROTO_TCP, SCE_NET_TCP_NODELAY, &one, sizeof(one));
    if (non_blocking) {
        sceNetSetsockopt(s, SCE_NET_SOL_SOCKET, SCE_NET_SO_NBIO, &one, sizeof(one));
    }

    SceNetSockaddrIn sa;
    fill_sockaddr_in(&sa, dst->ipv4_host, dst->port);
    int r = sceNetConnect(s, (const SceNetSockaddr *)&sa, sizeof(sa));
    if (r < 0 && (uint32_t)r != (uint32_t)SCE_NET_ERROR_EINPROGRESS &&
        (uint32_t)r != (uint32_t)SCE_NET_ERROR_EWOULDBLOCK) {
        sceNetSocketClose(s);
        return VNET_INVALID_SOCKET;
    }
    return (VnetSocket)s;
}

VnetSocket vnet_tcp_listen(uint16_t bind_port, int backlog, bool non_blocking) {
    if (!s_net.initialized) return VNET_INVALID_SOCKET;
    int s = sceNetSocket("VnetSrv", SCE_NET_AF_INET, SCE_NET_SOCK_STREAM, 0);
    if (s < 0) return VNET_INVALID_SOCKET;

    int one = 1;
    sceNetSetsockopt(s, SCE_NET_SOL_SOCKET, SCE_NET_SO_REUSEADDR, &one, sizeof(one));
    if (non_blocking) {
        sceNetSetsockopt(s, SCE_NET_SOL_SOCKET, SCE_NET_SO_NBIO, &one, sizeof(one));
    }

    SceNetSockaddrIn sa;
    fill_sockaddr_in(&sa, SCE_NET_INADDR_ANY, bind_port);
    if (sceNetBind(s, (const SceNetSockaddr *)&sa, sizeof(sa)) < 0 ||
        sceNetListen(s, backlog > 0 ? backlog : 4) < 0) {
        sceNetSocketClose(s);
        return VNET_INVALID_SOCKET;
    }
    return (VnetSocket)s;
}

VnetSocket vnet_tcp_accept(VnetSocket listen_sock, VnetAddr *out_peer, bool non_blocking) {
    if (listen_sock < 0) return VNET_INVALID_SOCKET;
    SceNetSockaddrIn sa;
    unsigned int slen = sizeof(sa);
    int c = sceNetAccept(listen_sock, (SceNetSockaddr *)&sa, &slen);
    if (c < 0) return VNET_INVALID_SOCKET;
    int one = 1;
    sceNetSetsockopt(c, SCE_NET_IPPROTO_TCP, SCE_NET_TCP_NODELAY, &one, sizeof(one));
    if (non_blocking) {
        sceNetSetsockopt(c, SCE_NET_SOL_SOCKET, SCE_NET_SO_NBIO, &one, sizeof(one));
    }
    if (out_peer) {
        out_peer->ipv4_host = swap_u32(sa.sin_addr.s_addr);
        out_peer->port      = sceNetNtohs(sa.sin_port);
    }
    return (VnetSocket)c;
}

int32_t vnet_tcp_send(VnetSocket sock, const void *data, size_t len) {
    if (sock < 0 || (!data && len > 0u)) return VNET_ERR_INVALID_ARG;
    int r = sceNetSend(sock, data, (unsigned int)len, 0);
    if (r < 0) {
        if ((uint32_t)r == (uint32_t)SCE_NET_ERROR_EWOULDBLOCK) return VNET_ERR_WOULD_BLOCK;
        return VNET_ERR_SYS;
    }
    return (int32_t)r;
}

int32_t vnet_tcp_recv(VnetSocket sock, void *buf, size_t cap) {
    if (sock < 0 || !buf || cap == 0u) return VNET_ERR_INVALID_ARG;
    int r = sceNetRecv(sock, buf, (unsigned int)cap, 0);
    if (r == 0) return VNET_ERR_DISCONNECTED;
    if (r < 0) {
        if ((uint32_t)r == (uint32_t)SCE_NET_ERROR_EWOULDBLOCK) return VNET_ERR_WOULD_BLOCK;
        return VNET_ERR_SYS;
    }
    return (int32_t)r;
}

void vnet_socket_close(VnetSocket sock) {
    if (sock >= 0) sceNetSocketClose(sock);
}

/* =========================================================================
 * Simple HTTP / HTTPS Client (SceHttp + SceSsl)
 * ========================================================================= */

static int map_http_method(VnetHttpMethod m) {
    switch (m) {
        case VNET_HTTP_POST:   return SCE_HTTP_METHOD_POST;
        case VNET_HTTP_HEAD:   return SCE_HTTP_METHOD_HEAD;
        case VNET_HTTP_PUT:    return SCE_HTTP_METHOD_PUT;
        case VNET_HTTP_DELETE: return SCE_HTTP_METHOD_DELETE;
        case VNET_HTTP_GET:
        default:               return SCE_HTTP_METHOD_GET;
    }
}

VnetResult vnet_http_request(const VnetHttpRequest *req,
                             void *out_body, size_t body_cap,
                             VnetHttpResponse *out_resp) {
    if (!s_net.initialized || !s_net.http_ssl_inited) return VNET_ERR_NOT_INIT;
    if (!req || !req->url) return VNET_ERR_INVALID_ARG;

    if (out_resp) memset(out_resp, 0, sizeof(*out_resp));

    int tmpl = sceHttpCreateTemplate(s_net.user_agent, SCE_HTTP_VERSION_1_1, SCE_TRUE);
    if (tmpl < 0) return VNET_ERR_HTTP;

    unsigned int timeout_us = (req->timeout_ms > 0u ? req->timeout_ms : 10000u) * 1000u;
    sceHttpSetResolveTimeOut(tmpl, timeout_us);
    sceHttpSetConnectTimeOut(tmpl, timeout_us);
    sceHttpSetSendTimeOut(tmpl, timeout_us);
    sceHttpSetRecvTimeOut(tmpl, timeout_us);
    if (req->verify_tls) {
        sceHttpsEnableOption(SCE_HTTPS_FLAG_SERVER_VERIFY);
    } else {
        sceHttpsDisableOption(SCE_HTTPS_FLAG_SERVER_VERIFY);
    }

    int conn = sceHttpCreateConnectionWithURL(tmpl, req->url, SCE_FALSE);
    if (conn < 0) {
        sceHttpDeleteTemplate(tmpl);
        return VNET_ERR_HTTP;
    }

    int hreq = sceHttpCreateRequestWithURL(conn, map_http_method(req->method),
                                           req->url, (unsigned long long)req->body_len);
    if (hreq < 0) {
        sceHttpDeleteConnection(conn);
        sceHttpDeleteTemplate(tmpl);
        return VNET_ERR_HTTP;
    }

    if (req->content_type) {
        sceHttpAddRequestHeader(hreq, "Content-Type", req->content_type, SCE_HTTP_HEADER_OVERWRITE);
    }

    int r = sceHttpSendRequest(hreq, req->body, (unsigned int)req->body_len);
    if (r < 0) {
        sceHttpDeleteRequest(hreq);
        sceHttpDeleteConnection(conn);
        sceHttpDeleteTemplate(tmpl);
        return VNET_ERR_HTTP;
    }

    int status = 0;
    sceHttpGetStatusCode(hreq, &status);

    size_t total_read = 0u;
    if (out_body && body_cap > 0u) {
        uint8_t *dst = (uint8_t *)out_body;
        while (total_read < body_cap) {
            int n = sceHttpReadData(hreq, dst + total_read, (unsigned int)(body_cap - total_read));
            if (n <= 0) break;
            total_read += (size_t)n;
        }
    }

    if (out_resp) {
        out_resp->status_code = status;
        out_resp->body_len    = total_read;
    }

    sceHttpDeleteRequest(hreq);
    sceHttpDeleteConnection(conn);
    sceHttpDeleteTemplate(tmpl);
    return VNET_OK;
}

VnetResult vnet_http_get(const char *url, void *out_body, size_t body_cap,
                         VnetHttpResponse *out_resp) {
    VnetHttpRequest req;
    memset(&req, 0, sizeof(req));
    req.method     = VNET_HTTP_GET;
    req.url        = url;
    req.verify_tls = true;
    req.timeout_ms = 10000u;
    return vnet_http_request(&req, out_body, body_cap, out_resp);
}

#endif /* !VITANET_HOST_ONLY */
