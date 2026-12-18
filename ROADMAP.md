# PulseCoAP roadmap

## Done (v0.1.0)

- The message codec (`PulseCoAPMessage`) does full RFC 7252 §3 encode and
  decode: header, 0–8 byte token, delta+length option encoding with both
  extended-byte cases (13 and 269 thresholds), and payload marker handling.
  It rejects malformed input: bad version, bad TKL, reserved nibble 15,
  truncated token/option/payload, and an empty payload marker. 46
  host-side checks in `test/test_message_codec.cpp`.
- The reliability layer (`TransactionPool`) is a fixed pool of in-flight
  Confirmable messages with RFC 7252 §4.8 exponential backoff and jitter.
  It gives up after `PULSECOAP_MAX_RETRANSMIT` retries and its timing is
  wraparound-safe. 28 checks in `test/test_transaction_pool.cpp`.
- The server role has resource registration with a method bitmask,
  exact-path dispatch, piggybacked responses, and Observe (RFC 7641)
  register/notify/deregister.
- The client role does GET/PUT/POST/DELETE (confirmable or
  non-confirmable), Observe registration with a repeating notification
  callback, `cancelObserve()`, and automatic retry through `TransactionPool`.
- A transport abstraction, plus an ESP32/Arduino `WiFiUDP` adapter
  (`PulseCoAPTransportArduinoUDP.h`).
- Compile-time role selection (`PULSECOAP_ROLE_CLIENT_ONLY` /
  `PULSECOAP_ROLE_SERVER_ONLY`). All sizing and timing knobs live in
  `PulseCoAPConfig.h`.
- An end-to-end integration test (`test/test_client_server_integration.cpp`)
  runs a real `Server` and `Client` that exchange real wire-format messages
  over an in-process loopback `Transport` double. It covers GET, PUT, and
  Observe register+notify. 24 checks.

## Done (v0.2.1)

- Both roles now handle incoming RST messages. On the server, a RST that
  matches an observer's last-sent message ID deactivates that observer slot
  immediately (RFC 7641 §4.2). On the client, a RST for an in-flight CON
  request completes the transaction and fires `TimeoutHandler` right away
  instead of waiting out `MAX_RETRANSMIT` retries. `TransactionPool` gained
  a `getToken()` helper so the client can recover the pending request's
  token from a RST, which carries only a message ID. `LoopbackTransport`
  gained `injectPacket()` / `peek()` for injecting RSTs in tests. 18 new
  integration checks.

## Done (v0.2.0)

- `.well-known/core` resource discovery (CoRE Link Format, RFC 6690).
  `Server::begin()` registers `/.well-known/core` automatically. A `GET` on
  it returns every user-registered resource path in CoRE Link Format
  (Content-Format 40), with `;obs` on observable resources and `;rt="…"`
  when set through `setResourceType()`. Once a client can discover the
  server's resources, it needs no hardcoded IPs. 27 new integration checks.

## Done (v0.3.0)

- Separate (non-piggybacked) responses, RFC 7252 §5.2.2. A handler
  registered with `Server::addResource()` can set `res.deferred = true` and
  store `req.deferHandle`. The server sends an empty ACK to a CON request
  at once, which stops retransmission, and later calls
  `server.respond(handle, code, payload, length)` to send the real answer.
  The separate response is CON when the original request was Confirmable
  (registered in the server's embedded `TransactionPool` and retransmitted
  until ACK'd) and NON otherwise. `Client::poll()` now ACKs incoming CON
  responses from the server, which closes the retransmission cycle. 35 new
  integration checks; 178 checks across all suites.

## Done (v0.4.0)

- CON (reliable) Observe notifications, RFC 7641 §4.5. `notify()` takes a
  new `bool confirmable = false` parameter. When it is true, the
  notification goes out as a Confirmable message, is registered in the
  server's `TransactionPool`, and is retransmitted with RFC 7252 §4.8
  backoff until ACK'd. If all `MAX_RETRANSMIT` retries pass with no ACK,
  the observer slot is freed silently, so dead peers get dropped without
  any application code. `Client::poll()` already ACKs incoming CON
  responses from the server (added in v0.3.0). The recommended pattern is
  to send every Nth push as CON to prune stale registrations. 21 new
  integration checks; 199 checks total.

## Done (v0.5.0)

- Block-wise transfer (Block1/Block2, RFC 7959), gated on
  `PULSECOAP_ENABLE_BLOCKWISE=1`. For Block2, the server fragments large
  GET responses itself: the handler returns the full payload, and the
  server slices it and answers each follow-up GET with the right block.
  The client reassembles all blocks and fires `onResponse` once with the
  complete payload. For Block1, the client fragments large PUT/POST
  uploads: it sends blocks in sequence, moves on after each 2.31 Continue,
  and fires `onResponse` when the server returns the final 2.04/2.01. The
  server reassembles Block1 uploads into a fixed buffer and passes the
  full body to the resource handler through `req.payload()`/`req.payloadLength()`.
  New config knobs: `PULSECOAP_BLOCK_SZX` (block size exponent, default
  4 = 256 B), `PULSECOAP_MAX_BLOCK1_SESSIONS`, `PULSECOAP_BLOCK1_MAX_BODY`,
  `PULSECOAP_BLOCK2_MAX_BODY`. 29 new checks in `test/test_blockwise.cpp`;
  228 checks total across all suites.

## Done (v0.6.0)

- URI-template resource paths. `addResource()` now accepts `:param`
  segments (e.g. `/sensors/:id`, `/devices/:dev/ch/:ch`). Exact paths keep
  their zero-overhead `strcmp` fast path (Phase 1). Template paths are
  tried in registration order only when no exact match is found (Phase 2),
  so existing code behaves the same. In a handler, `req.pathParam("id")`
  returns the matched segment value as a NUL-terminated string (bounded by
  `PULSECOAP_MAX_PATH_PARAM_LEN`), or `nullptr` if the name is absent.
  Exact paths win over templates regardless of registration order. New
  config knobs: `PULSECOAP_MAX_PATH_PARAMS` (default 4),
  `PULSECOAP_MAX_PATH_PARAM_LEN` (default 16 bytes including NUL). 38 new
  checks in `test/test_path_templates.cpp`; 266 checks total.

## Done (v0.7.0)

- Multiple simultaneous observes per server, and `cancelObserve()` by path.
  `PendingRequest` now stores the resource path so `cancelObserve(server,
  path)` can tell apart two simultaneous subscriptions on the same server.
  `observe("/sensors/temp")` and `observe("/sensors/hum")` on one server
  take separate pending slots with independent callbacks, and cancelling
  one by path leaves the other alone. `cancelObserve()` still returns
  `false` when no matching (server, path) subscription is active. 35 new
  checks in `test/test_multi_observe.cpp`; 301 checks total.

## Done (v0.8.0)

- Two new header-only transport adapters sit alongside the existing
  `PulseCoAPTransportArduinoUDP.h`:
  - `PulseCoAPTransportLwIP.h` uses the bare-metal lwIP 2.x raw UDP API
    (`udp_new` / `udp_bind` / `udp_sendto` / receive callback). A
    `PULSECOAP_LWIP_RX_SLOTS`-slot ring buffer decouples the lwIP callback
    from `poll()` without an RTOS or heap allocation. It is gated on
    `PULSECOAP_TRANSPORT_LWIP` or on `LWIP_RAW` being present in the
    build, and is never compiled into Arduino or POSIX builds.
  - `PulseCoAPTransportPosix.h` is a POSIX/BSD `SOCK_DGRAM` adapter for
    Linux, macOS, and POSIX-compliant RTOS targets (Zephyr, NuttX, RIOT).
    It is non-blocking (`O_NONBLOCK`), sets `SO_REUSEADDR`, and has a
    `localPort()` helper for ephemeral-port tests. It is gated on
    `__unix__` / `__APPLE__` / `_POSIX_VERSION`, and the new
    `test/test_posix_transport.cpp` suite uses it.
  - AVR boards that use Arduino's `EthernetUDP` or `WiFiUDP` were already
    covered by the existing `ArduinoUdpTransport`, which wraps any `UDP&`
    subclass.
  26 new checks in `test/test_posix_transport.cpp` (raw loopback,
  GET/response, Observe over real OS sockets); 327 checks total across all
  suites.

## Done (v0.9.0)

- IPv6 addressing. `Endpoint` (in `PulseCoAPTransport.h`) now carries an
  `ip[4]` IPv4 field, unchanged so existing code compiles without
  modification, plus a `v6[16]` IPv6 field and an `isV6` flag.
  `operator==` compares by family, so an IPv4 endpoint and an IPv6
  endpoint with the same port are never equal. Transport adapters:
  - `PosixUdpTransport` opens a dual-stack `AF_INET6` socket
    (`IPV6_V6ONLY=0`) and falls back to `AF_INET` if the kernel has no
    IPv6. `send()` maps IPv4 targets to `::ffff:a.b.c.d`, and `receive()`
    unmaps incoming IPv4-mapped addresses, so callers always see plain IPv4
    for IPv4 peers and plain IPv6 for IPv6 peers.
  - `LwIpUdpTransport`, when built with `LWIP_IPV6=1`, creates a
    dual-stack PCB with `udp_new_ip_type(IPADDR_TYPE_ANY)` and handles both
    families in the send path (`IP_SET_TYPE_VAL` + `ip_2_ip6()`) and in
    the receive callback (`IP_IS_V6()`). Without `LWIP_IPV6` defined it
    stays IPv4-only.
  - `ArduinoUdpTransport` is unchanged, since most Arduino stacks expose
    only IPv4 UDP. IPv6-capable Arduino targets (ESP32 with lwIP6) can use
    `LwIpUdpTransport` directly.
  7 new checks in `test/test_posix_transport.cpp` (Endpoint struct
  semantics, raw IPv6 loopback, and GET over IPv6; the last two are skipped
  when the host kernel has no IPv6); 334 checks total across all suites.

## Done (v1.2.0)

- Streamed Block2 downloads (issue #10). `Client::getBlockwise()` passes
  each Block2 block to a `BlockHandler` as it arrives (data, byte offset,
  NUM, more flag) instead of reassembling the body in
  `PULSECOAP_BLOCK2_MAX_BODY`, so firmware images and other large bodies
  can be written to flash one block at a time. The next block is requested
  only after the callback returns `true`; `false` stops the transfer. The
  first request negotiates `PULSECOAP_BLOCK_SZX`-sized blocks (RFC 7959
  §2.4). New example: `examples/BlockwiseFirmwareUpdate` (ESP32 OTA). 45
  new checks in `test/test_blockwise.cpp`; 437 checks total across 8
  suites.

## Done (v1.1.0)

- CoAP multicast resource discovery (RFC 7252 §8). `Client::discover()`
  sends a Non-Confirmable GET to `224.0.1.187:5683` (the IANA CoAP
  all-nodes IPv4 multicast address) for `/.well-known/core`. Every
  PulseCoAP server on the LAN that has joined the multicast group replies
  unicast, and each reply fires a `DiscoverHandler` callback once. The
  discover slot stays active for `PULSECOAP_DISCOVER_TIMEOUT_MS` (default
  5 s) and is then freed automatically, so replies that arrive after that
  are dropped. Up to `PULSECOAP_MAX_DISCOVERS` (default 2) discoveries can
  run at once, each with its own token and slot.
  - `Client::discover(onDiscover, ctx, port=5683)` sends to the standard
    all-nodes address. The port can be overridden for test environments.
  - `Client::discover(multicastEp, onDiscover, ctx)` is an overload for a
    custom destination (e.g. `[FF02::FD]:5683` for IPv6, or another port
    in tests).
  - `Client::allNodesEndpoint(port=5683)` is a static helper that returns
    an `Endpoint` for `224.0.1.187`.
  - `PosixUdpTransport::joinMulticastGroup(groupAddr, ifAddr=nullptr)`
    calls `IP_ADD_MEMBERSHIP` so a server socket receives multicast
    datagrams.
  - `PosixUdpTransport::setMulticastOutboundInterface(ifAddr)` calls
    `IP_MULTICAST_IF` to send multicast through a specific interface
    (e.g. `"127.0.0.1"` for integration tests over loopback).
  New test suite `test/test_multicast_discover.cpp` has 11 test cases and
  41 assertions: slot management, expiry, handler dispatch, isolation from
  `pending_`, custom endpoint, and a full loopback-multicast integration
  test (real `IP_ADD_MEMBERSHIP` + `IP_MULTICAST_IF` over `127.0.0.1`).
  375 checks total across 8 suites.

## Done (v1.0.0)

- DTLS / CoAPs (RFC 6347, RFC 7252 §9). `PulseCoAPTransportDTLS.h` adds a
  header-only `DtlsTransport` adapter on top of Arduino `UDP&`. It uses
  pre-shared keys (RFC 4279), not x.509 certificates. The handshake is
  non-blocking: the first `send()` to a new peer allocates a session slot
  and starts the DTLS handshake, then PulseCoAP's CON retransmit engine
  retries after `ACK_TIMEOUT_MS`, driving handshake steps on each
  `receive()` call until the session reaches ESTABLISHED. In server mode
  it enables DTLS cookies (anti-amplification, RFC 6347 §4.2.1) and a
  per-client PSK lookup callback. Handshake timeouts
  (`PULSECOAP_DTLS_HANDSHAKE_TIMEOUT_MS`, default 10 s) reclaim the
  session slot automatically. PulseCoAP's own message and routing code
  stays zero-heap; mbedTLS itself uses ~7–12 KB of heap per active session
  during the handshake and ~3–5 KB at idle. It is gated on
  `PULSECOAP_ENABLE_DTLS=1` and the Arduino framework, and needs the ESP32
  Arduino core's built-in mbedTLS (no custom sdkconfig).
  New config knobs: `PULSECOAP_DTLS_MAX_SESSIONS` (default 4),
  `PULSECOAP_DTLS_MAX_PSK_ENTRIES` (default 8),
  `PULSECOAP_DTLS_IDENTITY_MAX_LEN` (default 32),
  `PULSECOAP_DTLS_PSK_MAX_LEN` (default 32),
  `PULSECOAP_DTLS_HANDSHAKE_TIMEOUT_MS` (default 10000).
  New examples: `examples/DtlsClient/` and `examples/DtlsServer/`.
  334 checks total. Host-side DTLS tests aren't feasible without mbedTLS on
  the host, so the Arduino examples are what exercise the adapter.

## Not yet implemented

Roughly in the order they are likely to be picked up:

- `PulseTrace` integration. `PULSECOAP_ENABLE_TRACE` is reserved, but no
  hook calls exist yet. Deferred; it is not the next priority.
- Arduino Library Manager and PlatformIO registry publication. The repo
  is live at https://github.com/pulsecoreengineering/PulseCoAP; a PR to
  `arduino/library-registry` and `pio pkg publish` are still pending.
