# Changelog

All notable changes to PulseCoAP are documented here.

Format follows [Keep a Changelog](https://keepachangelog.com/en/1.1.0/). Versions follow [Semantic Versioning](https://semver.org/spec/v2.0.0.html).

---

## [Unreleased]

---

## [1.2.0] - 2026-12-18

### Added

- `Client::getBlockwise()` with `ClientBlock` / `BlockHandler`: a Block2 GET that hands each block to a callback as it arrives instead of reassembling the body, so large downloads such as firmware images can be written to flash block by block ([#10](https://github.com/pulsecoreengineering/PulseCoAP/issues/10)). The first request negotiates `PULSECOAP_BLOCK_SZX`-sized blocks. Requires `PULSECOAP_ENABLE_BLOCKWISE=1`.
- `examples/BlockwiseFirmwareUpdate`: ESP32 OTA update over CoAP using `getBlockwise()`.
- `examples/PosixClient`: a CoAP GET from a Linux or macOS host, no device needed.

**Documentation**
- Docsify docs site (`docs/`)
- Getting started: Concepts, Quick start, Configuration, Transports & platforms
- API reference: Server, Client, Types & constants
- Use cases: Sensor dashboard, Observe, Deferred response, URI templates, Resource discovery
- Reference: FAQ, Changelog

---

## [1.1.0] - 2026-09-12

### Added

- Multicast discovery (RFC 7252 §8): `client.discover()` sends a NON GET for `/.well-known/core` to `224.0.1.187:5683`, and each reply fires a `DiscoverHandler`
- `Client::discover()` overload for a custom destination, such as `[FF02::FD]:5683` for IPv6
- `Client::allNodesEndpoint()`: returns the all-nodes `Endpoint`
- `PosixUdpTransport::joinMulticastGroup()` and `setMulticastOutboundInterface()`
- Config: `PULSECOAP_MAX_DISCOVERS`, `PULSECOAP_DISCOVER_TIMEOUT_MS`

---

## [1.0.0] - 2026-09-12

### Added

- `DtlsTransport`: DTLS 1.2 (RFC 6347) with pre-shared keys over mbedTLS. `addPsk()` registers keys on both server and client. Requires `PULSECOAP_ENABLE_DTLS 1`.
- Config: `PULSECOAP_ENABLE_DTLS`, `PULSECOAP_DTLS_MAX_SESSIONS`, `PULSECOAP_DTLS_MAX_PSK_ENTRIES`, `PULSECOAP_DTLS_IDENTITY_MAX_LEN`, `PULSECOAP_DTLS_PSK_MAX_LEN`, `PULSECOAP_DTLS_HANDSHAKE_TIMEOUT_MS`
- Examples: `DtlsClient`, `DtlsServer`, `DeferredResponse`, `MultiObserve`, `ResourceDiscovery`, `URITemplates`, `BlockwiseDownload`, `BlockwiseUpload`, `TwoDevicePeerToPeer`

---

## [0.9.0] - 2026-09-11

Initial public release.

### Added

**Core protocol**
- CoAP RFC 7252: Confirmable, Non-confirmable, Acknowledgement and Reset message types
- CoAP Observe, RFC 7641: server-side `notify()`, client-side `observe()` / `cancelObserve()`, several subscriptions at once
- Deferred (separate) responses, RFC 7252 §5.2.2: `res.deferred`, `req.deferHandle`, `server.respond()`
- URI templates: `:name` segments in resource paths, with `req.pathParam()` to read the matched values
- Resource discovery, RFC 6690: `/.well-known/core` registered automatically at `server.begin()`; `server.setResourceType()`

**Server API**
- `Server::addResource()`: path, method bitmask, handler, optional user context, observable flag
- `Server::notify()`: NON and CON (dead-peer detection) variants
- `Server::respond()`: sends a deferred response
- `Server::observerCount()`: observer count, for diagnostics
- `MethodMask`: `MethodGet`, `MethodPost`, `MethodPut`, `MethodDelete`
- `Request::pathParam()`, `Request::payload()`, `Request::payloadLength()`
- `Response::setPayload()`, `Response::deferred`

**Client API**
- `Client::get()`, `put()`, `post()`, `del()`, each in CON and NON variants
- `Client::observe()`, `cancelObserve()`
- `Client::setTimeoutHandler()`: one global timeout callback
- `TransactionPool`: shared tracker for in-flight CON messages, with retransmission

**Types**
- `Code` enum: all RFC 7252 method codes (Get/Post/Put/Delete) and response codes (2.xx–5.xx)
- `ContentFormat`: TextPlain, LinkFormat, Xml, OctetStream, Exi, Json, Cbor
- `MessageType`: Confirmable, NonConfirmable, Acknowledgement, Reset
- `Endpoint`: IPv4 and IPv6 (RFC 4291) address plus port; `==` / `!=` comparison
- `OptionNumber`: IfMatch, UriHost, ETag, Observe, UriPort, UriPath, ContentFormat, MaxAge, UriQuery, Block1, Block2

**Transports**
- `ArduinoUdpTransport`: wraps any `UDP&`-derived Arduino class (WiFiUDP, EthernetUDP)
- `PosixUdpTransport`: dual-stack `AF_INET6` socket; `localPort()`
- `LwIpUdpTransport`: bare-metal lwIP 2.x, dual-stack when `LWIP_IPV6=1`, configurable RX ring (`PULSECOAP_LWIP_RX_SLOTS`)

**Optional modules**
- Block-wise transfer, RFC 7959: Block1 (upload) and Block2 (download); requires `PULSECOAP_ENABLE_BLOCKWISE 1`

**Configuration macros**
- Message sizing: `PULSECOAP_MAX_MSG_SIZE`, `PULSECOAP_MAX_OPTIONS`, `PULSECOAP_MAX_TOKEN_LEN`
- Reliability: `PULSECOAP_MAX_TRANSACTIONS`, `PULSECOAP_ACK_TIMEOUT_MS`, `PULSECOAP_ACK_RANDOM_FACTOR_NUM/DEN`, `PULSECOAP_MAX_RETRANSMIT`
- Server sizing: `PULSECOAP_MAX_RESOURCES`, `PULSECOAP_MAX_OBSERVERS`, `PULSECOAP_MAX_URI_PATH_LEN`, `PULSECOAP_MAX_DEFERRED`, `PULSECOAP_MAX_LINK_FORMAT_LEN`
- URI templates: `PULSECOAP_MAX_PATH_PARAMS`, `PULSECOAP_MAX_PATH_PARAM_LEN`
- Block-wise: `PULSECOAP_BLOCK_SZX`, `PULSECOAP_MAX_BLOCK1_SESSIONS`, `PULSECOAP_BLOCK1_MAX_BODY`, `PULSECOAP_BLOCK2_MAX_BODY`

**Examples**
- `BasicServer`: GET `/sensors/temp`, observable resource
- `BasicClient`: periodic GET with timeout handler
- `ObserveClient`: subscribes and receives push notifications

---

[Unreleased]: https://github.com/pulsecoreengineering/PulseCoAP/compare/1.2.0...HEAD
[1.2.0]: https://github.com/pulsecoreengineering/PulseCoAP/releases/tag/1.2.0
[1.1.0]: https://github.com/pulsecoreengineering/PulseCoAP/commit/b16c1983e3ff9d4bcb7c0f516b68935df771fd6d
[1.0.0]: https://github.com/pulsecoreengineering/PulseCoAP/commit/bab6eaf67e11acaa05a53cc0ebc19c4d7678c080
[0.9.0]: https://github.com/pulsecoreengineering/PulseCoAP/releases/tag/0.9.0
