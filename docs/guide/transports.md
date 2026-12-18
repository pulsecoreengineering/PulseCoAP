# Transports & platforms

PulseCoAP never calls a socket API directly. All network I/O goes through the `Transport` abstract class:

```cpp
class Transport {
public:
    virtual bool   begin(uint16_t localPort) = 0;
    virtual bool   send(const Endpoint& to, const uint8_t* data, size_t length) = 0;
    virtual size_t receive(uint8_t* buffer, size_t capacity, Endpoint& from) = 0;
};
```

Because of this, the same `Server` and `Client` code runs on every supported platform and in tests without changes.

---

## ArduinoUdpTransport

Defined in `PulseCoAPTransportArduinoUDP.h`. It works on ESP32, ESP8266, Arduino Uno/Mega with an Ethernet shield, Arduino Nano 33, RP2040 (WiFi) and any Arduino with a `UDP`-derived class.

It is only compiled under the Arduino framework (`#ifdef ARDUINO`). It wraps a `UDP&` instance that you own. PulseCoAP never constructs the UDP object itself, so you choose the stack.

```cpp
#include <WiFi.h>
#include <WiFiUdp.h>
#include <PulseCoAP.h>

WiFiUDP udp;
pulsecoap::ArduinoUdpTransport transport(udp);
pulsecoap::Server server(transport);
// or
pulsecoap::TransactionPool txPool;
pulsecoap::Client client(transport, txPool);
```

To use `EthernetUDP` instead:

```cpp
#include <Ethernet.h>
EthernetUDP udp;
pulsecoap::ArduinoUdpTransport transport(udp);
```

The Arduino `UDP` base class is IPv4 only for now. For IPv6, use the POSIX or lwIP transport.

---

## PosixUdpTransport

Defined in `PulseCoAPTransportPosix.h`. It works on Linux, macOS, Raspberry Pi and POSIX-compliant RTOSes (Zephyr with the POSIX API, NuttX, RIOT).

It opens one non-blocking dual-stack UDP socket (`AF_INET6` with `IPV6_V6ONLY=0`) that handles both IPv4 and IPv6. On kernels without IPv6 it falls back to `AF_INET`.

```cpp
#include "PulseCoAPTransportPosix.h"
using namespace pulsecoap;

PosixUdpTransport transport;
Server server(transport);

// In setup:
if (!server.begin(5683)) {
    fprintf(stderr, "failed to bind port 5683\n");
    return 1;
}

// In loop:
while (true) {
    server.poll(nowMs());
    usleep(1000);
}
```

For multicast, which `Client::discover()` needs, call `joinMulticastGroup()` after `begin()`:

```cpp
transport.joinMulticastGroup("224.0.1.187");  // IANA CoAP all-nodes address
```

To build from the PulseCoAP repo root (no extra flags needed):

```sh
g++ -std=c++11 -Isrc \
    your_app.cpp \
    src/PulseCoAPMessage.cpp src/PulseCoAPTransaction.cpp \
    src/PulseCoAPServer.cpp  src/PulseCoAPClient.cpp \
    -o my_app
```

---

## LwIpUdpTransport

Defined in `PulseCoAPTransportLwIP.h`. It works on bare-metal lwIP 2.x targets: STM32 with CubeMX, native ESP-IDF, RP2040 with the SDK's lwIP, or a custom RTOS.

It is picked up automatically when `LWIP_RAW` is defined in the lwIP include path. You can also turn it on explicitly with `-DPULSECOAP_TRANSPORT_LWIP=1`.

```cpp
#include "PulseCoAPTransportLwIP.h"
using namespace pulsecoap;

LwIpUdpTransport transport;
Server server(transport);
```

The adapter assumes cooperative single-threaded operation (`NO_SYS=1`), or an RTOS where lwIP and the application share one task. Call `sys_check_timeouts()` before `server.poll()` / `client.poll()`.

Incoming datagrams go into a fixed ring of `PULSECOAP_LWIP_RX_SLOTS` slots (default 4). If a burst fills the ring before `poll()` drains it, the oldest datagram is dropped without warning, and CoAP's retransmission layer recovers from that.

```cpp
// Raise the ring size if your loop can run slow:
#define PULSECOAP_LWIP_RX_SLOTS 8
#include "PulseCoAPTransportLwIP.h"
```

When lwIP is built with `LWIP_IPV6=1`, `LwIpUdpTransport` creates a dual-stack PCB and demaps incoming IPv4-mapped addresses, the same as the POSIX adapter.

---

## DtlsTransport

Defined in `PulseCoAPTransportDTLS.h`. It works on ESP32 Arduino, which ships mbedTLS, and on any platform with mbedTLS 2.x/3.x. It needs `#define PULSECOAP_ENABLE_DTLS 1` before `#include <PulseCoAP.h>`.

It wraps mbedTLS DTLS 1.2 (RFC 6347). PulseCoAP's own CoAP code still uses no heap, but the mbedTLS handshake allocates internally (ESP32 Arduino uses `CONFIG_MBEDTLS_DYNAMIC_BUFFER=y`).

Only PSK (pre-shared key) is supported. The current version doesn't do certificates (PKI).

```cpp
#define PULSECOAP_ENABLE_DTLS 1
#include <PulseCoAP.h>

// Both sides use the same PSK: identity (ASCII) + secret (raw bytes)
const uint8_t psk[] = {0x01, 0x02, 0x03, 0x04, 0x05, 0x06, 0x07, 0x08,
                        0x09, 0x0A, 0x0B, 0x0C, 0x0D, 0x0E, 0x0F, 0x10};

// ── Server sketch ────────────────────────────────────────────────────────────
WiFiUDP udp;
pulsecoap::DtlsTransport transport(udp, /*server=*/true);
pulsecoap::Server server(transport);

void setup() {
    // ... connect WiFi ...
    transport.addPsk("sensor-node-01", psk, sizeof(psk));  // before begin()
    server.begin(5684);  // standard CoAPs port
}

// ── Client sketch (another device) ───────────────────────────────────────────
WiFiUDP clientUdp;
pulsecoap::DtlsTransport clientTransport(clientUdp);  // client mode is the default
pulsecoap::TransactionPool txPool;
pulsecoap::Client client(clientTransport, txPool);

void setup() {
    // ... connect WiFi ...
    clientTransport.addPsk("sensor-node-01", psk, sizeof(psk));  // must match the server
    client.begin();
}
```

The first request to a new server starts a DTLS handshake, and its response only arrives once the handshake finishes, usually a few hundred milliseconds on a LAN. Later requests to the same server reuse the session.

The DTLS macros (`PULSECOAP_DTLS_MAX_SESSIONS`, `PULSECOAP_DTLS_HANDSHAKE_TIMEOUT_MS` and others) are in [Configuration](configuration.md).

---

## Writing a custom transport

Implement the three-method `Transport` interface:

```cpp
#include "PulseCoAPTransport.h"

class MyTransport : public pulsecoap::Transport {
public:
    bool begin(uint16_t localPort) override {
        // Bind your UDP socket to localPort.
        return true;
    }

    bool send(const pulsecoap::Endpoint& to, const uint8_t* data, size_t length) override {
        // Send length bytes to to.ip / to.port.
        // Return false only on a hard send failure; CoAP handles loss.
        return true;
    }

    size_t receive(uint8_t* buffer, size_t capacity, pulsecoap::Endpoint& from) override {
        // Non-blocking: if a datagram is waiting, copy up to `capacity` bytes
        // into buffer, fill `from`, return the datagram size.
        // Return 0 if nothing is waiting.
        return 0;
    }
};
```

A transport has to follow these rules:
- `receive()` must not block. Return 0 at once when nothing is queued.
- `send()` is fire-and-forget at the transport level. CoAP's `TransactionPool` handles loss through retransmission.
- `begin()` is called once. `receive()` and `send()` may be called several times per `poll()` tick.
- Thread safety is up to you. If several tasks share a transport, guard it with a mutex.

---

## Platform summary

| Platform | Transport | IPv6 | Multicast | DTLS |
|---|---|---|---|---|
| Arduino / ESP32 WiFiUDP | `ArduinoUdpTransport` | No | WiFiUDP-dependent | Yes (DtlsTransport) |
| Arduino + EthernetUDP | `ArduinoUdpTransport` | No | No | No |
| Linux / macOS / Raspberry Pi | `PosixUdpTransport` | Yes | Yes | No |
| Bare-metal lwIP | `LwIpUdpTransport` | Yes (LWIP_IPV6=1) | No | No |
| ESP-IDF native | `LwIpUdpTransport` | Yes | No | No |
| Zephyr / NuttX (POSIX API) | `PosixUdpTransport` | Yes | Yes | No |
| Custom / test double | Implement `Transport` | Depends | Depends | Depends |
