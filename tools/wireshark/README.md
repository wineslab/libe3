# Wireshark dissector for E3

`e3ap.lua` makes Wireshark show libe3's E3 traffic as decoded messages instead of bytes: the
message type, the identifiers, the timestamp, every field, and, when you say which service model
a RAN function speaks, the fields inside the payloads.

```
E3 Application Protocol (APER)
    Message type: indicationMessage
    id: 7
    msg: indicationMessage
        indicationMessage
            dAppIdentifier: 1
            ranFunctionIdentifier: 1
            protocolData: c029c06553f1000003616263
                Service model simple: Simple-Indication
                    data1: 41
                    timestamp: 1700000000
                    payload: 616263 ("abc")
```

| | Supported |
|---|---|
| Links | ZMQ over TCP (ZMTP 3.x), POSIX over TCP (4-octet length prefix, 1..262144), SCTP (PPID `0x00E3A001`) |
| Encodings | APER, JSON, Protobuf |
| Payloads | service models, by RAN function identifier (see below) |

Not supported: IPC links (unix sockets) without a relay, fragmented payloads (OCUDU only), and
service models you have not generated a table for.

## Requirements

Wireshark with **Lua 5.3 or later**. The official Wireshark 4.4 builds for macOS and Windows have
it. Check yours:

```sh
tshark -v | grep -i lua      # needs "Lua 5.3" or "Lua 5.4"
```

Some Linux packages are built with Lua 5.2 (Ubuntu 24.04's Wireshark 4.2 is). The dissector uses
64-bit integers, because an E3 timestamp is nanoseconds since 1970 and does not fit in a Lua 5.2
number, so it does not load there. Use the official build, or a distribution that links Lua 5.3+.

## Install

Copy `e3ap.lua` and the `schema/` folder into a Wireshark plugin folder, keeping them together:

```sh
# Linux and macOS
mkdir -p ~/.local/lib/wireshark/plugins/e3ap
cp -R e3ap.lua schema ~/.local/lib/wireshark/plugins/e3ap/
# Windows: %APPDATA%\Wireshark\plugins\e3ap\
```

Wireshark > About > Folders > "Personal Lua Plugins" shows the exact folder. Restart Wireshark.
To try it without installing: `tshark -X lua_script:e3ap.lua -r captures/e3ap_aper_posix.pcap`.

Open anything in [captures/](captures/) to see a correct decode (`e3ap_aper_libzmq_real.pcap` was
recorded from real libzmq sockets).

## Use

Display filters work on every field: `e3ap.type == "indicationMessage"`,
`e3ap.msg.setupRequest.dAppName`, `e3ap.msg.subscriptionRequest.telemetryIdentifierList.item == 2`.
The paths follow the grammar; Protobuf fields are under `e3ap.pb.`, with the proto field names.

Preferences, under Edit > Preferences > Protocols > E3AP:

| Preference | What it does |
|---|---|
| Encoding | APER (default), JSON or Protobuf. **APER and Protobuf cannot be told apart on the wire**, because libe3 sends no format marker. JSON is detected from the text whatever you set. A wrong choice gives a "malformed" PDU, not a crash. |
| TCP link | Auto-detect (default), ZMQ or POSIX. Auto looks for the ZMTP greeting that opens every ZMQ connection. |
| TCP ports | `9990,9991,9999`: setup, dApp to RAN and RAN to dApp for ZMQ; 9990 for POSIX TCP. |
| RAN function to service model | `1=spectrum,2=l1_kpm`. The wire carries the RAN function identifier but not the name of its service model, so this is how Wireshark knows. |
| Default service model | Used for identifiers not in the table. |

SCTP is recognized by its payload protocol identifier, and, for a sender that stamps no PPID (the
spec lets a receiver accept 0 on stream 0), by SCTP port 9990. Another port: use *Analyze > Decode
As* or add it to *TCP ports*.

### Which socket is which (ZMQ)

libe3's agent binds three ZMQ sockets; the dApp connects to them.

| Port | Agent socket | dApp socket | Carries |
|---|---|---|---|
| 9990 | REP | REQ | the setup request and its response, nothing else |
| 9999 | SUB | PUB | dApp to RAN: subscription request and delete, dApp control action, dApp report, release |
| 9991 | PUB | SUB | RAN to dApp: subscription response, indication, xApp control action, control response |

The direction of a message is the port and the packet direction; the message type does not say.

## Capturing

E3 on a network interface is visible to Wireshark. Capture on the interface or on loopback:

```sh
sudo tcpdump -i lo0 -w e3.pcap 'tcp port 9990 or tcp port 9991 or tcp port 9999'   # macOS loopback
sudo tcpdump -i lo  -w e3.pcap 'port 9990 or port 9991 or port 9999'               # Linux loopback
```

In a Kubernetes pod the gNB and the dApp share a network namespace, so a capture on `lo` inside
either container sees both. That needs `tcpdump` and the `NET_RAW` capability in the container.

**IPC links** (`ipc:///tmp/dapps/...`, `/tmp/dapps/e3`) never touch a network interface. A relay
that turns the socket into loopback TCP makes them visible, with no change to libe3 (this is the
route; it has not been verified against libe3 here):

```sh
socat TCP-LISTEN:55000,reuseaddr,fork UNIX-CONNECT:/tmp/dapps/e3 &     # the agent's socket
socat UNIX-LISTEN:/tmp/dapps/e3-proxy,fork TCP-CONNECT:127.0.0.1:55000  # point the dApp here
```

For ZMQ over IPC that works, because ZMTP frames itself. The POSIX IPC link is `SOCK_SEQPACKET`,
which keeps message boundaries that TCP does not; an APER PDU does not delimit itself, so the
decode is reliable only when each PDU reaches TCP in its own segment. If it is not, switch the link
to TCP for the capture.

## What it will not tell you

- **OCUDU's additions.** The dissector follows libe3's grammar. A PDU from an OCUDU build with
  fields added after an extension marker decodes up to those fields, and the unknown additions are
  skipped and counted on the item. OCUDU's `ControlResponse` is not byte-compatible with libe3's
  (three optional bits against six, see `docs/interop.md`) and will not decode.
- **Service models** appear only when mapped (preference above) and when a table exists for them.

## Service-model tables

`schema/sm_<name>.lua` describes one service model. `sm_simple.lua` ships. To decode another,
generate its table from its grammar, naming which E3AP field carries which of its types in
`sm_sources.json`:

```sh
pip install asn1tools protobuf         # build time only; Wireshark users need neither
tools/wireshark/gen_schema.py sm tools/wireshark/sm_sources.json \
    --root libe3=/path/to/libe3 --root oai=/path/to/openairinterface5g \
    --out-dir tools/wireshark/schema --only spectrum l1_kpm
```

`sm_spectrum.lua` and `sm_l1_kpm.lua` are not in the repository. Generate them as above from an
openairinterface5g checkout.

## Keeping it current

`schema/e3ap_aper.lua` and `schema/e3ap_pb.lua` are generated from
`messages/asn1/V1/e3ap-1.0.0.asn1` and `messages/proto/V1/e3ap-1.0.0.proto`. After a grammar
change:

```sh
tools/wireshark/gen_schema.py aper messages/asn1/V1/e3ap-1.0.0.asn1 tools/wireshark/schema/e3ap_aper.lua --root E3-PDU
tools/wireshark/gen_schema.py proto messages/proto/V1/e3ap-1.0.0.proto tools/wireshark/schema/e3ap_pb.lua --root E3Pdu
```

`tests/check_schema_fresh.sh` fails when the tables are stale. The interpreter in `e3ap.lua`
knows APER's rules, not the messages, so most grammar changes need no change to it. A grammar
feature it does not implement (an extensible `SIZE`, version brackets) makes the generator stop.

## Tests

```sh
pip install asn1tools protobuf pyzmq   # and protoc, tshark
tools/wireshark/tests/run_tshark_tests.sh
OAI_DIR=/path/to/openairinterface5g tools/wireshark/tests/run_tshark_tests.sh   # + spectrum, l1_kpm
```

Every vector is put on each link (POSIX, SCTP, ZMQ) and decoded by `tshark`. The fields are
compared with an independent decoder: `asn1tools` for APER, the protobuf library for Protobuf.
Service-model payloads are encoded by `asn1tools` and the protobuf library too. A relay records
real libzmq sockets. Damaged PDUs must be flagged, not crash the dissector.

`make_vectors.py` rewrites `vectors/` (APER from `tests/test_asn1_golden.cpp`, JSON from the Aerial
fixtures, Protobuf from the APER ones), and `make_captures.py` rewrites `captures/`.
