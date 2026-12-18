# Configuration

You configure PulseCoAP with `#define` before `#include <PulseCoAP.h>`, or with `-D` compiler flags. Invalid values stop the build at compile time with an error message.

## Message sizing

### `PULSECOAP_MAX_MSG_SIZE`

Default: `256` bytes.

The largest CoAP message (header, token, options and payload) PulseCoAP will encode or decode. RFC 7252 recommends keeping a message inside one IP datagram to avoid fragmentation, and 256 bytes is safe on constrained links.

Raise it if your payloads are larger than ~200 bytes and you aren't using block-wise transfer, or if you're on a POSIX host with plenty of RAM.

```cpp
#define PULSECOAP_MAX_MSG_SIZE 512
#include <PulseCoAP.h>
```

It costs one `rxBuffer_[PULSECOAP_MAX_MSG_SIZE]` in each of `Server` and `Client`.

### `PULSECOAP_MAX_OPTIONS`

Default: `16`.

The most CoAP options PulseCoAP will index in one message. 16 is enough for `Uri-Path` (several segments), `Uri-Query`, `Content-Format`, `Observe`, `ETag` and `Block1`/`Block2` together.

### `PULSECOAP_MAX_TOKEN_LEN`

Default: `8`.

RFC 7252 fixes tokens at 0–8 bytes. The macro exists for `static_assert` checks and you shouldn't normally change it.

---

## Reliability (retransmission)

### `PULSECOAP_MAX_TRANSACTIONS`

Default: `4`.

How many Confirmable messages can be in flight at once, on the client or the server. Each slot costs about `PULSECOAP_MAX_MSG_SIZE + 20` bytes.

Raise it if your application sends many CON requests at the same time. Lower it on tight AVR targets.

### `PULSECOAP_ACK_TIMEOUT_MS`

Default: `2000` ms.

The base retransmit interval from RFC 7252 §4.8. The first timeout is picked at random in `[ACK_TIMEOUT, ACK_TIMEOUT × ACK_RANDOM_FACTOR]` and doubles on each retry.

### `PULSECOAP_ACK_RANDOM_FACTOR_NUM` / `PULSECOAP_ACK_RANDOM_FACTOR_DEN`

Default: `3 / 2` (1.5).

ACK_RANDOM_FACTOR as a fraction, so platforms that would rather not link `libm` don't have to. The default matches RFC 7252.

### `PULSECOAP_MAX_RETRANSMIT`

Default: `4`, the RFC 7252 MAX_RETRANSMIT.

After this many retries with no ACK, the transaction is dropped and the `TimeoutHandler` fires.

---

## Server sizing

### `PULSECOAP_MAX_RESOURCES`

Default: `8`.

The most resources you can register with `addResource()`. Each slot holds a path pointer, a method mask, a handler pointer and a few flags (~16–24 bytes).

### `PULSECOAP_MAX_OBSERVERS`

Default: `8`.

The most Observe subscriptions that can be active at once, counted across all observable resources. Each slot holds an `Endpoint`, a token (up to 8 bytes) and a resource index (~28 bytes).

### `PULSECOAP_MAX_URI_PATH_LEN`

Default: `64` bytes.

The longest resource path in bytes, NUL terminator included. Longer paths are truncated in `PendingRequest` without any error.

### `PULSECOAP_MAX_DEFERRED`

Default: `2`.

The most deferred (separate) responses that can be pending at once. Raise it if several handlers can have slow work in flight together. Each slot costs `~(4 + PULSECOAP_MAX_TOKEN_LEN)` bytes.

### `PULSECOAP_MAX_LINK_FORMAT_LEN`

Default: `256` bytes.

The longest CoRE Link Format body served at `/.well-known/core`, in bytes. One resource entry takes roughly `len(path) + 10` bytes. Raise it if you register many resources with long paths or `rt=` values.

---

## URI template parameters

### `PULSECOAP_MAX_PATH_PARAMS`

Default: `4`.

The most `:name` segments one URI template can have. `/devices/:dev/ch/:ch` has 2, so 4 leaves room.

### `PULSECOAP_MAX_PATH_PARAM_LEN`

Default: `16` bytes, NUL included.

The longest single parameter name or value, in bytes. `"temperature"` is 11 chars and `"sensor-node-17"` is 14, so 16 is tight but fits typical embedded paths. Raise it if your segments are longer.

---

## Role selection

By default both `Server` and `Client` are compiled in. Define one of these to leave the other out of the build:

```cpp
// Drop the server — client only:
#define PULSECOAP_ROLE_CLIENT_ONLY
#include <PulseCoAP.h>

// Drop the client — server only:
#define PULSECOAP_ROLE_SERVER_ONLY
#include <PulseCoAP.h>
```

Defining both is a compile-time error.

---

## Optional modules

### Block-wise transfer (RFC 7959)

Default: `PULSECOAP_ENABLE_BLOCKWISE 0` (off).

Block1/Block2 carries payloads larger than `PULSECOAP_MAX_MSG_SIZE` by splitting them across several messages. It is off by default because most constrained-device payloads fit in one datagram and the reassembly state costs RAM.

```cpp
#define PULSECOAP_ENABLE_BLOCKWISE 1
#include <PulseCoAP.h>
```

These macros apply when block-wise is on:

| Macro | Default | Meaning |
|---|---|---|
| `PULSECOAP_BLOCK_SZX` | `4` | Block size exponent. Block size is 2^(SZX+4), so SZX=4 gives 256 B |
| `PULSECOAP_MAX_BLOCK1_SESSIONS` | `2` | Simultaneous server-side Block1 (upload) reassembly sessions |
| `PULSECOAP_BLOCK1_MAX_BODY` | `1024` bytes | Capacity of each Block1 reassembly buffer |
| `PULSECOAP_BLOCK2_MAX_BODY` | `1024` bytes | Client-side Block2 receive buffer per pending request |

Keep `block_size + ~20-byte message overhead ≤ PULSECOAP_MAX_MSG_SIZE`.

### DTLS (RFC 6347)

Default: `PULSECOAP_ENABLE_DTLS 0` (off).

CoAP over DTLS (CoAPs, `coaps://`). It needs mbedTLS. PulseCoAP's own message and routing code still uses no heap; only the mbedTLS handshake allocates internally.

```cpp
#define PULSECOAP_ENABLE_DTLS 1
#include <PulseCoAP.h>
```

DTLS macros:

| Macro | Default | Meaning |
|---|---|---|
| `PULSECOAP_DTLS_MAX_SESSIONS` | `4` | Simultaneous DTLS sessions |
| `PULSECOAP_DTLS_MAX_PSK_ENTRIES` | `8` | PSK identity/key pairs in the static key store |
| `PULSECOAP_DTLS_IDENTITY_MAX_LEN` | `32` bytes | Max length of a PSK identity string |
| `PULSECOAP_DTLS_PSK_MAX_LEN` | `32` bytes | Max length of a PSK secret |
| `PULSECOAP_DTLS_HANDSHAKE_TIMEOUT_MS` | `10000` ms | Max time before a handshake is abandoned |

[Transports & platforms](transports.md) shows how to wire up `DtlsTransport`.

### PulseTrace

Default: `PULSECOAP_ENABLE_TRACE 0` (off).

A hook for retransmit, timeout, drop and duplicate events. Turn it on to report them to the PulseTrace diagnostic library. It is off by default so PulseCoAP depends on nothing else from the Pulse libraries unless you ask for it.

---

## Multicast discovery

### `PULSECOAP_MAX_DISCOVERS`

Default: `2`.

The most `discover()` operations that can run at once. Each slot frees itself after `PULSECOAP_DISCOVER_TIMEOUT_MS`.

### `PULSECOAP_DISCOVER_TIMEOUT_MS`

Default: `5000` ms.

How long a `discover()` slot stays open collecting responses. RFC 7252 §8.2 says servers should delay their reply by a random time within `[0, ACK_TIMEOUT]` to avoid floods, and 5 000 ms is long enough for the slowest responders.

---

## Overriding per-sketch

Every macro is `#ifndef`-guarded, so a definition placed before the include takes effect:

```cpp
// At the top of your .ino or in a config header included first:
#define PULSECOAP_MAX_MSG_SIZE      512
#define PULSECOAP_MAX_RESOURCES      16
#define PULSECOAP_MAX_OBSERVERS      16
#define PULSECOAP_MAX_TRANSACTIONS    8
#define PULSECOAP_ROLE_SERVER_ONLY
#include <PulseCoAP.h>
```
