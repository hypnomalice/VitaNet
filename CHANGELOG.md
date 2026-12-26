# Changelog

## 1.0.0 — Initial Release
- `SceNet` / `SceNetCtl` lifecycle manager, Wi-Fi status query, DNS resolver, and Ad-Hoc peer list query.
- Non-blocking UDP (broadcast-capable) and TCP (`TCP_NODELAY`) socket wrappers with proper PS Vita `sin_len` and `EWOULDBLOCK` handling.
- `SceHttp` + `SceSsl` single-call HTTP/HTTPS client (`vnet_http_get`, `vnet_http_request`).
- Portable CRC-32 framed game packet codec, 16-bit wraparound sequence + 32-bit selective-ACK tracker, 48-byte LAN discovery beacons, and IPv4 helpers with host unit tests (`-DVITANET_HOST_ONLY`).
