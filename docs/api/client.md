# Client API

```cpp
#include <PulseCoAP.h>
using namespace pulsecoap;
```

## Callback types

```cpp
// Fires once for get/put/post/del; fires once per notification for observe().
using ResponseHandler = void (*)(const ClientResponse& res, void* userContext);

// Fires when a Confirmable request exhausts PULSECOAP_MAX_RETRANSMIT retries.
using TimeoutHandler = void (*)(void* userContext);

// Fires once per responding server during a discover() collection window.
using DiscoverHandler = void (*)(const Endpoint& server,
                                  const uint8_t* linkFormat, size_t length,
                                  void* userContext);
```

---

## ClientResponse

```cpp
struct ClientResponse {
    Code          code;
    const uint8_t* payload;
    size_t         payloadLength;
    ContentFormat  contentFormat;
};
```

Passed to `ResponseHandler` by const reference. It is only valid during the callback, so copy `payload` if you need it afterwards.

---

## TransactionPool

```cpp
class TransactionPool { /* ... */ };
```

Tracks in-flight Confirmable messages and drives retransmission. Create one shared pool and pass it to `Client`. On ESP32 with separate server and client stacks, each `Client` can either share a pool or have its own.

```cpp
pulsecoap::TransactionPool txPool;
pulsecoap::Client client(transport, txPool);
```

The pool has `PULSECOAP_MAX_TRANSACTIONS` slots (default 4). Each in-flight CON request or CON notify holds one slot until it is ACK'd or times out.

---

## Client class

### Constructor

```cpp
Client(Transport& transport, TransactionPool& transactions);
```

Both `transport` and `transactions` must outlive the `Client`.

---

### begin()

```cpp
bool begin(uint16_t localPort = 0);
```

Binds the transport to `localPort`. Pass `0` to let the OS choose an ephemeral port. Call it once in `setup()`.

---

### get()

```cpp
bool get(const Endpoint& server, const char* path,
         ResponseHandler onResponse,
         void* userContext = nullptr,
         bool confirmable  = true);
```

Sends a GET request. `onResponse` fires once when the response arrives.

Returns `false` if no pending slot is free (`PULSECOAP_MAX_TRANSACTIONS`).

With `PULSECOAP_ENABLE_BLOCKWISE=1`, a Block2 response is reassembled in a `PULSECOAP_BLOCK2_MAX_BODY` buffer before `onResponse` fires. Use `getBlockwise()` for bodies bigger than that.

---

### getBlockwise()

Requires `PULSECOAP_ENABLE_BLOCKWISE=1`.

```cpp
struct ClientBlock {
    Code           code;          // always 2.xx
    uint32_t       num;           // Block2 NUM: 0, 1, 2, ...
    uint32_t       offset;        // byte offset of `data` within the full body
    const uint8_t* data;          // valid only during the callback
    size_t         length;
    bool           more;          // false on the last block
    ContentFormat  contentFormat;
};

using BlockHandler = bool (*)(const ClientBlock& block, void* userContext);

bool getBlockwise(const Endpoint& server, const char* path,
                  BlockHandler onBlock, ResponseHandler onComplete,
                  void* userContext = nullptr);
```

Sends a Confirmable GET and hands each Block2 block to `onBlock` as it arrives, in order and without duplicates. Nothing is reassembled, so a body of any size (a firmware image, for example) can be fetched with one datagram of RAM. The next block is requested only after `onBlock` returns, so a slow flash write can run inside the callback.

- Return `true` from `onBlock` to fetch the next block, `false` to stop the transfer.
- `onComplete` may be `nullptr`. It fires once, in one of two cases. After the last block it gets `payload == nullptr` and `payloadLength` set to the total bytes delivered. On a non-2.xx response such as 4.04 it gets the server's code and diagnostic payload, and `onBlock` is not called for that response. It does not fire after `onBlock` returns `false`.
- A response that is not block-wise arrives as one block with `more == false`.
- The first request asks for `PULSECOAP_BLOCK_SZX`-sized blocks (RFC 7959 §2.4); the server may pick a smaller size.
- A lost request ends in the `TimeoutHandler`, as for `get()`.

```cpp
bool onBlock(const ClientBlock& b, void*) {
    return flashWrite(FW_PARTITION + b.offset, b.data, b.length);
}

void onDone(const ClientResponse& r, void*) {
    printf("done: code %u, %u bytes\n", (unsigned)r.code, (unsigned)r.payloadLength);
}

client.getBlockwise(srv, "/ota/firmware", onBlock, onDone);
```

---

### put()

```cpp
bool put(const Endpoint& server, const char* path,
         const uint8_t* payload, size_t payloadLength,
         ContentFormat contentFormat,
         ResponseHandler onResponse,
         void* userContext = nullptr,
         bool confirmable  = true);
```

Sends a PUT request with the given payload.

---

### post()

```cpp
bool post(const Endpoint& server, const char* path,
          const uint8_t* payload, size_t payloadLength,
          ContentFormat contentFormat,
          ResponseHandler onResponse,
          void* userContext = nullptr,
          bool confirmable  = true);
```

Sends a POST request.

---

### del()

```cpp
bool del(const Endpoint& server, const char* path,
         ResponseHandler onResponse,
         void* userContext = nullptr,
         bool confirmable  = true);
```

Sends a DELETE request.

---

### observe()

```cpp
bool observe(const Endpoint& server, const char* path,
             ResponseHandler onResponse,
             void* userContext = nullptr);
```

Registers an Observe subscription on `path`. The registration is sent Confirmable, so it is retried if lost. `onResponse` fires for the initial value and for every notification after it.

You can observe several resources on the same server at once. Each call takes its own pending slot and is tracked by `(server, path)`.

Returns `false` if no pending slot is free.

---

### cancelObserve()

```cpp
bool cancelObserve(const Endpoint& server, const char* path);
```

Sends a GET with `Observe=1` to deregister the `(server, path)` subscription (RFC 7641 §3.6). It matches by path, so two observations on the same server are cancelled separately.

Returns `false` if no matching subscription is found.

---

### discover()

```cpp
bool discover(DiscoverHandler onDiscover,
              void* userContext = nullptr,
              uint16_t port = 5683);

// Overload for a custom multicast destination (e.g. IPv6 FF02::FD):
bool discover(const Endpoint& multicastEp,
              DiscoverHandler onDiscover,
              void* userContext = nullptr);
```

Sends a NON GET for `/.well-known/core` to the IANA CoAP all-nodes multicast address `224.0.1.187:port`. Each PulseCoAP server on the LAN that has joined the group replies unicast, and `onDiscover` fires once per reply.

The slot stays open for `PULSECOAP_DISCOVER_TIMEOUT_MS` ms (default 5 s) and then frees itself. Returns `false` if no discover slot is free (`PULSECOAP_MAX_DISCOVERS`) or the send fails.

```cpp
void onFound(const pulsecoap::Endpoint& ep,
             const uint8_t* linkFormat, size_t length, void*) {
    Serial.printf("Device at %d.%d.%d.%d: %.*s\n",
        ep.ip[0], ep.ip[1], ep.ip[2], ep.ip[3],
        (int)length, (char*)linkFormat);
}

// In setup():
client.discover(onFound);
```

Multicast only works if the underlying socket has joined the multicast group. On POSIX, call `transport.joinMulticastGroup("224.0.1.187")`. Otherwise make sure the WiFi stack joins on its own, as it does on ESP32.

---

### allNodesEndpoint()

```cpp
static Endpoint allNodesEndpoint(uint16_t port = 5683);
```

Returns the IANA CoAP all-nodes multicast endpoint `{ 224, 0, 1, 187 }:port`, for when you build the endpoint yourself.

---

### setTimeoutHandler()

```cpp
void setTimeoutHandler(TimeoutHandler onTimeout);
```

Registers a callback that fires when any CON request runs out of retransmission attempts. It receives the `userContext` of the request that timed out.

```cpp
void onTimeout(void* /*ctx*/) {
    Serial.println("Request timed out — device not responding");
}

client.setTimeoutHandler(onTimeout);
```

---

### poll()

```cpp
void poll(uint32_t nowMs);
```

The main scheduler tick. Call it on every `loop()` iteration.

Each tick does four things:
1. Calls `transport.receive()`, matches any incoming response or notification to a pending slot and fires its callback.
2. Drives retransmission of any in-flight CON requests whose timers have expired.
3. Cleans up expired Observe notifications (RST or timeout).
4. Frees expired discover slots.

Pass `millis()` or another monotonic millisecond counter.

---

## Confirmable vs. Non-confirmable

The request methods (`get`, `put`, `post`, `del`) all default to `confirmable = true`. For fire-and-forget sends, turn it off:

```cpp
client.get(server, "/sensors/temp", onTemp, nullptr, /*confirmable=*/false);
```

NON requests are not retransmitted. Use them for frequent, non-critical data such as telemetry, where ACK traffic costs more than losing a packet now and then.

`observe()` always sends the registration as CON, because the subscription has to be reliable. Notifications can be NON; the server picks with the `confirmable` parameter of `notify()`.
