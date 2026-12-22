# libe3 Python bindings (`libe3py`)

SWIG bindings that let Python drive libe3 in the **dApp role**. A Python dApp can
delete its pure-Python E3AP stack (ZMQ + `asn1tools`) and let libe3 own E3AP on
both ends of the link — exactly the split OAI already uses on the RAN side. An
example consumer is available in
[dApp-library](https://github.com/wineslab/dApp-library).

## The split: E3AP in libe3, E3SM in Python

libe3 owns **E3AP**: transport, the setup handshake, subscribe/unsubscribe,
indication/control framing, and all wire encodings (ASN.1 / JSON / Protobuf,
selected at runtime by `E3Config.encoding`). Python owns **E3SM**: the
service-model payloads ride opaque, as `bytes`, and are encoded/decoded in
Python. `libe3py` never touches SM contents.

## Two layers

| Symbol | Purpose |
|--------|---------|
| `E3Config`, enums (`E3Role`, `E3LinkLayer`, `E3TransportLayer`, `EncodingFormat`, `ResponseCode`, `AgentState`, `ErrorCode`) | Configure a session. |
| `E3Agent` (minimal view) | Backwards-compatible seam: construct/config/start, push opaque bytes. Kept for the smoke test. |
| **`DAppSession` + `E3Event`** | The real dApp seam: full lifecycle + a **batched, lock-free inbound queue**. This is what a Python dApp consumes. |

See [`e3_dapp_session.hpp`](e3_dapp_session.hpp) for the authoritative,
Doxygen-documented API.

## Answers to controls

`send_control(..., request_ack)` asks the RAN for an `E3_EVENT_CONTROL_RESPONSE` (7). It
carries `request_id` (the id `send_control` returned), `ran_function_id`, `control_id`,
`response_code`, `cause` (-1 for none), `detail` and, when the Service Model gave one,
`has_outcome` with the bytes in `get_payload()`. The RAN also answers a control that it
refuses itself, with a negative response, whether the control asked or not.

`E3_EVENT_MESSAGE_ACK` (5) reports a RAN's refusal of a message that has no response of its own, such as a
report: `request_id` is the id that `send_report` returned, `response_code` is 1 (negative), and `cause` and
`detail` say why. The dApp reports only an ack whose `request_id` names one of the last messages it sent.
`send_message_ack` is DEPRECATED TO BE REMOVED: a RAN ignores a `MessageAck` from a dApp.

An `E3_EVENT_XAPP_CONTROL` event carries `request_ack`. When it is true, answer with
`send_control_response(request_id, ran_function_id, control_id, response_code, cause, detail, outcome)`,
where `request_id` is the event's `request_id`.

## Why batched drain + GIL release (not callbacks)

E3AP runs at real-time sub-millisecond cadence with very high message
throughput, so the binding must not become the bottleneck. At those rates the
limiters are the **count of GIL acquisitions**, the **count of Python↔C++
boundary crossings**, and libe3's C++ worker threads **stalling on the GIL** —
not payload copy size (E3AP payloads are small; bulk IQ travels out-of-band in
shared memory).

`DAppSession` therefore:

- registers libe3's C++ handlers itself and pushes each inbound message into a
  **bounded lock-free ring** (`libe3::LockFreeQueue`), incrementing a drop
  counter on overflow instead of blocking libe3;
- exposes **`poll_events(max_batch, timeout_ms)`**, which blocks for the *first*
  event (latency ≈ ring wakeup) then sweeps up to `max_batch` already-queued
  events in a single call — amortising one GIL acquire + one boundary crossing
  across the whole batch;
- is wrapped with `%module(threads="1")` (see [`libe3.i`](libe3.i)) so the GIL is
  **released** around every call; libe3's threads run freely while Python waits.

**Rejected alternatives:** SWIG *directors* run the Python callback on libe3's
inbound thread under the GIL (serialises dispatch, deadlock-prone if Python
re-enters libe3); a *per-message* poll pays one GIL round-trip per message and
caps throughput with no latency benefit over batching.

## Refusals

A negative subscription response, setup response or message ack arrives as an `E3Event`
with `response_code == 1`, and `cause` and `detail` say why: `cause` is a `libe3py.Cause_*`
value (for example `Cause_UNSUPPORTED_IDENTIFIER` when a control id is not one the RAN
function advertises) or -1 when the RAN gave none, as Aerial does, and `detail` is its text
or empty. libe3py does not raise: the dApp reads the event and decides, for example to drop
the control and subscribe again.

## Lifecycle

```
DAppSession(cfg)          # ctor registers all inbound handlers
  → start()               # connects; begins the handshake
  → wait_for_setup(ms)    # blocks until setup completes
  → dapp_id() / setup_ran_function_*()   # read what the RAN advertised
  → subscribe(rfid, telemetry, control, sub_time, periodicity)
  → loop:
      for ev in poll_events(max_batch, timeout_ms):
          dispatch(ev)                 # E3_EVENT_INDICATION / _XAPP_CONTROL / ...
      send_control(rfid, cid, payload_bytes, sequence_id, request_ack)   # or send_report(...)
  → release()             # tell the RAN we are leaving
  → stop()                # tear down; unblocks any poll_events
```

If the RAN releases the dApp or the connection is lost, `poll_events` returns an
`E3_EVENT_DISCONNECT` event, the dApp id and the subscriptions are gone, and unless
`cfg.reconnect_interval_ms` is 0 the session registers again by itself after that many
milliseconds. It gets a new `dapp_id()` and an `E3_EVENT_SETUP_RESPONSE`; subscribe again
from there. When the RAN's `ranInstance` differs from the one of the previous setup, the RAN
restarted, and an `E3_EVENT_RAN_RESTARTED` (9) comes just before the `E3_EVENT_SETUP_RESPONSE`. `release()` and `stop()` end it for good. A RAN releases every dApp when it stops, so a dApp reports `RELEASED_BY_RAN`, not a lost link. A RAN also releases a dApp that holds
no subscription and has sent nothing for `dapp_idle_timeout_s` (default 1800). A dApp that
subscribed and then only listens stays, unless the RAN sets `subscribed_dapp_idle_timeout_s`.

A message longer than 262144 octets (`MAX_E3_PDU_SIZE`) is dropped. `poll_events` then returns
an `E3_EVENT_MESSAGE_DROPPED` event with `dropped_size` (0 where the link cannot say) and
`dropped_limit`; the log says the same.

## Minimal Python example

```python
import libe3py as e3

cfg = e3.E3Config()
cfg.role = e3.E3Role_DAPP
cfg.link_layer = e3.E3LinkLayer_ZMQ   # or E3LinkLayer_POSIX, or E3LinkLayer_URING (Linux, built with liburing)
cfg.transport_layer = e3.E3TransportLayer_IPC
cfg.encoding = e3.EncodingFormat_ASN1        # must match the RAN's E3Configuration
cfg.dapp_name = "MyDApp"

s = e3.DAppSession(cfg)
assert s.start() == 0                          # ErrorCode.SUCCESS
assert s.wait_for_setup(6000) == 0
print("dApp id:", s.dapp_id())

# Enumerate what the RAN advertised in the SetupResponse.
for i in range(s.setup_ran_function_count()):
    rfid = s.setup_ran_function_id(i)
    ran_function_data = s.setup_ran_function_data(i)   # opaque bytes -> decode in Python

s.subscribe(1, [1], [1], -1, -1)               # RAN function 1, telemetry {1}, control {1}

while True:
    for ev in s.poll_events(256, 100):         # drain up to 256 per wake, 100ms wait
        if ev.kind == e3.E3_EVENT_INDICATION:
            handle(ev.ran_function_id, ev.get_payload())   # get_payload() -> native bytes
        elif ev.kind == e3.E3_EVENT_SUBSCRIPTION_RESPONSE:
            ...
    # send an SM-encoded control back when needed:
    # s.send_control(1, 1, sm_encode(...), 0, True)   # True: ask for an E3_EVENT_CONTROL_RESPONSE
```

## Build & install

On Linux (x86_64 and aarch64, glibc 2.28 or newer, Python 3.10 to 3.13) the binding is a prebuilt wheel that
contains libe3, so one command in any virtual environment is enough, with no libe3 installed:

```bash
pip install libe3py
python -c "import libe3py; print('libe3py OK', libe3py.__version__)"
```

The wheel includes the SCTP transport (`link=posix`, `transport=sctp`); it needs the `sctp` kernel module on the machine
at run time (`modprobe sctp`) and nothing else.

Elsewhere, and from a checkout (`pip install .`), install libe3 once (`./build_libe3 --all-encodings --enable-sctp --install`,
see the main README; without `--enable-sctp` the module has no SCTP) and pip builds the module from these sources against the installed libe3 (`python/CMakeLists.txt`); it
needs `swig >= 4.0`, the Python headers and a C++17 compiler (`./build_libe3 -I` installs them), and it
stops with an error if the installed libe3 is not the same version. For a libe3 outside `/usr` and
`/usr/local`: `pip install --no-binary libe3py libe3py --config-settings=cmake.define.CMAKE_PREFIX_PATH=<prefix>`.

For development, `./build_libe3 --enable-swig` builds the module in `build/swig` (run the smoke test with
`PYTHONPATH=build/swig python3 tests/test_swig_smoke.py`); `cmake --install` installs it only if
`-DLIBE3_PYTHON_INSTALL_DIR=<dir>` is given.

## Service-model definitions

The Simple SM grammar is installed alongside the library under
`<datadir>/libe3/sm/sm_simple/` — both `e3sm_simple.asn` (ASN.1) and
`e3sm_simple.proto` (Protobuf) — discoverable via
`pkg-config --variable=smdir libe3`, so Python dApps can reuse the exact grammar
their C++ counterpart (`examples/simple_agent.cpp`) uses instead of copying it.
