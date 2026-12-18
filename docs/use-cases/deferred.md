# Deferred response

The handler ACKs a CON request straight away and sends the real response later, once the slow work is done (RFC 7252 §5.2.2).

Features covered: `res.deferred`, `req.deferHandle`, `server.respond()`, `client.setTimeoutHandler()`.

---

## The problem

Some handlers can't answer right away:

- an I2C sensor that takes 50–200 ms to settle
- a flash read or database lookup
- waiting for a lock, or for a radio to go idle

If the handler blocks, the CoAP server stalls. No other requests get processed and the `loop()` watchdog can fire. The client also keeps retransmitting the CON packet, because it never saw an ACK.

---

## The solution: deferred response

```
Client                           Server
  │                                │
  │── CON GET /sensors/slow ──────>│
  │<── empty ACK ──────────────────│  handler sets res.deferred = true
  │                                │  (slow work starts in background)
  │                                │  (server.poll() keeps running)
  │                                │
  │   (~2 seconds later)           │
  │<── CON 2.05 Content ───────────│  server.respond() called
  │── ACK ────────────────────────>│
```

The client gets an empty ACK right away, so it stops retransmitting. The real payload arrives in a separate CON message when the work is done.

---

## Full sketch

```cpp
#include <WiFi.h>
#include <WiFiUdp.h>
#include <PulseCoAP.h>
#include <PulseCoAPTransportArduinoUDP.h>

const char* kSsid     = "YOUR_WIFI_SSID";
const char* kPassword = "YOUR_WIFI_PASSWORD";

WiFiUDP                        udp;
pulsecoap::ArduinoUdpTransport transport(udp);
pulsecoap::Server              server(transport);

// ── Deferred request state ────────────────────────────────────────────────
struct PendingWork {
    bool          active     = false;
    pulsecoap::DeferHandle handle    = pulsecoap::kInvalidDeferHandle;
    uint32_t      startedMs  = 0;
    static constexpr uint32_t kWorkDurationMs = 2000;
};
static PendingWork pending;

// ── Handler: defers immediately ───────────────────────────────────────────
void handleSlowSensor(const pulsecoap::Request& req,
                      pulsecoap::Response& res, void*) {
    if (pending.active) {
        // Already busy — reject with 5.03 Service Unavailable
        res.code = pulsecoap::Code::ServiceUnavailable;
        return;
    }

    res.deferred = true;              // sends empty ACK to stop retransmit
    pending.active    = true;
    pending.handle    = req.deferHandle;   // save for later
    pending.startedMs = millis();
}

void setup() {
    Serial.begin(115200);

    WiFi.begin(kSsid, kPassword);
    while (WiFi.status() != WL_CONNECTED) delay(300);
    Serial.printf("IP: %s\n", WiFi.localIP().toString().c_str());

    server.addResource("/sensors/slow", pulsecoap::MethodGet, handleSlowSensor);
    server.begin(5683);
    Serial.println("Test: coap-client -m get coap://<IP>/sensors/slow");
}

void loop() {
    uint32_t now = millis();
    server.poll(now);

    // Check if the slow work has finished
    if (pending.active &&
        (now - pending.startedMs >= PendingWork::kWorkDurationMs)) {

        // Do the actual slow work (here: fake a sensor read)
        float value = 22.5f + (float)(now % 500) / 100.0f;
        char buf[16];
        snprintf(buf, sizeof(buf), "%.2f", value);

        server.respond(pending.handle,
                       pulsecoap::Code::Content,
                       buf,
                       pulsecoap::ContentFormat::TextPlain);

        pending.active = false;
        pending.handle = pulsecoap::kInvalidDeferHandle;
    }
}
```

---

## Key points

### Setting up the defer

In the handler, set `res.deferred = true` and save `req.deferHandle`:

```cpp
void handleSlowSensor(const pulsecoap::Request& req,
                      pulsecoap::Response& res, void*) {
    res.deferred = true;
    pending.handle    = req.deferHandle;
    pending.startedMs = millis();
    pending.active    = true;
}
```

After the handler returns, the server sees `res.deferred` and sends the client an empty ACK immediately. The handler still has to return quickly. Don't block in it.

### Sending the deferred response

When the work is finished, call `server.respond()`:

```cpp
server.respond(pending.handle,
               pulsecoap::Code::Content,
               buf,
               pulsecoap::ContentFormat::TextPlain);
```

- `handle` is the `DeferHandle` saved from `req.deferHandle`. Pass it once: `respond()` invalidates it.
- `code` is any valid response code (`Code::Content`, `Code::Changed`, `Code::InternalServerError` and so on).
- The payload is either a C string or `(uint8_t*, size_t)`, depending on the overload.
- `contentFormat` defaults to `ContentFormat::TextPlain`.

`respond()` returns `false` if the handle is invalid or already consumed.

### Guard against concurrent requests

If a second request arrives while the first is still pending, reject it straight away:

```cpp
if (pending.active) {
    res.code = pulsecoap::Code::ServiceUnavailable;
    return;
}
```

To handle more than one deferred request at a time, keep an array of `PendingWork` structs, up to `PULSECOAP_MAX_DEFERRED` (default 2, raised to 4 below).

### Multiple simultaneous deferred requests

```cpp
#define PULSECOAP_MAX_DEFERRED 4
```

The server has `PULSECOAP_MAX_DEFERRED` deferred slots. Each `DeferHandle` holds one slot until `server.respond()` consumes it. Keep the handles in an array:

```cpp
struct PendingWork {
    bool active = false;
    pulsecoap::DeferHandle handle = pulsecoap::kInvalidDeferHandle;
    uint32_t startedMs = 0;
};
static PendingWork queue[4];
```

---

## Testing

```sh
# From a PC on the same LAN (libcoap):
coap-client -m get coap://192.168.1.42/sensors/slow
# Output appears ~2 seconds after the command — that is the deferred response.
```

After the initial ACK the client just waits. The response comes as a separate CON message, which the server retransmits until the client ACKs it.

---

## DeferHandle validity

```cpp
using DeferHandle = uint8_t;
static constexpr DeferHandle kInvalidDeferHandle = 0xFF;
```

If you aren't sure a slot is still active, compare against `kInvalidDeferHandle` before calling `respond()`:

```cpp
if (pending.handle != pulsecoap::kInvalidDeferHandle) {
    server.respond(pending.handle, pulsecoap::Code::Content, "done");
    pending.handle = pulsecoap::kInvalidDeferHandle;
}
```
