# VitaNet

Clean-room, MIT-licensed PS Vita networking library wrapping **`SceNet`**, **`SceNetCtl`**, **`SceHttp` / `SceSsl`**, local **Ad-Hoc peer discovery**, and lightweight **CRC-32 UDP game packet framing**.

## Features
- **One-Call Initialization & Wi-Fi Status**: Loads required Sony sysmodules (`NET`, optional `SSL`/`HTTP`), manages the `SceNetInitParam` memory pool cleanly, and exposes IPv4, SSID, RSSI %, MAC address, and DNS resolution (`vnet_resolve_ipv4`).
- **Non-Blocking UDP & TCP Sockets**: Handles PS Vita `sin_len` / `SO_NBIO` / `SO_BROADCAST` / `SO_REUSEADDR` / `TCP_NODELAY` quirks cleanly and maps `SCE_NET_ERROR_EWOULDBLOCK` to `VNET_ERR_WOULD_BLOCK`.
- **Simple HTTP / HTTPS Client (`SceHttp` + `SceSsl`)**: Single-call `vnet_http_get()` / `vnet_http_request()` with timeouts and optional TLS verification toggle (set `enable_http_ssl = false` in `VnetDesc` to skip SSL/HTTP memory pools for UDP-only games).
- **Local Vita Ad-Hoc Peer Discovery**: `vnet_adhoc_get_peers()` wraps `sceNetCtlAdhocGetPeerList`.
- **Portable Game Packet Framing & LAN Beacons**: 18-byte big-endian framed header with IEEE CRC-32 verification, wraparound-safe 16-bit sequence + 32-bit selective-ACK bitfield tracker (for rollback/ghost netcode), and 48-byte UDP LAN broadcast discovery beacons.

## Building (VitaSDK)
```bash
cmake -B build \
  -DCMAKE_TOOLCHAIN_FILE="$VITASDK/share/vita.toolchain.cmake" \
  -DCMAKE_BUILD_TYPE=Release
cmake --build build -j
cmake --install build --prefix "$VITASDK/arm-vita-eabi"
```

## License
MIT — see [LICENSE](LICENSE).
