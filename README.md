# PulseCoAP

PulseCoAP is a CoAP (RFC 7252) client and server for embedded devices. It does no dynamic allocation at all, not even a few hidden mallocs. Every buffer is a fixed array sized at compile time, so you know how much RAM it uses before the first byte goes out.

It runs on an Arduino Uno (2 KB RAM), an ESP32 or a Raspberry Pi with the same API. Only the transport header changes.

```sh
# No device required — hit a real CoAP server from your laptop:
git clone https://github.com/pulsecoreengineering/PulseCoAP.git && cd PulseCoAP
g++ -std=c++11 -Isrc examples/PosixClient/PosixClient.cpp src/PulseCoAP*.cpp -o coap_client
./coap_client coap.me /hello
#   code:    2.05
#   payload: world
```

## Boards

| Transport | Targets |
|-----------|---------|
| `PulseCoAPTransportArduinoUDP.h` | ESP32, ESP8266, Arduino Uno/Mega/Nano, Raspberry Pi Pico W |
| `PulseCoAPTransportLwIP.h` | STM32, ESP-IDF, RP2040, any bare-metal lwIP (NO_SYS=1) |
| `PulseCoAPTransportPosix.h` | Linux, macOS, Raspberry Pi, Zephyr, NuttX, RIOT |
| `PulseCoAPTransportDTLS.h` | ESP32 + Arduino with mbedTLS (DTLS 1.2 / CoAPs) |

## Quick start

### Server (ESP32)

```cpp
#include <WiFi.h>
#include <WiFiUDP.h>
#include <PulseCoAP.h>
#include <PulseCoAPTransportArduinoUDP.h>

using namespace pulsecoap;

WiFiUDP             udp;
ArduinoUdpTransport transport(udp);
Server              server(transport);

void handleTemp(const Request&, Response& res, void*) {
    static char buf[12];
    snprintf(buf, sizeof(buf), "%.1f", readTempC());
    res.code = Code::Content;
    res.setPayload(buf);
}

void setup() {
    WiFi.begin("SSID", "pass");
    while (WiFi.status() != WL_CONNECTED) delay(200);

    server.addResource("/temp", MethodGet, handleTemp, nullptr, /*observable=*/true);
    server.begin();
}

void loop() {
    server.poll(millis());
}
```

### Client (ESP32)

```cpp
#include <WiFi.h>
#include <WiFiUDP.h>
#include <PulseCoAP.h>
#include <PulseCoAPTransportArduinoUDP.h>

using namespace pulsecoap;

WiFiUDP             udp;
ArduinoUdpTransport transport(udp);
TransactionPool     txPool;
Client              client(transport, txPool);

Endpoint device;

void onResponse(const ClientResponse& res, void*) {
    Serial.write(res.payload, res.payloadLength);
    Serial.println();
}

void setup() {
    WiFi.begin("SSID", "pass");
    while (WiFi.status() != WL_CONNECTED) delay(200);

    device.ip[0]=192; device.ip[1]=168; device.ip[2]=1; device.ip[3]=42;
    device.port = 5683;

    client.begin();
    client.get(device, "/temp", onResponse);
}

void loop() {
    client.poll(millis());
}
```

### Observe (push notifications)

The server pushes each new value to every subscriber, so the client doesn't have to poll:

```cpp
// Client side — fires on the initial value and every notify() after that
client.observe(device, "/temp", onTemp, &ctx);

// Server side — one call pushes to all subscribers
server.notify("/temp",
              reinterpret_cast<const uint8_t*>(buf), strlen(buf),
              ContentFormat::TextPlain,
              /*confirmable=*/true); // CON mode drops dead subscribers automatically
```

### POSIX (Linux / macOS / Raspberry Pi)

```cpp
#include "PulseCoAP.h"
#include "PulseCoAPTransportPosix.h"
using namespace pulsecoap;

PosixUdpTransport transport;
TransactionPool   txPool;
Client            client(transport, txPool);

client.begin();
client.get(ep, "/sensors/temp", onResponse);
while (true) { client.poll(nowMs()); usleep(1000); }
```

[`examples/`](examples) has a complete project for each board family.

## What's included

The codec implements all of RFC 7252 framing: header, 0–8 byte token, delta and length option encoding (including both extended-byte cases) and the payload marker. Malformed input is rejected, and nothing is silently truncated.

For reliable delivery, the `TransactionPool` retransmits Confirmable messages on the RFC 7252 §4.8 backoff-plus-jitter schedule and calls a timeout handler after `MAX_RETRANSMIT` failures. The jitter is random, so several devices that lose the same packet don't all retry at the same moment.

Observe (RFC 7641) lets clients subscribe to a resource. Register the resource as observable and call `server.notify()` to push to all subscribers. In CON mode, a peer that fails repeatedly is dropped. An RST frame removes the subscriber at once.

Block-wise transfer (RFC 7959) is off by default. Turn it on with `PULSECOAP_ENABLE_BLOCKWISE=1`. Large GET responses are split into blocks automatically, and large PUT/POST uploads are reassembled before your handler runs. Both use fixed buffers, not the heap.

A URI template such as `addResource("/sensors/:id", ...)` matches any single path segment, and `req.pathParam("id")` returns its value. Exact paths still win over templates and cost nothing extra.

The client can hold several Observe subscriptions at once. It tracks each `(server, path)` pair on its own, and `cancelObserve(server, path)` cancels one without touching the others on the same server.

Resource discovery (`/.well-known/core`, RFC 6690) is registered automatically at `begin()`. It returns CoRE Link Format, with `;obs` on observable resources and `;rt="..."` if you set a resource type.

Deferred responses (RFC 7252 §5.2.2) are for handlers that have to wait on I2C, a slow sensor and so on. Set `res.deferred = true`, save the handle and send the response later with `server.respond()`. An empty ACK goes out straight away so the client stops retransmitting.

For multicast discovery (RFC 7252 §8), `client.discover()` sends a NON GET to `224.0.1.187:5683`. Every PulseCoAP server on the LAN answers by unicast, and each answer fires your `DiscoverHandler`. Discovery slots expire after `PULSECOAP_DISCOVER_TIMEOUT_MS`.

DTLS 1.2 / CoAPs (RFC 6347) uses pre-shared keys, a non-blocking handshake and server-side DTLS cookies. It is built on the mbedTLS that ships with the ESP32 Arduino core, so you need no extra libraries or sdkconfig changes. Enable it with `PULSECOAP_ENABLE_DTLS=1`. mbedTLS keeps its own session state on the heap. PulseCoAP can't change that.

For IPv6, `Endpoint` has both `ip[4]` and `v6[16]`, plus an `isV6` flag. Code that only uses `ep.ip[]` still compiles and works.

## Configuration

Buffer sizes and timing constants live in [`src/PulseCoAPConfig.h`](src/PulseCoAPConfig.h). Override any of them with a `#define` before your first `#include`:

```cpp
#define PULSECOAP_MAX_MSG_SIZE       512  // default 256
#define PULSECOAP_MAX_RESOURCES       16  // default 8
#define PULSECOAP_ENABLE_BLOCKWISE     1  // default off
#define PULSECOAP_ROLE_CLIENT_ONLY       // drop server code entirely
#include <PulseCoAP.h>
```

On an Uno or Mega, shrink the defaults or you'll run out of RAM:

```cpp
#define PULSECOAP_MAX_MSG_SIZE      128
#define PULSECOAP_MAX_RESOURCES       4
#define PULSECOAP_MAX_OBSERVERS       4
#define PULSECOAP_MAX_TRANSACTIONS    2
#include <PulseCoAP.h>
```

[`src/PulseCoAPConfig.h`](src/PulseCoAPConfig.h) documents each constant with its default and what it controls. [`API.md`](API.md) has the full list.

## Testing

The tests don't need an Arduino toolchain. Every suite builds and runs with a host `g++` or `clang++`:

```sh
PULSECOAP_SRC=src bash test/run_tests.sh
```

There are 437 checks in 8 suites. DTLS isn't tested on the host because mbedTLS isn't available there. The Arduino examples cover it:

| Suite | Checks | What it covers |
|-------|--------|----------------|
| `test_message_codec` | 46 | RFC 7252 encode/decode, malformed-input rejection |
| `test_transaction_pool` | 28 | Backoff, jitter, wraparound-safe timing |
| `test_client_server_integration` | 125 | GET, PUT, Observe, deferred responses, RST handling |
| `test_blockwise` | 74 | Block1 upload, Block2 fragmentation + reassembly, streamed Block2 (`getBlockwise`) |
| `test_path_templates` | 38 | URI template matching, exact-path priority |
| `test_multi_observe` | 35 | Multiple simultaneous observes, independent cancel |
| `test_posix_transport` | 50* | Real OS loopback sockets, GET, Observe, IPv6 |
| `test_multicast_discover` | 41† | Slot management, expiry, handler dispatch, loopback |

\*The IPv6 tests are skipped if the host kernel has no IPv6.  
†The multicast loopback test is skipped if `IP_ADD_MEMBERSHIP` is unavailable.

## Gateway

To reach CoAP devices from a web app or dashboard, use
[PulseCoAPGateway](https://github.com/pulsecoreengineering/PulseCoAPGateway).
It's a separate POSIX-only library that proxies HTTP/1.1 to CoAP and streams
device notifications as Server-Sent Events. Its only dependency is PulseCoAP.

## API reference

[`API.md`](API.md) documents the classes, methods, enums, structs and config macros, with examples for each board family.

## License

MIT. See [LICENSE](LICENSE).
