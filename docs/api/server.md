# Server API

```cpp
#include <PulseCoAP.h>
using namespace pulsecoap;
```

## Callback types

```cpp
using ResourceHandler = void (*)(const Request& req, Response& res, void* userContext);
```

Called when a request matches a registered resource. Set fields on `res` to build the reply. `userContext` is the pointer you passed to `addResource()`.

---

## Server class

### Constructor

```cpp
explicit Server(Transport& transport);
```

Pass a concrete transport such as `ArduinoUdpTransport` or `PosixUdpTransport`. The transport must outlive the `Server`.

---

### begin()

```cpp
bool begin(uint16_t localPort = 5683);
```

Binds the transport to `localPort` and auto-registers `/.well-known/core` (RFC 6690). Returns `false` if the port cannot be bound.

Call it once in `setup()`, after all `addResource()` calls.

---

### addResource()

```cpp
bool addResource(const char* path,
                 uint8_t methods,
                 ResourceHandler handler,
                 void* userContext = nullptr,
                 bool observable   = false);
```

Registers a resource. Returns `false` when the resource table is full (`PULSECOAP_MAX_RESOURCES`).

Parameters:

| Parameter | Description |
|---|---|
| `path` | URI path starting with `/`. It is not copied, so it must stay valid for the life of the `Server`: pass a string literal or a static buffer. Supports URI templates: a `:name` segment matches any single path segment (e.g. `/sensors/:id`). |
| `methods` | Bitmask of accepted methods: `MethodGet`, `MethodPost`, `MethodPut`, `MethodDelete` (combine with `|`). Requests with a method not in the mask receive 4.05 Method Not Allowed. |
| `handler` | Called synchronously inside `poll()` when a matching request arrives. |
| `userContext` | Passed through to `handler` unchanged. May be `nullptr`. |
| `observable` | Set `true` to let clients register Observe subscriptions. Without it, `notify()` on this path does nothing. |

Add all resources before you call `begin()`. When an exact path and a URI template could both match, the exact path wins. `path` is stored by pointer and not copied, so passing a stack-allocated buffer is a bug.

---

### setResourceType()

```cpp
bool setResourceType(const char* path, const char* rt);
```

Attaches a CoRE Link Format `rt=` (resource-type) attribute to a resource you already registered. It is stored by pointer, so the caller keeps `rt` alive.

Returns `false` if `path` is not found. Call after `addResource()`, before the first `poll()`.

The `rt=` value shows up in the `/.well-known/core` response:

```
</sensors/temp>;obs;rt="temperature"
```

---

### poll()

```cpp
void poll(uint32_t nowMs);
```

The main scheduler tick. Call it on every `loop()` iteration.

Each tick does three things:
1. Calls `transport.receive()`, processes any waiting request, dispatches it to the matching handler and sends the piggybacked response (or an empty ACK if the response is deferred).
2. Drives retransmission of any in-flight separate-response CON messages.
3. Checks for RST messages that mean an Observe observer is gone, and removes that subscriber.

Pass `millis()` on Arduino or another monotonic millisecond counter. The counter may roll over; PulseCoAP compares times by subtraction, so that is safe.

---

### notify()

```cpp
bool notify(const char* path,
            const uint8_t* payload, size_t payloadLength,
            ContentFormat contentFormat = ContentFormat::TextPlain,
            bool confirmable = false);
```

Pushes `payload` to every client currently observing `path`.

Returns `false` if the resource is not registered or not marked `observable`. If the resource has zero observers it does nothing and returns `true`, since that is not an error.

`confirmable` picks the notification type:
- `false` (default) sends a NON notification. It is fire-and-forget and never retransmitted.
- `true` sends a CON notification, retransmitted through the transaction pool. A peer that never ACKs after `PULSECOAP_MAX_RETRANSMIT` retries is quietly removed from the observer list. Send a CON notification every so often to find and clear stale registrations (RFC 7641 §4.5).

There is an overload for plain text:

```cpp
bool notify(const char* path, const char* text,
            ContentFormat contentFormat = ContentFormat::TextPlain,
            bool confirmable = false);
```

---

### respond()

```cpp
bool respond(DeferHandle handle, Code code,
             const uint8_t* payload, size_t payloadLength,
             ContentFormat contentFormat = ContentFormat::TextPlain);

// Convenience overload for plain text:
bool respond(DeferHandle handle, Code code, const char* text,
             ContentFormat contentFormat = ContentFormat::TextPlain);
```

Sends the deferred response for a handler that set `res.deferred = true`. Get `handle` from `req.deferHandle` inside the handler.

Returns `false` if `handle` is invalid or was already used.

The response type (CON or NON) matches the original request. A CON request gets a CON separate response, retransmitted until ACK'd.

---

### observerCount()

```cpp
uint8_t observerCount() const;
```

Returns the number of active Observe subscriptions across all resources. Use it for diagnostics or to decide between CON and NON notifications.

---

## Request

Passed to a `ResourceHandler` by const reference. Don't keep a pointer to it; it is only valid during the handler call.

```cpp
struct Request {
    Code method;              // MethodGet, MethodPut, MethodPost, MethodDelete
    const Message* message;   // Full decoded request — read extra options here
    Endpoint remote;          // Who sent the request
    DeferHandle deferHandle;  // Store and pass to server.respond() if deferred
    // ...
};
```

### `req.pathParam(name)`

```cpp
const char* pathParam(const char* name) const;
```

Returns the matched value for a URI template parameter, or `nullptr` if `name` is not in the template.

```cpp
// Resource registered as "/sensors/:id", request path "/sensors/42":
const char* id = req.pathParam("id");  // "42"
```

### `req.payload()` / `req.payloadLength()`

```cpp
const uint8_t* payload()       const;
size_t         payloadLength() const;
```

Return the request payload. With block-wise transfer on, for the final block of a Block1 upload, they return the whole reassembled body. For a plain request they return `message->payload()` / `message->payloadLength()`.

---

## Response

The `ResourceHandler` fills this in. The server reads it after the handler returns and sends the reply.

```cpp
struct Response {
    Code          code          = Code::Content;
    ContentFormat contentFormat = ContentFormat::TextPlain;
    const uint8_t* payload      = nullptr;
    size_t         payloadLength = 0;
    bool           deferred      = false;
};
```

### `res.setPayload()`

```cpp
void setPayload(const uint8_t* data, size_t length);
void setPayload(const char* text);     // convenience: sets length via strlen()
```

### `res.deferred`

Set it to `true` to send a deferred (separate) response. The server sends an empty ACK at once so the client stops retransmitting. Save `req.deferHandle` and call `server.respond(handle, ...)` later.

```cpp
void handleSlowSensor(const Request& req, Response& res, void*) {
    res.deferred = true;
    pending.handle    = req.deferHandle;
    pending.startedMs = millis();
}

// Later in loop():
if (pending.active && millis() - pending.startedMs >= 2000) {
    server.respond(pending.handle, Code::Content, "22.5");
    pending.active = false;
}
```

---

## MethodMask

```cpp
enum MethodMask : uint8_t {
    MethodGet    = 1 << 0,
    MethodPost   = 1 << 1,
    MethodPut    = 1 << 2,
    MethodDelete = 1 << 3,
};
```

Combine values with `|` to accept more than one method:

```cpp
server.addResource("/sensors/led",
                   pulsecoap::MethodGet | pulsecoap::MethodPut,
                   handleLed);
```

---

## DeferHandle

```cpp
using DeferHandle = uint8_t;
static constexpr DeferHandle kInvalidDeferHandle = 0xFF;
```

An opaque handle for a deferred request slot. Store `req.deferHandle` inside the handler and pass it to `server.respond()` when the work is done. A handle stops being valid once `server.respond()` has used it. Compare with `kInvalidDeferHandle` to spot an uninitialized handle.
