# libe3 - Vendor-Neutral E3AP C++ Library

[![License](https://img.shields.io/badge/License-Apache%202.0-blue.svg)](LICENSE)
[![C++17](https://img.shields.io/badge/C%2B%2B-17-blue.svg)](https://isocpp.org/)
[![Version](https://img.shields.io/github/v/release/wineslab/libe3?color=green)](https://github.com/wineslab/libe3/releases)
[![Documentation](https://img.shields.io/badge/docs-GitHub%20Pages-blue.svg)](https://wineslab.github.io/libe3/)

**libe3** is a standalone, vendor-neutral C++ library for implementing the E3AP (E3 Application Protocol) on **both sides of the protocol** — RAN functions (DU, CU-CP, CU-UP) and dApp clients. It provides a clean object-oriented API for both roles while hiding transport, encoding, and protocol complexity.

## Features

- **Vendor-Neutral API**: Clean E3Agent facade that hides implementation details
- **Both Roles**: Single `E3Agent` class acts as either **RAN** (server, binds sockets) or **dApp** (client, connects to a remote RAN), switched by `E3Config.role`
- **Multi-Peer dApps**: One dApp process can hold N `E3Agent` instances connecting to N different RAN agents (e.g. a DU-HIGH and a DU-LOW)
- **Multiple Transports**: Support for ZeroMQ and POSIX sockets (TCP, SCTP, Unix Domain), the latter
  also driven through io_uring on Linux (`E3LinkLayer::URING`, the same wire; see
  [docs/connectors/uring.md](docs/connectors/uring.md))
- **Multiple Encodings**: ASN.1 APER (primary), JSON, and Protocol Buffers encoders
- **Service Model Extensions**: Easy-to-implement SM interface for custom functionality
- **Python Bindings**: Optional SWIG bindings (`LIBE3_ENABLE_SWIG=ON`) so the same C++ library can back Python dApp clients
- **Thread-Safe**: Proper synchronization for concurrent dApp operations
- **Modern C++17**: Uses std::variant, std::optional, RAII patterns
- **Lightweight**: Minimal external dependencies

## Architecture

### Deployment topology

`E3Agent` serves both sides of the E3 interface — the same class, switched by one config field:

```
  RAN Application                                       dApp Application
  (DU · CU-CP/UP · OAI · OCUDU · Aerial)                  (C++ · Python)                              
          │                                                    │
          │  role = RAN                         role = DAPP    │
          ▼                                                    ▼
  ┌───────────────────┐  ◄─── E3AP PDUs ───►       ┌──────────────────────┐
  │     E3Agent       │◄──────────────────────────►│     E3Agent          │
  │                   │  ZMQ / POSIX / io_uring    │                      │
  │  register_sm(...) │  IPC · TCP · SCTP          │  set_indication_     │
  │  send_indication  │  ASN.1 · JSON · Protobuf   │    handler(fn)       │
  │  send_xapp_ctrl   │                            │  subscribe(rfid, …)  │
  └───────────────────┘                            │  send_control(…)     │
                                                   │  send_report(…)      │
                                                   │  wait_for_setup()    │
                                                   │  release()           │
                                                   └──────────────────────┘

  One dApp process can connect to N RANs simultaneously by instantiating
  N E3Agent(role=DAPP) objects — each with independent threads and state.
```

### E3Agent internals (same on both sides)

```
                    ┌────────────────────────────────────────┐
                    │               E3Agent                  │  ◄── Public API
                    └──────────────────┬─────────────────────┘
                                       │
          ┌────────────────────────────┼─────────────────────────┐
          │                            │                         │
┌─────────▼──────────┐     ┌───────────▼──────────┐    ┌─────────▼────────┐
│   E3Connector      │     │     E3Encoder        │    │   ServiceModel   │
│   (Transport)      │     │     (Encoding)       │    │   (RAN-side SM   │
├────────────────────┤     ├──────────────────────┤    │    extension     │
│  ZmqConnector      │     │  Asn1Encoder         │    │    point)        │
│  PosixConnector    │     │  JsonEncoder         │    ├──────────────────┤
│  UringConnector    │     │  ProtobufEncoder     │    │  SimpleSM        │
└────────────────────┘     └──────────────────────┘    │                  │
                                                       │  custom SMs …    │
                                                       └──────────────────┘
```

## Quick Start

### Prerequisites

- C++17 compiler (GCC 7+, Clang 5+, MSVC 2017+)
- CMake 3.16+
- pthreads
- `asn1c` — ASN.1 APER encoder, required by `messages/`: the `mouse07410/asn1c` fork, v1.5.1-44 or newer. `./build_libe3 -I` installs the tested one under `/opt/libe3/asn1c`; the distribution's package (0.9.29) is refused at configure time
- `nlohmann-json3-dev` — Header-only JSON library; CMake expects the `nlohmann_json` target
- `protobuf-compiler` + `libprotobuf-dev` — `protoc` and the Protocol Buffers runtime (only when `LIBE3_ENABLE_PROTOBUF=ON`)
- `libzmq3-dev` for ZMQ transport
- `libsctp-dev` — SCTP headers for the POSIX/SCTP transport (only when `LIBE3_ENABLE_SCTP=ON`; **not installed by `./build_libe3 -I`**)
- `liburing-dev` (2.3 or later, Linux) for the io_uring link; without it the build goes on without the link

### Install Dependencies

Install all required packages using the project's installer (recommended) or manually:

```bash
# Recommended
./build_libe3 -I

# Manual (Debian/Ubuntu)
sudo apt update
sudo apt install -y build-essential cmake pkg-config libzmq3-dev ninja-build git nlohmann-json3-dev protobuf-compiler libprotobuf-dev dpkg-dev debhelper fakeroot
```

The packaging tools (`dpkg-dev`, `debhelper`, `fakeroot`) are only needed by `scripts/create_deb.sh`.

### Building

The easiest way to build libe3 is using the provided build script:

```bash
cd libe3

# Basic release build
./build_libe3

# Debug build with tests
./build_libe3 -g -t

# Clean build with Ninja
./build_libe3 -c --ninja

# Documentation 
./build_libe3 --docs

# Install dependencies first (Ubuntu/Fedora/Arch)
./build_libe3 -I

# See all options
./build_libe3 --help
```

Alternatively, you can use CMake directly:

```bash
cd libe3
mkdir build && cd build
cmake .. -DCMAKE_BUILD_TYPE=Release
make -j$(nproc)
```

### Installing libe3

This is the recipe the OAI E3 agent and the dApp library point to. It installs libe3 like any other
library, once and with `sudo`, into `/usr/local`; after that nothing that builds against it needs `sudo`
or extra environment variables. Every wire encoding is built, since a gNB has to serve whichever one its
dApp uses:

```bash
git clone --branch <version> https://github.com/wineslab/libe3 && cd libe3
./build_libe3 -I                          # build dependencies (sudo), once
./build_libe3 --all-encodings --install   # -> /usr/local, asks for sudo, refreshes the linker cache
pkg-config --modversion libe3
```

- C and C++ projects (the OAI gNB) find it through `pkg-config` or `find_package(libe3)`, with no setup.
- The Python binding is a separate package, `libe3py`, installed with pip into any virtual environment,
  without root: `pip install libe3py`. On Linux (x86_64, aarch64) that is a prebuilt wheel that contains libe3,
  so it needs no libe3 or liburing on the machine (the wheel carries the `uring` link; the kernel still has to
  allow io_uring); the dApp library depends on it, so `pip install dapps` brings it in.
  From a checkout (`pip install .`) or on another platform it is built against the installed libe3 and must
  be the same version.
- To install somewhere else, `--prefix DIR` (no `sudo` if `DIR` is yours); then `PKG_CONFIG_PATH` has to
  include `DIR/lib/pkgconfig`, and pip needs `--config-settings=cmake.define.CMAKE_PREFIX_PATH=DIR`.

### Build Options

| Option | Default | Description |
|--------|---------|-------------|
| `LIBE3_BUILD_TESTS` | ON | Build unit tests |
| `LIBE3_BUILD_EXAMPLES` | ON | Build examples |
| `LIBE3_BUILD_INTEGRATION_TESTS` | OFF | Build the integration test suite (multi-role end-to-end tests + full-loop benchmark) |
| `LIBE3_ENABLE_ZMQ` | ON | Enable ZeroMQ transport |
| `LIBE3_ENABLE_ASN1` | ON | Enable ASN.1 encoding |
| `LIBE3_ENABLE_E2SM_DAPP` | ON | Build the E2SM-DAPP codec libraries (needs `LIBE3_ENABLE_ASN1`, see [docs/e2sm-dapp](docs/e2sm-dapp/README.md)) |
| `LIBE3_ENABLE_JSON` | OFF | Enable JSON encoding support. It also builds the JSON encoding rules (JER) into the asn1c runtime, so a service model that links `libe3::asn1_e3ap` is generated with `-gen-JER` (`LIBE3_ASN1_JER` in `find_package(libe3)` says so; `libe3/asn1_layout_check.h` refuses a unit generated the other way) |
| `LIBE3_ENABLE_PROTOBUF` | OFF | Enable Protocol Buffers encoding support |
| `LIBE3_ENABLE_ASAN` | OFF | Enable AddressSanitizer |
| `LIBE3_ENABLE_TSAN` | OFF | Enable ThreadSanitizer |
| `LIBE3_ENABLE_SWIG` | OFF | Build the SWIG-generated Python bindings (`_libe3py.so` + `libe3py.py`) |
| `LIBE3_ENABLE_SCTP` | OFF | Enable the SCTP POSIX transport (needs `libsctp-dev`) |
| `LIBE3_ENABLE_URING` | ON | Build the io_uring link when it can be: on Linux with liburing found, otherwise the configure says so and goes on without it. `LIBE3_HAS_URING` (0 or 1) tells code and consumers which happened |

> **Note on SCTP:** the transport is **off by default**. It is the only dependency that needs a
> kernel module plus a distro `-dev` package for a single system header, and the deployed E3 links
> are IPC or TCP, so `./build_libe3 -I` no longer installs it. `E3TransportLayer::SCTP` still exists
> in the ABI, and in the C API and Python bindings that mirror its value, whichever way the flag is
> set — but asking a build without it for the SCTP transport fails at socket creation with a message
> telling you to rebuild, rather than silently falling back to another protocol. Configuring with
> `-DLIBE3_ENABLE_SCTP=ON` and no headers installed fails at configure time, naming the package.
>
> ```bash
> sudo apt install -y libsctp-dev          # lksctp-tools-devel on Fedora/RHEL, lksctp-tools on Arch
> ./build_libe3 --enable-sctp
> ```

> **Note on encoding selection:** `LIBE3_ENABLE_ASN1`, `LIBE3_ENABLE_JSON`, and
> `LIBE3_ENABLE_PROTOBUF` are independent compile-time inclusion flags — any combination can be
> `ON` simultaneously to build a library that supports several encodings. The active encoding is
> **selected at runtime** via the `encoding` field of `e3_config_t` (0 = ASN1, 1 = JSON,
> 2 = PROTOBUF) when calling `e3_agent_create_with_config()`.

### Running Tests

```bash
# With build script
./build_libe3 -t

# Or manually
cd build && ctest --output-on-failure
```

## Usage

### Basic E3 Agent

```cpp
#include <libe3/libe3.hpp>

int main() {
    // Configure the agent
    libe3::E3Config config;
    config.ran_identifier = "my-ran-001";
    config.link_layer = libe3::E3LinkLayer::POSIX;
    config.transport_layer = libe3::E3TransportLayer::IPC;
    config.encoding = libe3::EncodingFormat::JSON;

    // Create the agent
    libe3::E3Agent agent(std::move(config));

    // Initialize and start (start() will call init() if needed)
    if (agent.init() != libe3::ErrorCode::SUCCESS) {
        // handle initialization error
    }

    if (agent.start() != libe3::ErrorCode::SUCCESS) {
        // handle start error
    }

    // ... run your application ...

    agent.stop();
    return 0;
}
```

### dApp Role

The same `E3Agent` class can act as a dApp client. Set `E3Config.role` to `E3Role::DAPP` and register handlers for the messages flowing back from the RAN:

```cpp
#include <libe3/libe3.hpp>

int main() {
    libe3::E3Config config;
    config.role = libe3::E3Role::DAPP;
    config.dapp_name = "MyDApp";
    config.dapp_version = "1.0.0";
    config.vendor = "WinesLab";
    config.link_layer = libe3::E3LinkLayer::ZMQ;
    config.transport_layer = libe3::E3TransportLayer::IPC;

    libe3::E3Agent agent(std::move(config));

    agent.set_indication_handler([](const libe3::IndicationMessage& msg) {
        // Decode msg.protocol_data with your SM-specific encoder.
    });
    agent.set_subscription_response_handler([](const libe3::SubscriptionResponse& r) {
        // Inspect r.subscription_id, r.response_code.
    });

    if (agent.start() != libe3::ErrorCode::SUCCESS) {
        return 1;
    }
    if (agent.wait_for_setup(std::chrono::seconds(5)) != libe3::ErrorCode::SUCCESS) {
        return 1;
    }

    agent.subscribe(/*ran_function_id=*/1, /*telemetry_ids=*/{1}, /*control_ids=*/{1});

    // ... do work; control loop on the application side ...

    agent.release();
    agent.stop();
    return 0;
}
```

See `examples/simple_dapp.cpp` for a complete reference dApp using the Simple service model. It pairs with `examples/simple_agent.cpp` and is wire-compatible with Python dApp clients that implement the same Simple SM encoding (`examples/sm_simple/e3sm_simple.asn`, which carries an optional opaque `payload` the benchmarks use to give the SM a real Service Model's message size: `--ind-payload-bytes` on the agent, `--ctrl-prbs` on the dApp).

#### Multi-peer dApps

A single dApp process can connect to multiple RAN agents simultaneously by instantiating multiple `E3Agent` objects, each with its own configuration:

```cpp
// Connect one dApp process to a DU-HIGH and a DU-LOW
libe3::E3Config cfg_high; cfg_high.role = libe3::E3Role::DAPP;
cfg_high.setup_endpoint      = "ipc:///tmp/dapps_high/setup";
cfg_high.subscriber_endpoint = "ipc:///tmp/dapps_high/dapp_socket";
cfg_high.publisher_endpoint  = "ipc:///tmp/dapps_high/e3_socket";

libe3::E3Config cfg_low = cfg_high;
cfg_low.setup_endpoint      = "ipc:///tmp/dapps_low/setup";
cfg_low.subscriber_endpoint = "ipc:///tmp/dapps_low/dapp_socket";
cfg_low.publisher_endpoint  = "ipc:///tmp/dapps_low/e3_socket";

libe3::E3Agent dapp_to_high(std::move(cfg_high));
libe3::E3Agent dapp_to_low (std::move(cfg_low));

dapp_to_high.set_indication_handler([&](const libe3::IndicationMessage& m){ /* DU-HIGH */ });
dapp_to_low .set_indication_handler([&](const libe3::IndicationMessage& m){ /* DU-LOW  */ });

dapp_to_high.start();
dapp_to_low.start();
```

Each instance has its own threads, connector, encoder, and per-peer `DAppSubscriptionState`. The library guarantees that N coexisting `E3Agent` instances in one process do not share mutable state.

### Custom Service Model

Service Models implement the `libe3::ServiceModel` interface. Control action
handlers are registered from the SM implementation via `register_control_callback`
and the `E3Agent` routes incoming control actions to the appropriate SM.

```cpp
#include <libe3/libe3.hpp>

class MyKpmServiceModel : public libe3::ServiceModel {
public:
    std::string name() const override { return "KPM"; }
    uint32_t version() const override { return 2; }
    uint32_t ran_function_id() const override { return 100; }

    std::vector<uint32_t> telemetry_ids() const override { return {1}; }
    std::vector<uint32_t> control_ids() const override { return {1}; }

    ErrorCode init() override {
        register_control_callback(1, [](const std::vector<uint8_t>& data) {
            // decode and apply control action
            return ErrorCode::SUCCESS;
        });
        return ErrorCode::SUCCESS;
    }

    void destroy() override { stop(); }
    ErrorCode start() override { running_ = true; return ErrorCode::SUCCESS; }
    void stop() override { running_ = false; }
    bool is_running() const override { return running_; }
    std::vector<uint8_t> ran_function_data() const override { return {}; }

private:
    std::atomic<bool> running_{false};
};

// Register with agent
agent.register_sm(std::make_unique<MyKpmServiceModel>());
```

### The io_uring link

Set `link_layer = E3LinkLayer::URING` (`--link uring` in the examples, `2` in the C API). It speaks the POSIX
wire, so it works against a RAN or a dApp on `posix`. It needs a libe3 built with liburing (`liburing-dev`),
Linux 5.11 or later, and a kernel that lets the process create a ring. Where it does not, `create_connector`
returns null and the log says which of these is missing; nothing falls back to another link.

With nothing else set it performs like the POSIX link. The faster settings, busy polling and a kernel
submission thread, are opt-in because they spend CPU for latency and the fastest of them is the slowest
on a machine with few cores; the page below says which to use when:
[docs/connectors/uring.md](docs/connectors/uring.md#which-setting-to-use). The fastest configuration
measured, and what to use when the I/O threads are pinned with `io_thread_affinity`, is on
[docs/tuning.md](docs/tuning.md).

Red Hat Enterprise Linux 9 and OpenShift's nodes ship with io_uring switched off for everyone
(`kernel.io_uring_disabled=2`). The least that has to be opened is one group, for the length of the run, as root
on the host or in a privileged pod:

```bash
GID=61234                                   # a group nothing else on the node uses
sysctl -w kernel.io_uring_group=$GID        # set it first
sysctl -w kernel.io_uring_disabled=1        # 0 = everyone, 1 = root and that group, 2 = nobody

setpriv --reuid=$UID --regid=$GID --groups=$GID --inh-caps=-all --bounding-set=-all --no-new-privs \
    ./example_simple_agent --link uring --transport tcp --encoding asn1    # a member of the group needs no capability

sysctl -w kernel.io_uring_disabled=2 kernel.io_uring_group=-1              # close it again: the values you read before
```

The setting is the host kernel's, not the container's, and it applies to every container on the node. Ring
options, the checks that it took, a `trap` that closes it when a run fails, pods, and persisting it are in
[docs/connectors/uring.md](docs/connectors/uring.md#enabling-io_uring-on-a-host-that-disables-it).

### Notes on Simulation / Local Testing

The library exposes IPC endpoints by default (see `E3Config` defaults) so
local testing with dApps on the same host is supported using the IPC transport.
There is no dedicated `simulation_mode` field in `E3Config`; instead adjust
endpoints and transport selection to run in isolated/local environments.


## API Reference

### E3Agent

The single entry-point class for both roles. Configure `E3Config.role = E3Role::RAN` to bind as a RAN function, or `E3Role::DAPP` to connect as a dApp client. Methods are annotated `(RAN)` or `(dApp)` where they apply to only one role; the rest are common.

| Method | Description |
|--------|-------------|
| `init()` | Initialize the agent |
| `start()` | Start processing threads. Also restarts a stopped agent |
| `stop()` | Stop the agent. A RAN agent first sends a `ReleaseMessage` to every dApp that is set up and waits up to 500 ms for them to leave. `state()` reads `Stopped` afterwards, and a second `stop()` does nothing. A RAN agent removes the Service Models it registered, and no others |
| `state()` | Get current state |
| `is_running()` | Check if agent is running |
| `register_sm(sm)` | Register a Service Model |
| `get_available_ran_functions()` | Get available RAN function IDs from registered SMs |
| `set_dapp_report_handler(handler)` | Set callback for incoming dApp reports (dApp → RAN) |
| `set_dapp_status_changed_handler(handler)` | Set callback for dApp status changes (connect, disconnect, subscribe, unsubscribe) |
| `send_indication(dapp_id, ran_function_id, data)` | (RAN) Send an indication to a specific dApp |
| `send_xapp_control(dapp_id, ran_function_id, data, sequence_id, out_message_id, request_ack)` | (RAN) Forward an xApp control action to a specific dApp. `out_message_id` receives the id of the control, the `request_id` of the answer. `request_ack` asks the dApp for a `ControlResponse` |
| `get_registered_dapps()` | (RAN) Get list of registered dApp IDs |
| `get_dapp_subscriptions(dapp_id)` | (RAN) Get subscriptions for a dApp |
| `get_ran_function_subscribers(ran_function_id)` | (RAN) Get subscribers for a RAN function |
| `set_indication_handler(handler)` | (dApp) Callback for incoming `IndicationMessage` |
| `set_subscription_response_handler(handler)` | (dApp) Callback for incoming `SubscriptionResponse` |
| `set_setup_response_handler(handler)` | (dApp) Callback for incoming `SetupResponse` |
| `set_ran_restart_handler(handler)` | (dApp) Callback for a RAN that restarted: the `ranInstance` of a setup differs from the previous one |
| `set_xapp_control_handler(handler)` | (dApp) Callback for incoming `XAppControlAction` |
| `send_message_ack(request_id, response_code)` | DEPRECATED TO BE REMOVED. A RAN sends a `MessageAck` itself, only to refuse a message, and ignores one from a dApp. The answer to a control is the `ControlResponse` |
| `set_message_ack_handler(handler)` | (dApp) Callback for a negative `MessageAck`: the RAN refused a report, a release or another message that has no response of its own. `request_id` is the `out_message_id` of the refused send |
| `set_control_response_handler(handler)` | Callback for incoming `ControlResponse`. (dApp) The RAN's answer to a control. (RAN) A dApp's answer to an xApp control |
| `set_disconnect_handler(handler)` | (dApp) Callback when the RAN released the dApp or the connection to it was lost. The dApp then registers again by itself unless `reconnect_interval_ms` is 0 |
| `e3_agent_set_message_dropped_handler(agent, cb)` | (C API, RAN) The same callback, with `reason` (`E3_DROP_TOO_LONG`), the size and the limit. The C API has no disconnect handler: it is RAN-side only |
| `set_message_dropped_handler(handler)` | Callback for each message dropped for being longer than `MAX_E3_PDU_SIZE` (262144 octets), with the reason, its length (0 where the link cannot say) and the limit. Called on an agent thread |
| `wait_for_setup(timeout)` | (dApp) Block until setup handshake completes; `CONNECTION_FAILED` if the RAN refused it |
| `subscribe(ran_function_id, telemetry, control, ...)` | (dApp) Subscribe to a RAN function |
| `unsubscribe(ran_function_id)` | (dApp) Tear down a subscription |
| `send_control(ran_function_id, control_id, data, sequence_id, out_message_id, request_ack)` | (dApp) Send a control action to the RAN. `request_ack` asks for a `ControlResponse` when the control has been dealt with. The RAN answers a control that it refuses itself either way |
| `send_control_response(request_id, ran_function_id, control_id, result)` | (dApp) Answer an xApp control whose `request_ack` is set |
| `send_report(ran_function_id, data)` | (dApp) Send a dApp report to the RAN |
| `release()` | (dApp) Send `ReleaseMessage` to the RAN |
| `dapp_id()` | (dApp) Identifier assigned by the RAN in `SetupResponse` |
| `subscribed_ran_functions()` / `active_subscription_ids()` | (dApp) Per-instance subscription state |
| `config()` | Access current `E3Config` |
| `dapp_count()` | (RAN) Number of registered dApps. (dApp) 0/1 based on assignment |
| `subscription_count()` | Number of active subscriptions on this side |

### E3Config

The `E3Config` structure contains agent configuration and defaults suitable
for local development (IPC) or production deployments.

| Field | Type | Description |
|-------|------|-------------|
| `role` | E3Role | `RAN` (default — binds sockets) or `DAPP` (connects to a remote RAN) |
| `ran_identifier` | string | Unique RAN identifier (used when role=RAN) |
| `dapp_name` | string | dApp name advertised in `SetupRequest` (used when role=DAPP) |
| `dapp_version` | string | dApp version advertised in `SetupRequest` |
| `vendor` | string | Vendor name for `SetupRequest` |
| `e3ap_version` | string | E3AP protocol version string |
| `link_layer` | E3LinkLayer | ZMQ, POSIX or URING. URING is the POSIX link's wire driven through io_uring: every field below that names the POSIX link applies to it too, and its ring options come from `LIBE3_URING_*` environment variables ([docs/connectors/uring.md](docs/connectors/uring.md)) |
| `transport_layer` | E3TransportLayer | SCTP, TCP, IPC |
| `setup_endpoint` | string | Setup connection endpoint (default: ipc:///tmp/dapps/setup). The POSIX link serves everything on this one endpoint, with the IPC path /tmp/dapps/e3 while the field keeps its default; for TCP and SCTP `tcp://host:port` or `sctp://host:port` names the host and port |
| `subscriber_endpoint` | string | Subscriber endpoint, ZeroMQ only (default: ipc:///tmp/dapps/dapp_socket) |
| `publisher_endpoint` | string | Publisher endpoint, ZeroMQ only (default: ipc:///tmp/dapps/e3_socket) |
| `setup_port` | uint16_t | Port of the setup channel (default 9990); the one port of the POSIX link. `subscriber_port` (9999) and `publisher_port` (9991) are ZeroMQ only |
| `socket_buffer_bytes` | size_t | POSIX over SCTP: `SO_SNDBUF` and `SO_RCVBUF` of both peers (default 2 MiB, 0 keeps the kernel's) |
| `sctp_delayed_sack` | bool | POSIX over SCTP: whether delayed SACK stays on (default false, off) |
| `allowed_peers` | vector<string> | POSIX over TCP and SCTP, RAN: literal addresses a dApp may connect from (default empty, any) |
| `maximum_associations` | size_t | POSIX, RAN: most dApps connected at once (default 0, unlimited) |
| `encoding` | EncodingFormat | ASN1, JSON, or PROTOBUF |
| `connect_timeout_ms` | uint32_t | Connect timeout (ms) |
| `recv_timeout_ms` | uint32_t | Receive timeout (ms) |
| `send_timeout_ms` | uint32_t | Send timeout (ms) |
| `dapp_idle_timeout_s` | uint32_t | RAN: seconds without a message from a dApp that holds no subscription before it is released and removed (default 1800, 0 never). Only what the dApp sends counts; the time also restarts when its last subscription runs out. In the C API, `e3_config_t` has `dapp_idle_timeout_s` and the flag `set_dapp_idle_timeout`, since 0 is a legitimate value |
| `subscribed_dapp_idle_timeout_s` | uint32_t | RAN: the same for a dApp that holds a subscription (default 0, never, as Aerial and OCUDU). A POSIX RAN removes a dApp whose connection closes in any case; set this on ZeroMQ to remove a subscribed dApp that has gone away. Also in the C API's `e3_config_t`, where 0 is the default |
| `dapp_id_hold_s` | uint32_t | RAN: seconds the id of a removed dApp stays unused before a new dApp gets it (default 60, as OCUDU; 0 reuses it at once). A new dApp gets the lowest id that is neither in use nor held. In the C API, `e3_config_t` has `dapp_id_hold_s` and the flag `set_dapp_id_hold`, since 0 is a legitimate value |
| `dapp_restore_grace_s` | uint32_t | RAN: seconds the dApp id and the subscription ids of a dApp whose POSIX or io_uring connection closed without a release are kept for its return (default 10, as OCUDU; 0 is off). A setup with the same `dAppInstance` in that time gets the same dApp id, and a subscription request equal to one the dApp held gets the same subscription id. A setup with the `dAppInstance` of a registered dApp removes that dApp and closes its connection. In the C API, `e3_config_t` has `dapp_restore_grace_s` and the flag `set_dapp_restore_grace` |
| `reconnect_interval_ms` | uint32_t | dApp: milliseconds between attempts to register again after a release, a lost link or a failed setup (default 1000, 0 never). The new session has no subscriptions, and a new dApp id unless the RAN gives back the old one (see `dapp_restore_grace_s`) |
| `receive_buffer_size` | size_t | Receive buffer size (bytes) |
| `send_buffer_size` | size_t | Send buffer size (bytes) |
| `io_threads` | size_t | Number of I/O threads |
| `log_level` | int | Logging level (0=none .. 5=trace) |

### ServiceModel

Interface for implementing custom service models.

| Method | Description |
|--------|-------------|
| `name()` | SM name (e.g., "KPM") |
| `version()` | SM version number |
| `ran_function_id()` | RAN function ID served by this SM |
| `telemetry_ids()` | Telemetry identifiers provided by the SM |
| `control_ids()` | Control identifiers accepted by the SM |
| `ran_function_data()` | Optional opaque bytes included in SetupResponse |
| `granted_periodicity(requested_us)` | Optional: the least time between two indications the SM keeps for a subscription, reported in the SubscriptionResponse. Absent by default. A C Service Model sets it with `e3_service_model_set_granted_periodicity_cb()` before registering |
| `init()` | Initialize the SM (register callbacks) |
| `destroy()` | Destroy the SM and release resources |
| `start()` | Start SM processing (on first subscription) |
| `stop()` | Stop SM processing (on last unsubscription) |
| `is_running()` | Check if SM is currently running |

## Directory Structure

```
libe3/
├── CMakeLists.txt           # Main build configuration
├── README.md                # This file
├── LICENSE                  # Apache 2.0 license
├── VERSION                  # Version file (used by CMake)
├── build_libe3              # Build script
├── cmake/
│   ├── libe3Version.cmake   # Version configuration
│   ├── libe3_version.hpp.in # Version header template
│   └── ...                  # Other CMake modules
├── include/
│   └── libe3/
│       ├── libe3.hpp        # Umbrella header
│       ├── types.hpp        # Type definitions
│       ├── e3_agent.hpp     # Main facade
│       ├── e3_connector.hpp # Transport interface
│       ├── e3_encoder.hpp   # Encoder interface
│       ├── e2sm_dapp*.h*    # E2SM-DAPP codec (C++ and C APIs)
│       └── ...
├── docs/e2sm-dapp/          # E2SM-DAPP specification
├── tools/wireshark/         # Wireshark dissector for E3 traffic (see tools/wireshark/README.md)
├── messages/
│   ├── asn1/                # ASN.1 definitions
│   │   └── e2sm_dapp/       # E2SM-DAPP grammar
│   └── CMakeLists.txt       # ASN.1 build config
├── src/
│   ├── core/                # Core implementations
│   ├── connector/           # Transport implementations
│   └── encoder/             # Encoder implementations
├── tests/                   # Unit tests
└── examples/                # Example applications
```

## Versioning

The library version is managed via the `VERSION` file in the project root. During compilation, CMake reads this file and generates `libe3/version.hpp` with the version macros:

```cpp
#include <libe3/libe3.hpp>

// Access version information
const char* ver = libe3::version();  // e.g., "0.0.1"

int major, minor, patch;
libe3::version(major, minor, patch);  // e.g., 0, 0, 1
```

## Contributing

Contributions are welcome! Please see [CONTRIBUTING.md](CONTRIBUTING.md) for guidelines.

## Documentation

The full API reference is automatically generated with [Doxygen](https://www.doxygen.nl/) and published to GitHub Pages on every release. See [docs/utilities/latrec.md](docs/utilities/latrec.md) for the latency-recording (`latrec`) guide: the mechanism, the clock model, ring naming/sizing, the stage catalog, and the capture-to-CSV workflow. The two loops the stage catalog measures are described in [docs/control-loops/path-a-e3-loop.md](docs/control-loops/path-a-e3-loop.md) (E3 only) and [docs/control-loops/path-b-e2-e3-loop.md](docs/control-loops/path-b-e2-e3-loop.md) (the full E2-E3 loop). The E2SM-DAPP service model, which carries that loop over E2, is specified in [docs/e2sm-dapp/README.md](docs/e2sm-dapp/README.md). The E3 Application Protocol is specified in [docs/e3ap/README.md](docs/e3ap/README.md), and the Spectrum and L1-KPM service models in [docs/e3sm/README.md](docs/e3sm/README.md). Each specification has a Word edition in the O-RAN format. See [docs/interop.md](docs/interop.md) for what pairs with OAI, Aerial and OCUDU, the JSON libe3 speaks, the field contracts where peers differ (the `periodicity` unit, for one), and the change ledger.

🔗 **[https://wineslab.github.io/libe3/](https://wineslab.github.io/libe3/)**

To build the documentation locally:

```bash
# Install Doxygen and Graphviz (Ubuntu)
sudo apt-get install doxygen graphviz

# Build docs (output will be in build/docs/html/)
./build_libe3 --docs

# Open in browser
xdg-open build/docs/html/index.html
```

## Python Bindings (SWIG)

libe3 ships an optional SWIG-generated Python binding so the same C++ library can back Python dApp clients. It is **off by default** — enable it with `-DLIBE3_ENABLE_SWIG=ON`:

```bash
# Install SWIG and Python development headers (Ubuntu)
sudo apt-get install -y swig python3-dev

# Install libe3 first (see "Installing libe3"), then the binding, in a virtual environment
pip install libe3py            # or, from this checkout: pip install .
python3 -c "import libe3py; print('libe3py OK', libe3py.__version__)"

# Or, build only (no install) and run the smoke test (CTest label "swig")
cmake -S . -B build -DLIBE3_ENABLE_SWIG=ON
cmake --build build --target libe3py -j $(nproc)
PYTHONPATH=build/swig python3 tests/test_swig_smoke.py
```

The module exposes two layers: a backwards-compatible minimal `E3Agent` view, and
the full **`DAppSession`** dApp seam — a complete lifecycle (`start` /
`wait_for_setup` / `subscribe` / `send_control` / `release` / `stop`) plus a
**batched, lock-free inbound queue** drained via `poll_events(max_batch,
timeout_ms)`, designed for the sub-millisecond / high-throughput E3AP path
(GIL released during blocking calls). SM payloads cross as native `bytes`;
per-SM encoding stays in Python so existing Python SM implementations work
unchanged. The binding is built by pip against the installed libe3 (`python/CMakeLists.txt`), links it
statically, and refuses an installed libe3 of another version.

See **[`swig/README.md`](swig/README.md)** for the architecture, rationale, and a
full Python usage example, and [`swig/e3_dapp_session.hpp`](swig/e3_dapp_session.hpp)
for the documented API.

## License

This project is licensed under the Apache License 2.0 - see the [LICENSE](LICENSE) file for details,
and [NOTICE](NOTICE) for the attribution that redistributors are required to carry.

## Citing libe3

If you use libe3, or derive a protocol definition or an implementation from it, please cite it.
See [CITATION.cff](CITATION.cff), or use the "Cite this repository" button on GitHub. The paper
reference will be added here once it is published. This is a request, not a condition of the license.

## Acknowledgments

- Based on the original E3AP implementation in OpenAirInterface by Andrea Lacava - Northeastern University
- The E3AP is a protocol inspired by O-RAN E2AP design patterns with due extensions for dApp-xApp management and synch
- The code rationale and architecture is partially insipired by the e2sim and ns-O-RAN projects

This work has been partially supported by OUSD(R&E) through Army Research Laboratory Cooperative Agreement Number W911NF-24-2-0065.
