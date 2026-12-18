# Concepts

## What is CoAP?

CoAP (Constrained Application Protocol, RFC 7252) is a small request/response protocol for constrained devices and networks. It runs over UDP, so there is no connection setup: a device sends a request in one datagram and gets the response in another.

The model is REST-like. Every resource on a device has a path (`/sensors/temp`, `/actuators/led`). Clients send requests with method codes (GET, PUT, POST, DELETE) and servers answer with response codes (2.05 Content, 4.04 Not Found and so on). If you know HTTP you already know the shape of it, but a complete request and response can fit in under 30 bytes.

```
HTTP (TCP, heavyweight)           CoAP (UDP, lightweight)
───────────────────────────       ─────────────────────────────────
GET /temp HTTP/1.1                0x40 0x01 0x00 0x01 0xB4 "temp"
Host: 192.168.1.42                  ↑     ↑    ↑    ↑    ↑
Content-Type: text/plain            |     |  msg-id token path
Accept: */*                        CON   GET
...20+ more header lines...
                                  ~10 bytes total
```

## Message types

Every CoAP message has one of four types:

| Type | Abbreviation | Meaning |
|---|---|---|
| Confirmable | CON | Reliable. The sender retransmits until it receives an ACK |
| Non-confirmable | NON | Fire-and-forget, no ACK required |
| Acknowledgement | ACK | Confirms receipt of a CON message |
| Reset | RST | Signals that a CON message could not be processed |

PulseCoAP sends client requests as CON, so they are retransmitted automatically, and server Observe notifications as NON. The notification type can be changed per call; see `notify()`.

## Reliability layer

CoAP's reliability comes from CON messages. When a client sends a CON GET, it starts a retransmission timer. If no ACK arrives within `PULSECOAP_ACK_TIMEOUT_MS` (default 2 s), the message is retransmitted. After `PULSECOAP_MAX_RETRANSMIT` retries (default 4) the request is dropped and the timeout handler fires.

PulseCoAP tracks every in-flight CON message in a `TransactionPool`. You create one shared pool and pass it to the `Client`:

```cpp
pulsecoap::TransactionPool transactions;
pulsecoap::Client client(transport, transactions);
```

Sharing the pool lets concurrent requests reuse the same retransmission slots.

## Piggybacked vs. separate responses

A server normally answers a CON request straight away in the ACK itself. This is a piggybacked response: the ACK and the response code travel in one packet. PulseCoAP does this by default.

When the handler needs more time (a slow sensor read, waiting on a mutex), it sets `res.deferred = true`. The server sends an empty ACK at once so the client stops retransmitting, and later sends the real response as a separate CON message through `server.respond(handle, ...)`. The client gets the data either way.

## Observe (RFC 7641)

Observe turns a resource into a subscription. The client sends a GET with the Observe option set to 0 (register). The server records the subscriber, replies with the current value, and sends a new notification each time the value changes. This continues until the client sends a GET with Observe=1 (deregister) or goes silent, which the server detects through an RST or a failed CON notification.

```
Client (ESP32 #2)                 Server (ESP32 #1)
─────────────────                 ─────────────────
GET /sensors/temp Obs=0 ──────→   registers observer, replies with 24.1
                         ←──────  24.1  (initial value)
                         ←──────  24.3  (server called notify())
                         ←──────  24.5
GET /sensors/temp Obs=1 ──────→   deregisters observer
```

In PulseCoAP the server calls `addResource(..., /*observable=*/true)` and then `server.notify(path, payload, len)` to push. The client registers with `client.observe(server, path, callback)` and deregisters with `client.cancelObserve(server, path)`.

## Resource paths and URI templates

Resource paths follow URI path conventions. PulseCoAP supports two forms.

Exact paths are registered and matched verbatim:
```cpp
server.addResource("/sensors/temp", MethodGet, handleTemp);
```

In a URI template, a `:name` segment matches any single path segment:
```cpp
server.addResource("/sensors/:id", MethodGet, handleSensor);
// Matches /sensors/0, /sensors/temp, /sensors/humidity, ...
// Inside the handler: req.pathParam("id") returns the matched segment.
```

When both could match, the exact path wins.

## Resource discovery (RFC 6690)

A CoAP server describes itself at `/.well-known/core`, which returns a CoRE Link Format string listing every registered resource:

```
</sensors/temp>;obs;rt="temperature",</sensors/humidity>;obs;rt="humidity"
```

PulseCoAP registers `/.well-known/core` automatically in `server.begin()`. On the client, `client.discover()` sends a multicast GET to the IANA CoAP all-nodes address (`224.0.1.187:5683`), and each PulseCoAP server on the LAN replies unicast with its resource list.

## Transport seam

PulseCoAP never calls a socket API directly. All network I/O goes through a `Transport` interface with three methods:

```cpp
bool begin(uint16_t localPort);
bool send(const Endpoint& to, const uint8_t* data, size_t length);
size_t receive(uint8_t* buffer, size_t capacity, Endpoint& from);
```

That is why the same protocol code runs on Arduino WiFiUDP, lwIP raw sockets, POSIX UDP and DTLS with no changes to `Server` or `Client`. [Transports & platforms](transports.md) lists the adapters PulseCoAP ships.

## Glossary

| Term | Meaning |
|---|---|
| CON | Confirmable message, retransmitted until ACK'd |
| NON | Non-confirmable message, fire-and-forget |
| Token | A 1–8 byte identifier that matches a response to its request |
| Endpoint | The remote address, `{ ip[4], port }` or `{ v6[16], port }` |
| Observe | RFC 7641 subscription. The server pushes updates and the client doesn't poll |
| Deferred response | The server ACKs a CON request at once and sends the real response later |
| CoRE Link Format | RFC 6690 text format that describes resource paths and attributes |
| Block-wise | RFC 7959. Splits large payloads across several messages |
| DTLS | RFC 6347 datagram TLS. CoAP over DTLS is called CoAPs (coaps://) |
| TransactionPool | PulseCoAP's fixed-size pool that tracks in-flight CON messages and drives retransmission |
