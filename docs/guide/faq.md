# FAQ

---

### Why CoAP instead of MQTT or HTTP?

CoAP was designed for constrained devices and lossy networks:

- It runs over UDP. There is no persistent TCP connection, no three-way handshake and no flow control overhead. One request fits in one UDP datagram, typically 60–120 bytes.
- Request/response and pub/sub live in one protocol: GET, PUT, POST and DELETE for REST, and Observe for push. MQTT needs a separate broker, and HTTP has no native push.
- Reliability is part of the protocol. CON/ACK retransmission happens below the application, so your code doesn't implement it.
- It suits embedded targets. Payloads fit in SRAM, and the stack runs in a tight `loop()`.

Use MQTT when you already run a broker and need fan-out to many subscribers. Use HTTP when you talk to web services that only speak HTTP. Use CoAP when the device itself is the server and you want minimal overhead.

---

### Does PulseCoAP allocate heap memory?

No. PulseCoAP does no dynamic allocation (`malloc`/`new`). Every buffer (message, option list, observer table, transaction pool, deferred slots) lives in stack or `static` storage, sized at compile time by the `PULSECOAP_*` macros.

That is deliberate. Heap fragmentation on a microcontroller can cause crashes that show up hours into a run and are hard to reproduce. With compile-time sizing, memory use is predictable.

---

### How many resources can I register?

The default is `PULSECOAP_MAX_RESOURCES = 8`. Raise it if you need more:

```cpp
#define PULSECOAP_MAX_RESOURCES 16
#include <PulseCoAP.h>
```

Each resource entry is a small struct (pointer to path, pointer to handler, bitmask), about 20 bytes per slot on a 32-bit platform.

---

### How many observers can one resource have?

`PULSECOAP_MAX_OBSERVERS` (default 8) is shared by all resources combined. If you need 4 clients observing `/temp` and 4 observing `/humidity`, set it to 8 or higher.

---

### My CON request is timing out. What should I check?

1. A firewall or NAT may be blocking or translating UDP 5683.
2. The server and client must use the same port.
3. `poll()` has to run often. Call `server.poll()` and `client.poll()` on every `loop()` iteration. If `loop()` blocks for longer than `PULSECOAP_ACK_TIMEOUT_MS` (default 2 000 ms), retransmissions are delayed.
4. You may be out of transaction slots. When `PULSECOAP_MAX_TRANSACTIONS` is exhausted, `client.get()` returns `false`, so check the return value.
5. WiFi may have dropped. Check `WiFi.status()` before sending.

---

### Can I run server and client on the same device?

Yes. Use two separate UDP objects on different ports:

```cpp
WiFiUDP serverUdp;   // binds to 5683
WiFiUDP clientUdp;   // binds to 5684 (ephemeral)

pulsecoap::ArduinoUdpTransport serverTransport(serverUdp);
pulsecoap::ArduinoUdpTransport clientTransport(clientUdp);

pulsecoap::Server server(serverTransport);
pulsecoap::TransactionPool txPool;
pulsecoap::Client client(clientTransport, txPool);
```

Set `loopbackEp` to the device's own WiFi IP, not `127.0.0.1`, because the Arduino UDP stack usually doesn't loop back on localhost. The [Observe](/use-cases/observe.md) and [URI templates](/use-cases/uri-templates.md) examples do this.

---

### What happens when `PULSECOAP_MAX_TRANSACTIONS` is full?

`client.get()`, `client.put()`, `client.post()`, `client.del()` and `client.observe()` return `false` and send nothing. Slots free up as CON messages are ACK'd or time out, so don't put more than `PULSECOAP_MAX_TRANSACTIONS` CON requests in flight at once.

---

### Can I send a JSON payload?

Yes. Set `contentFormat` and build the payload string:

```cpp
res.contentFormat = pulsecoap::ContentFormat::Json;
res.setPayload("{\"temp\":24.5,\"unit\":\"C\"}");
```

For PUT/POST with JSON, read `req.payload()` and parse it yourself or with a library such as ArduinoJson.

---

### How do I send CBOR?

```cpp
res.contentFormat = pulsecoap::ContentFormat::Cbor;
// Build the CBOR bytes in a buffer, then:
res.setPayload(cborBuf, cborLen);
```

PulseCoAP doesn't care about the encoding. It sends whatever bytes you put in the payload.

---

### My observer keeps receiving old values after I reconnect. Why?

The server tracks observers by `(IP, port, token)`. If the client restarts on a new ephemeral port, the old subscription goes stale. The stale entry is removed automatically in two cases:

- The server sends a CON notification and the client never ACKs it. The entry is removed after `PULSECOAP_MAX_RETRANSMIT` retries.
- The client answers a notification it doesn't recognize with a RST.

To trigger this cleanup, send a CON notification every so often instead of always sending NON:

```cpp
static uint32_t lastCon = 0;
bool confirmable = (millis() - lastCon >= 60000);
if (confirmable) lastCon = millis();
server.notify("/temp", buf, len, ContentFormat::TextPlain, confirmable);
```

---

### Is block-wise transfer (RFC 7959) supported?

Yes, as an opt-in module:

```cpp
#define PULSECOAP_ENABLE_BLOCKWISE 1
#include <PulseCoAP.h>
```

With block-wise enabled, payloads can be larger than one datagram (`PULSECOAP_MAX_MSG_SIZE`). `Request::payload()` / `payloadLength()` return the fully reassembled body on the final block, so handlers don't need to change.

The block-wise tuning macros are in [Configuration](/guide/configuration.md).

---

### Is DTLS (encrypted CoAP) supported?

Yes, as an opt-in module using mbedTLS PSK:

```cpp
#define PULSECOAP_ENABLE_DTLS 1
#include <PulseCoAP.h>
```

Setup is covered in [Transports & platforms](/guide/transports.md#dtlstransport). Only PSK mode is supported; certificate-based PKI is out of scope.

---

### How do I port PulseCoAP to a new platform?

Implement the three-method `Transport` interface:

```cpp
class MyTransport : public pulsecoap::Transport {
public:
    bool   begin(uint16_t localPort) override;
    bool   send(const pulsecoap::Endpoint& to,
                const uint8_t* data, size_t length) override;
    size_t receive(uint8_t* buffer, size_t capacity,
                   pulsecoap::Endpoint& from) override;
};
```

`receive()` must not block. It returns 0 immediately when the queue is empty. Details are in [Transports & platforms](/guide/transports.md#writing-a-custom-transport).

---

### What C++ standard does PulseCoAP require?

C++11 or later. All three toolchains it targets (GCC for AVR/ARM/RISC-V, Xtensa GCC for ESP32/ESP8266, Clang for macOS/Linux) support C++11 with `-std=c++11`.

---

### Can I use PulseCoAP without Arduino?

Yes. The core library (`PulseCoAPMessage`, `PulseCoAPTransaction`, `PulseCoAPServer`, `PulseCoAPClient`) has no Arduino dependencies. On Linux/macOS, use `PosixUdpTransport`:

```sh
g++ -std=c++11 -Isrc \
    your_app.cpp \
    src/PulseCoAPMessage.cpp src/PulseCoAPTransaction.cpp \
    src/PulseCoAPServer.cpp  src/PulseCoAPClient.cpp \
    -o my_app
```

See [Transports & platforms](/guide/transports.md#posixudptransport).
