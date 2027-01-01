# Interoperability

libe3 aims to steer the development of E3AP and to keep the RAN stacks aligned with each other, not
only with libe3. In practice:

- The grammar in this repository (`messages/asn1/V1/e3ap-1.0.0.asn1`) is the reference. JSON and
  Protobuf follow it.
- A change to the wire, or to anything a peer can observe, gets a row in the ledger below and a test
  or fixture, in the same PR.
- Where Aerial and OCUDU pull in different directions, libe3 says here which way it goes and why.
  Where libe3 differs from both, it says so too.
- A wire that OAI already runs is not changed without a ledger row that says who has to rebuild.

So far libe3 has moved toward its peers on identifier ranges, setup strings, size bounds, the
`periodicity` range and JSON nesting (see the ledger). It kept two things where OCUDU differed, and
gives the reasons below: the timestamp stays in the root of the envelope, and `E3-ResponseCode` stays
closed. At `6ec72045`, OCUDU's E3AP grammar is libe3's grammar with OCUDU's additions after each
extension marker, so it has both. The sections Aerial and OCUDU say what each stack should change to
meet libe3 and the other.

What a libe3 program can expect from other E3 implementations, and a ledger of every change that
touched the wire or a peer-visible behavior. This page is the place to look first when libe3 and
another stack disagree.

The peers:

- **OAI**: the OpenAirInterface E3 agent and the dApp library.
- **Aerial**: NVIDIA `aerial-sample-apps` (dApps v1.2.1, `aed8e997`) and its agent in
  `aerial-cuda-accelerated-ran` (Release 26.2.1, `1d15a7ec`).
- **OCUDU**: the OCUDU dApp platform (DeepSig, `6ec72045`, 2026-11-30).

A statement that names another commit was read at that commit.

The open differences are tracked in [#209](https://github.com/wineslab/libe3/issues/209), one issue
each. It continues [#84](https://github.com/wineslab/libe3/issues/84). This page does not copy them;
it says what is settled and what changed.

How sure a statement is:

- **CI** means a test in this repository runs it, libe3 to libe3.
- **Source** means it was read from the other project's code at the commit above, or at the commit
  the statement names, and has not been run.
- **Not run** means nobody has tried it.

No peer is run in CI. What CI does check is messages the peers wrote, and the bytes libe3 writes
(see Conformance fixtures below); every other cell that names OAI, Aerial or OCUDU is *Source* or
*Not run*.

## What pairs with what

| Peer | Link and transport | Encoding | libe3 role against it | Status |
|---|---|---|---|---|
| libe3 | ZMQ or POSIX, over IPC or TCP | ASN.1 | either | CI (`E2E dApp Integration`, `E2E Topologies`) |
| libe3 | POSIX over SCTP | ASN.1 | either | `test_role_pair_sctp` and the SCTP cases of the connector tests, on a host with the sctp kernel module; CI (`E2E dApp Integration`, POSIX and io_uring over SCTP) |
| libe3 | io_uring (the POSIX wire), over IPC, TCP or SCTP, against itself and against POSIX in both directions | ASN.1 | either | the POSIX connector and pair tests run again with `--link uring` and mixed (`*_uring`, `*_uring_ran_posix_dapp`, `*_posix_ran_uring_dapp` in CTest), `test_uring_connector`; CI (`E2E dApp Integration`, uring cells) |
| libe3 | ZMQ or POSIX, over IPC or TCP | JSON, Protobuf | either | CI unit and equivalence tests; the live example runs are manual |
| Aerial | ZMQ | JSON | dApp | CI for the messages: all 18 examples that Aerial published with dApps v1.2.1 (`aed8e997`) decode. Source for the rest |
| OCUDU | SCTP, and libe3's ZMQ link | ASN.1 (APER) or Protobuf | dApp | Source. SCTP is off by default in libe3 (`LIBE3_ENABLE_SCTP`); libe3's SCTP tests skip on a host without the sctp kernel module. OCUDU's grammar is libe3 0.6.0's with OCUDU's additions after each extension marker (`schemas/e3/e3ap-shared-1.0.0.asn1`); libe3's grammar has not changed since 0.6.0. OCUDU records runs of libe3 0.6.0's dApp against its agent over both links (`tests/interop/libe3/README.md`); libe3 has not run them |
| OAI | ASN.1 or JSON, chosen at runtime by the `encoding` option of the gNB's E3 configuration (`asn1`, `json` or `protobuf`) | Same | OAI runs the RAN side, libe3 the library underneath | Source. Upstream OAI accepts only `libe3>=0.0.10, <0.2.0`, so it needs a rebuild for anything since 0.2.0 |

A libe3 RAN agent serves one link and one encoding, set in its `E3Config`
([#85](https://github.com/wineslab/libe3/issues/85)). Agents with different configurations can run at
the same time, each with its own ports or endpoints and `ran_identifier`: the multi-RAN topology job
in CI runs two this way. A RAN that has peers on different links or encodings, such as Aerial (ZMQ,
JSON) and OCUDU (SCTP, ASN.1), creates one agent for each. That wiring belongs to the RAN
application, not to the library, and a peer uses the agent set up for it. Mixed links in one RAN have
not been run ([#81](https://github.com/wineslab/libe3/issues/81)). The POSIX and the io_uring link are
not mixed links in this sense: they are one wire, and a RAN of either serves a dApp of either.

Defaults when nothing is set: ZeroMQ uses the setup, subscriber and publisher ports 9990, 9999 and
9991 and the IPC endpoints `/tmp/dapps/setup`, `dapp_socket` and `e3_socket`. The POSIX link uses one
port, 9990, and one IPC endpoint, `/tmp/dapps/e3` (`E3Config` in `include/libe3/types.hpp`).

## JSON as libe3 speaks it

Written by `src/encoder/json_encoder.cpp`.

**Envelope.** Every message is one flat JSON object with `type`, `id` and `timestamp`, then the
message's own members at the top level. A message with a nested `data` wrapper is refused. `type` is
the PDU name in camel case: `setupRequest`, `setupResponse`, `subscriptionRequest`,
`subscriptionDelete`, `subscriptionResponse`, `indicationMessage`, `dAppControlAction`, `dAppReport`,
`xAppControlAction`, `releaseMessage`, `controlResponse`.

**Key names** follow the ASN.1 field names: `dAppIdentifier`, `ranFunctionIdentifier`,
`telemetryIdentifierList`, `controlIdentifierList`, `subscriptionTime`, `periodicity`,
`subscriptionId`, `requestId`, `responseCode` (`"positive"` or `"negative"`), `sequenceId`,
`controlIdentifier`, `controlOutcome` (nested like `actionData`), `requestAck` (on a control, written
only when true).

**Opaque payloads are nested JSON, not hex.** `ranFunctionData`, `protocolData`, `actionData` and
`reportData` carry a JSON object or array. Anything else, an empty payload included, fails to encode
with `ENCODE_FAILED`. Before [#118](https://github.com/wineslab/libe3/pull/118) the first,
third and fourth were hex strings; see the ledger.

**Granted values.** A subscription response carries `telemetryIdentifierList`,
`controlIdentifierList`, `ranFunctionIdentifier` and `periodicity` when the RAN reports them.
Absent means not reported; an empty list means none granted. libe3 also reads
`telemetryGrantedList` and `controlGrantedList` as aliases: Aerial's dApps v1.1.0 (`99b10eb`) used
those names. At `aed8e997` and `1d15a7ec`, Aerial writes `telemetryIdentifierList` and
`controlIdentifierList`. The `periodicity` of a response is
the least time the RAN keeps between two indications of the subscription, in microseconds: Aerial's
agent returns the value it was asked for and skips an indication that comes sooner, and a libe3 Service
Model says what it keeps. A libe3 RAN does not echo the request, so a response without
`periodicity` means the RAN did not say, not that it keeps none. `ranFunctionIdentifier` is for
information and a dApp already has it from its own request. OCUDU's response carries both, and its
`periodicity` is the interval it applies (`describe()`, `lib/dapp/e3/e3ap_sctp_server.cpp` L1500 to
L1507).

**The `timestamp` key** is written on every message. It is not in Aerial's schema. Aerial's parsers
read by key, so it is expected to be ignored (not run).

## Field contracts

Where one field means different things to different peers. Add a row when a field is settled.

| Field | libe3 | Aerial | OCUDU |
|---|---|---|---|
| `periodicity` unit | microseconds | microseconds | microseconds |
| `periodicity` range | 0 to 60000000 over ASN.1; any `uint32` over JSON and Protobuf | 0 and up, no maximum | 0 to 60000000 |
| `periodicity` 0 | every event | as fast as possible, every SRS slot | every event |
| `periodicity` default when unset | the Service Model's own rate | 100000 | the default of each stream |
| `periodicity` in a subscription response | the least time the Service Model keeps between two indications, when it says so; absent otherwise | the requested value (100000 when none), which the agent also uses as a gate | the interval the RAN function applies |
| dApp id and subscription id | 1..65535; the RAN hands out the lowest free one. A dApp id stays unused for `dapp_id_hold_s` (default 60 s) after its dApp goes away ([#188](https://github.com/wineslab/libe3/issues/188)). A dApp that returns with its `dAppInstance` within `dapp_restore_grace_s` (default 10 s) after its link closed gets its ids back ([#189](https://github.com/wineslab/libe3/issues/189)) | counts up from 1, no cap, never reused | 1..65535, one pool for every peer; a never-used dApp id first, then the one freed longest ago, 60 s after it was freed at the earliest. Subscription ids are counted for each dApp. A dApp that returns with its `dAppInstance` within `restore_grace` (10 s) gets its ids back |
| Message id | 1..4294967295; a peer's id in a setup request is echoed unless it is 0 | one counter from 1, shared by every message type | 1..4294967295 |
| Setup names (`dAppName`, `vendor`, `ranIdentifier`) | `OCTET STRING`, 1..64 bytes over ASN.1; any length over JSON and Protobuf | JSON string | `OCTET STRING`, 1..64 bytes |
| Setup versions (`e3apProtocolVersion`, `dAppVersion`) | `OCTET STRING`, 1..32 bytes over ASN.1; any length over JSON and Protobuf | JSON string | `OCTET STRING`, 1..32 bytes |
| Telemetry and control id lists | 0..256 entries over ASN.1; any length over JSON and Protobuf | JSON array, no limit | 0..256 entries |
| `ranFunctionData` | 1..262144 bytes on the wire over ASN.1, limited to 1..32768 | JSON array or object, no limit | 1..262144 bytes |
| RAN functions in a setup response | 0..64 over ASN.1; the RAN refuses to register a 65th | JSON array, no limit | 0..64 |
| `subscriptionTime` | 0..86400 seconds over ASN.1, any `uint32` over JSON and Protobuf; 0 or absent is no limit. The RAN removes the subscription when the time is up and sends nothing; the dApp forgets it too, counted from the response | Seconds, no maximum; 0 is no limit. The agent removes the subscription within a second of its time and sends nothing; the dApp manager forgets it on its own clock | 0..86400 seconds; 0 or absent is no limit. The agent removes the subscription when the time is up, counted from admission, and sends nothing |
| `timestamp` in the `E3-PDU` | In the root, before the message: `{ id, timestamp OPTIONAL, msg, ... }`. Nanoseconds on the realtime clock | None in the schema; libe3's key is expected to be ignored | In the root, as libe3 has it. Stamps only peers whose setup request carried one |

The OCUDU column was read at `6ec72045`: the grammar `schemas/e3/e3ap-shared-1.0.0.asn1`, the
agent `lib/dapp/e3/e3ap_sctp_server.cpp` and `include/ocudu/dapp/e3/e3ap_protocol.h`.

libe3 keeps the timestamp in the root of the envelope ([#114](https://github.com/wineslab/libe3/issues/114)).
That is the layout OAI runs. OCUDU's grammar at `6ec72045` has it there too (L288 to L290).

At `6ec72045`, OCUDU reads `periodicity` as microseconds, 0..60000000, as libe3 and Aerial do
(`e3ap_protocol.h` L325 to L327; [#98](https://github.com/wineslab/libe3/issues/98)).

At `6ec72045`, OCUDU ends a subscription when its `subscriptionTime` runs out, counted from admission
(`e3ap_sctp_server.cpp` L1466 to L1467 and L1703 to L1716;
[#95](https://github.com/wineslab/libe3/issues/95)). All three RANs end a subscription on time.

No RAN tells the dApp when a subscription runs out. The only message that could,
`E3-ReleaseMessage`, carries just a `dAppIdentifier`, so it ends the whole session and cannot name one
subscription; Aerial's agent sends it only to a dApp that has been idle for 1800 s with no subscription.
A dApp that sent a time knows when the RAN will let go. libe3's dApp keeps its own deadline, counted from
the response, so it is never earlier than the RAN's and a dApp that renews the moment it passes
always reaches the RAN after the old subscription is gone. Aerial's manager counts from the request
instead. A libe3 RAN answers a delete for a subscription that has run out `negative`, as it does
for any unknown subscription.

## RAN function ids

A function entry in the setup response carries `ranFunctionIdentifier`, the telemetry and control id
lists and an opaque `ranFunctionData`. It has no name and no version, so on the wire the id is the only
thing that says which service model a function is. libe3 does not interpret it.

| Id | Service model | Served by |
|---|---|---|
| 1 | Spectrum | OAI |
| 2 | NVIDIA L1 KPM | Aerial's agent, which accepts no other id, and OAI, whose L1 KPM is built to be wire-compatible with it and advertises a subset of the telemetry ids (1, 4, 5 and 6 of Aerial's 25) |
| 10, 11 | Telemetry, management (`OCUDU-TELEMETRY-SM`) | OCUDU |

Id 2 is one service model on both stacks, not two that happen to share a number, so a dApp written for
Aerial connects to OAI unchanged. The agreement lives in the two codebases, not in the protocol:
nothing on the wire says "NVIDIA L1 KPM, version 1", and libe3 cannot check it. OCUDU's entry has an
optional `ranFunctionName` and `ranFunctionVersion` for this. libe3's has neither, and
`RanFunctionDefinition::sm_name` and `sm_version` are declared but never sent. Carrying a name and
version would let a dApp verify the id, and tell apart two services that pick the same number later.
It is not done; [#87](https://github.com/wineslab/libe3/issues/87) records it. Until then a dApp should
treat an id as an agreement with the RAN's vendor, not as something it can verify.

All rows are *Source*, not tested: OCUDU at dApp platform `38fc00bb526c`, Aerial and OAI at the commits
cited on [#87](https://github.com/wineslab/libe3/issues/87). The telemetry ids OAI advertises are as
stated there.

## Conformance fixtures

What CI checks against messages or bytes that did not come from the code under test. Added in
[#102](https://github.com/wineslab/libe3/issues/102).

**libe3, reference vectors.** `tests/vectors/e3ap-1.0.0.json` is the set of E3AP vectors that
libe3 publishes for its peers ([#200](https://github.com/wineslab/libe3/issues/200)). It gives 26
E3-PDUs, from `tests/e3ap_golden_pdus.hpp`, as the APER octets, the Protobuf octets and the JSON
text that libe3's encoders write. Every vector has APER and Protobuf octets. JSON carries a payload
only as nested JSON, so the eight PDUs with raw payloads have no JSON text, and six PDUs with JSON
payloads give every message type a JSON form. `test_e3ap_vectors` checks every encoder of the build
against the file and every JSON text against the JSON Schema. A change of the octets of a vector
is a wire change and needs a ledger row. `tests/vectors/README.md` says how a peer uses the file and how to regenerate
it.

**Aerial, JSON.** `tests/fixtures/aerial/e3_message_examples.json` is NVIDIA's own example file,
copied unchanged from aerial-sample-apps `aed8e997` (dApps v1.2.1; `tests/fixtures/README.md` says how
to update it). `tests/test_interop_aerial.cpp` decodes all 18 messages in it and re-encodes each. They
cover nine of libe3's twelve message types; Aerial publishes no `dAppReport`, `xAppControlAction` or
`controlResponse`. The differences the test pins, so neither side can change them silently:

- Aerial sends no `timestamp`; libe3 reads it as 0 and writes one.
- A negative reply carries a free-text `message`, and a negative setup response has no
  `ranIdentifier`; libe3 reads the text as `detail` and writes `detail`, with a `cause`, never
  `message`, and reads the missing identifier as empty.
- An indication carries a `subscriptionId` and a `messageAck` a `dAppIdentifier`; libe3 reads neither.
- `ranFunctionData` is a JSON array in Aerial's setup response; libe3 keeps it as it came.

**libe3, ASN.1.** `tests/test_asn1_golden.cpp` pins the APER bytes of the PDUs of
`tests/e3ap_golden_pdus.hpp`, at least one per message type, in the shape OCUDU keeps (id 42, timestamp 1756800000123456789), so OCUDU can re-pin against them. A change to
those bytes is a wire change and needs a ledger row. The same file checks that the 11 PDUs OCUDU
recorded from libe3 0.1.3 are refused with `DECODE_FAILED`. It pins `controlResponse` at index 11 and
`requestAck` on both controls, and every earlier vector, the ack's included, keeps its bytes.

Not covered: anything from OAI, any live Aerial or OCUDU agent, and octets written by OCUDU's own
codec, which OCUDU does not publish.

## When the RAN goes away

What a libe3 dApp sees, and what each peer does to cause it. Added in
[#120](https://github.com/wineslab/libe3/pull/120), extended for a libe3 RAN and for the dApp's retry
by [#93](https://github.com/wineslab/libe3/issues/93) and [#121](https://github.com/wineslab/libe3/issues/121).

| Peer | What it does | What the libe3 dApp reports |
|---|---|---|
| Aerial | Sends a `releaseMessage` naming the dApp, for example after 1800 s idle | `RELEASED_BY_RAN` |
| OCUDU | Sends a release to a dApp that completed setup before it closes the association for being idle (30 s with no subscription), and to every such dApp when its agent stops. Closes without one for a setup timeout, a bad PDU or a peer without a role ([#192](https://github.com/wineslab/libe3/issues/192); [`release_and_close`](https://gitlab.com/ocudu/work_groups/wg2_ai_ran/ocudu-dapp-platform/-/blob/6ec7204510d954beff2d91bcc8281379b4161c12/lib/dapp/e3/e3ap_sctp_server.cpp#L1050-1059), [idle association](https://gitlab.com/ocudu/work_groups/wg2_ai_ran/ocudu-dapp-platform/-/blob/6ec7204510d954beff2d91bcc8281379b4161c12/lib/dapp/e3/e3ap_sctp_server.cpp#L2580-2592), [`stop()`](https://gitlab.com/ocudu/work_groups/wg2_ai_ran/ocudu-dapp-platform/-/blob/6ec7204510d954beff2d91bcc8281379b4161c12/lib/dapp/e3/e3ap_sctp_server.cpp#L2799-2818), read at `6ec72045`) | `RELEASED_BY_RAN` for an idle close and a stop, `CONNECTION_LOST` for the others |
| libe3 | Sends a `releaseMessage` naming a dApp with no subscription that sent nothing for `dapp_idle_timeout_s` (default 1800 s, 0 never), then removes it. A dApp that holds a subscription is kept, unless `subscribed_dapp_idle_timeout_s` is set (default 0, never). Also sends one to every registered dApp when `stop()` runs, and waits up to 500 ms for them to leave | `RELEASED_BY_RAN` |
| Any | Socket closed, link failed, ZMQ heartbeat missed | `CONNECTION_LOST` |

A libe3 RAN counts only what the dApp sends. An indication sent to a dApp that is gone looks the same as
one sent to a dApp that is there. As on Aerial and OCUDU, a dApp that holds a subscription is not
released for being quiet: a dApp that subscribes and then only listens stays
([#190](https://github.com/wineslab/libe3/issues/190)). A dApp with no subscription is released after
`dapp_idle_timeout_s` without a message from it, counted from its last message or from the end of its
last subscription. A POSIX RAN (TCP, SCTP, IPC) also removes a dApp at once when its connection closes
without a release, with nothing sent, there is nobody to send to. ZeroMQ cannot tell its peers apart,
so there a subscribed dApp that has gone away stays, with its Service Models running, until the RAN
stops, unless the RAN sets `subscribed_dapp_idle_timeout_s`.

A POSIX RAN ties a dApp id to the connection of the setup request it answered with that id. A later
message that names the id on another connection (a release, a subscription delete, a control, a
report) is dropped with a warning and does not count as a message from the dApp, so one dApp can no
longer end or control another. The tie is made at setup, so a dApp that crashes before it sends
anything else is removed as soon as its connection closes, not left to the idle time.

After a release, a lost link, or a setup that no RAN answered or that the RAN refused, a libe3 dApp
registers again by itself every `reconnect_interval_ms` (default 1000, 0 never) until the RAN
answers, as Aerial's manager does. The new session has none of the old subscriptions, and a new
dApp id unless the RAN gives the old one back (see below): the application subscribes again, and
learns that the dApp is back from the setup response handler. A dApp that sent its own `release()` gets no event when the RAN then closes and is
not registered again; nor is one that called `stop()`.

A libe3 dApp presents the same `dAppInstance` at every setup of its agent, and a libe3 RAN puts a
`ranInstance` that it makes again at every `start()` in each positive setup response. When the
`ranInstance` of a setup differs from the one of the previous setup, the RAN restarted: the dApp logs
a warning and calls its RAN-restart handler (`E3_EVENT_RAN_RESTARTED` in the Python bindings) before
the setup response handler ([#187](https://github.com/wineslab/libe3/issues/187)). OCUDU at
`6ec72045` puts a `ranInstance` only in a positive response to a dApp that sent `capabilities`
([`e3ap_sctp_server.cpp` L1180 to L1211](https://gitlab.com/ocudu/work_groups/wg2_ai_ran/ocudu-dapp-platform/-/blob/6ec7204510d954beff2d91bcc8281379b4161c12/lib/dapp/e3/e3ap_sctp_server.cpp#L1180-1211)).
A libe3 dApp sends none, so against OCUDU it gets no `ranInstance` and its handler is not called.
Aerial's agent sends no `ranInstance` and reads only the setup members that it knows
([`handleSetupRequest`](https://github.com/NVIDIA/aerial-cuda-accelerated-ran/blob/1d15a7ec60febce23f271a1e09b1a32a74976c33/cuPHY-CP/data_lake/e3_agent.cpp#L1270-L1282)).

When the POSIX or io_uring connection of a dApp that presented a `dAppInstance` closes without a
release, a libe3 RAN removes the dApp and its subscriptions and keeps its dApp id and subscription
ids for `dapp_restore_grace_s` (default 10 s, 0 is off), as OCUDU at `6ec72045` does for
`restore_grace` ([`e3_wire.md` L225 to L231](https://gitlab.com/ocudu/work_groups/wg2_ai_ran/ocudu-dapp-platform/-/blob/6ec7204510d954beff2d91bcc8281379b4161c12/docs/dapp/e3_wire.md?plain=1#L225-231)). A setup with the same `dAppInstance` in that time
gets the same dApp id, and a subscription request equal to one that the dApp held gets the same
subscription id. The subscriptions themselves are not kept: the dApp subscribes again
([#189](https://github.com/wineslab/libe3/issues/189)). libe3 compares the RAN function, the identifier
lists and the periodicity of a request; OCUDU compares all of its request except the duration. After
the grace the dApp id is held for `dapp_id_hold_s`. A setup with the `dAppInstance` of a registered
dApp removes that dApp and its subscriptions and closes its POSIX or io_uring connection, and the new
setup gets a new id, as OCUDU does (`e3ap_sctp_server.cpp` L1129 to L1139 and L2525 to L2530). On
ZeroMQ, which shows no closed connection, this is how a libe3 RAN removes the registration that a
returning dApp left behind. OCUDU also requires the same address or certificate as before; libe3
has no such identity of a dApp. Aerial's agent gives every setup a new id and keeps the old
registration ([`handleSetupRequest`](https://github.com/NVIDIA/aerial-cuda-accelerated-ran/blob/1d15a7ec60febce23f271a1e09b1a32a74976c33/cuPHY-CP/data_lake/e3_agent.cpp#L1301-L1305)).

Against OCUDU at `6ec72045`, a dApp with no subscription that sends nothing is released after 30 s
(`idle_timeout`, `sctp_association_server.h` L54) and registers again. A dApp that holds a
subscription is kept (`retain_idle_association`, `e3ap_sctp_server.cpp` L2581 to L2592).

<a id="control-answer"></a>
## The answer to a dApp control

A dApp control and an xApp control carry `requestAck`. A libe3 peer answers one that asks with one
`E3-ControlResponse`, and the RAN answers a control it refuses itself either way. A `messageAck` does
not answer a control: a libe3 RAN sends one only to refuse a message that has no response of its own,
as OCUDU does ([#191](https://github.com/wineslab/libe3/issues/191)), and a libe3 dApp reads one that names a message it sent. Aerial's 26.2 agent answers every
control with a negative `messageAck`, and its 25.3 agent with an `e3_control_response`. OCUDU
answered with two messages at `38fc00bb526c`; at `6ec72045` it answers as libe3 does. What the answer
means differs ([#111](https://github.com/wineslab/libe3/issues/111)).

| RAN | When the answer is sent | A positive answer means | Where the result is |
|---|---|---|---|
| libe3 | The core answers a control it cannot hand to a Service Model with a negative response, whether the control asked or not: no setup (`setupRequired`), unknown function (`unsupportedRanFunction`), unknown control id (`unsupportedIdentifier`), no running Service Model (`notFound`). Otherwise the Service Model answers through `respond_to_control`, once it knows the outcome, and only if the control asked. A Service Model that returns an error gets a negative `unspecified` answer from the core; one that says nothing sends nothing, and the RAN has no timeout of its own. At most 1024 controls wait for an answer, then a new one is refused with `resourceExhausted` | The Service Model applied the control. In OAI's, once it has been applied | `responseCode`, `cause`, `detail` and `controlOutcome` of the `E3-ControlResponse`; its `requestId` is the id of the control, and it names the dApp, the RAN function and the control |
| Aerial, agent 26.2 | Always, negative, as a `messageAck`: "control actions not implemented" ([`handleControlMessage`](https://github.com/NVIDIA/aerial-cuda-accelerated-ran/blob/4f65f97c1d5f701ce911f7dda8f1b1f3f0c7693c/cuPHY-CP/data_lake/e3_agent.cpp#L1627-L1655); the same in Release 26.2.1, [`1d15a7ec`](https://github.com/NVIDIA/aerial-cuda-accelerated-ran/blob/1d15a7ec60febce23f271a1e09b1a32a74976c33/cuPHY-CP/data_lake/e3_agent.cpp#L1671-L1699)), because no Service Model or application uses controls yet ([comment](https://github.com/NVIDIA/aerial-cuda-accelerated-ran/blob/4f65f97c1d5f701ce911f7dda8f1b1f3f0c7693c/cuPHY-CP/data_lake/e3_agent.cpp#L1501)). Aerial's dApp manager ignores acks | Never sent | None. No control is executed. A libe3 dApp reads the `messageAck`, whose `requestId` is the id of its control, reports it with a warning and hands it to its ack handler (`E3_EVENT_MESSAGE_ACK` in libe3py) |
| Aerial, agent 25.3 | An `e3_control_response` with status `success` once it has read the `sfn` and `slot` the control carries, or `error` if the control does not parse ([`handleControlMessage`](https://github.com/NVIDIA/aerial-cuda-accelerated-ran/blob/654c2491461e8073321ef472b68deb116241e8a6/cuPHY-CP/data_lake/e3_agent.cpp#L978-L1022)) | The agent read the control | The `status` of that response, with the dApp id and the transaction id. It is another message than `E3-ControlResponse`, and libe3 does not read it |
| OCUDU, `6ec72045` | One `E3-ControlResponse` after the RAN function ran, if the control set `requestAck`, and for every refusal. No `messageAck` comes before it ([source](https://gitlab.com/ocudu/work_groups/wg2_ai_ran/ocudu-dapp-platform/-/blob/6ec7204510d954beff2d91bcc8281379b4161c12/lib/dapp/e3/e3ap_sctp_server.cpp#L1965-2000)) | Applied | The `E3-ControlResponse`: response code, cause and detail on a refusal, `controlOutcome` and the same `requestId`. An outcome above one message goes in fragments only to a peer that stated the fragmentation capability |

**What libe3 does.** `requestAck` is absent or false when a control does not ask, and then the
Service Model's answer is not sent, positive or negative. A control that asks gets the answer when the
Service Model gives it, so a dApp that asked and whose Service Model never answers waits for ever and
needs a timeout of its own. A positive response says the Service Model applied the control and may
carry what it reports in `controlOutcome`; it does not say the RAN accepted the control first and
executed it later, as OCUDU's two messages did at `38fc00bb526c`. A response names its dApp, so on
a link that
broadcasts a dApp reads only its own, which an answer with no dApp id could not. An xApp control
that asks is answered by the dApp the same way, in the other direction: the application calls
`send_control_response`, the RAN gets it in a `ControlResponseHandler`, and a dApp with no handler for
xApp controls answers negative with `unsupportedRanFunction`. The RAN has no timeout for that either.

**What libe3 does not claim.** At `38fc00bb526c`, libe3 was not interoperable with native OCUDU for
this message, and nothing here says that a libe3 dApp and a native OCUDU RAN of that commit exchange
it. libe3's `E3-ControlResponse` has
OCUDU's fields in OCUDU's order without `fragmentIndex`, `fragmentCount` and `payloadBytes`, and with
`controlOutcome` bounded to 1..32768 bytes where OCUDU's is 1..65536 ([#110](https://github.com/wineslab/libe3/issues/110)).
libe3 takes no position on fragments or the payload limit; adding the fragment fields later is
another wire change. Measured, not run against OCUDU's agent: OCUDU's grammar at `38fc00bb526c`,
with `E3-TensorDescriptor` and `E3-SharedRegion` cut out because asn1c 0.9.29 cannot compile them,
built with the asn1c libe3 pins, and the same message in both, with no timestamp (id 42, request 42,
dApp 7, RAN function 1, control 1):

| Message | libe3 0.5.0 | OCUDU |
|---|---|---|
| positive | `002958002900060000000000` | `002958002900060000000000` |
| positive, outcome `ca fe` | `0029588029000600000000000001cafe` | `00295880290006000000000002cafe` |
| negative, cause `notFound`, detail "no subscription to this RAN function" | `00295b0029000600000000a000246e6f20737562736372697074696f6e20746f20746869732052414e2066756e6374696f6e` | `00295b00290006000000005000246e6f20737562736372697074696f6e20746f20746869732052414e2066756e6374696f6e` |

The choice index is the same, 11: `messageAck` stays at 10 in libe3's PDU as in OCUDU's, so
`controlResponse` is the 12th alternative of both. A response with no outcome and no cause is the same
bytes. The preamble has 3 optional bits in libe3 and 6 in OCUDU, which has the three fragment fields,
and in these three messages the padding hides it; another message may not. The two differ where the
responses differ: the length of the outcome is sent in 15 bits in libe3 and 16 in OCUDU (`01` against
`02`), and `E3-ResponseCode` is closed in libe3 and extensible in OCUDU
([#115](https://github.com/wineslab/libe3/issues/115)), which moves the cause bits (`a0` against
`50`). The envelope differs as well, in the timestamp ([#114](https://github.com/wineslab/libe3/issues/114)),
and `sequenceId` ([#116](https://github.com/wineslab/libe3/issues/116)) and the asn1c versions
([#109](https://github.com/wineslab/libe3/issues/109)) are still open.

The Wireshark dissector in `tools/wireshark/` reads libe3's grammar, so it decodes an OCUDU PDU up to the
fields OCUDU added after an extension marker and skips them. It does not decode the `ControlResponse`
of OCUDU at `38fc00bb526c`, for the reasons above.

**An older libe3 refuses the response.** Measured in a Linux container, with libe3 0.4.3 and 0.5.0
built from this repository: 0.4.3 has no alternative 11, so it refuses 0.5.0's `E3-ControlResponse`
with `DECODE_FAILED` and reads a control that carries `requestAck` as a control that does not (it
skips the extension addition). In the other direction 0.5.0 reads 0.4.3's `E3-MessageAck` as before.
A dApp of 0.4.3 therefore hears nothing from a 0.5.0 RAN where it used to hear an ack, and a 0.5.0
dApp gets no answer from a 0.4.3 RAN to a control that asked, but the old ack for a refusal.

**At `6ec72045`.** OCUDU's `E3-ControlResponse` is libe3's, with `fragmentIndex`, `fragmentCount`,
`payloadBytes` and `appliedTime` as additions after the extension marker (`e3ap-shared-1.0.0.asn1`
L210 to L230). The timestamp, the response code, `sequenceId` and the asn1c version are as libe3 has
them (see "OCUDU: what to change to align"). Aerial's agent still answers a control with a
`messageAck`; the Aerial table asks for an `E3-ControlResponse`.

<a id="peer-limits"></a>
## What a peer does not do

Limits of a peer that libe3 does not work around. Each row is *Source*, read at the commit it names.

| Peer | Limit | What a libe3 program sees | Source |
|---|---|---|---|
| Aerial, agent Release 26.2.1 | No control path. RAN function 2, its only function, advertises no control, and a subscription to it grants none. The agent answers every `dAppControlAction` from a known dApp with a negative `messageAck`, "control actions not implemented", and reads neither `controlIdentifier` nor `actionData` | A dApp control has no effect on an Aerial RAN. A libe3 dApp gets the negative `messageAck` through its ack handler (`E3_EVENT_MESSAGE_ACK` in libe3py). Aerial is asked for an `E3-ControlResponse` in "Aerial: what to change to align" | `e3_agent.cpp` at `1d15a7ec`: [L1487 to L1489](https://github.com/NVIDIA/aerial-cuda-accelerated-ran/blob/1d15a7ec60febce23f271a1e09b1a32a74976c33/cuPHY-CP/data_lake/e3_agent.cpp#L1487-L1489) (no control advertised), [L1545 to L1546](https://github.com/NVIDIA/aerial-cuda-accelerated-ran/blob/1d15a7ec60febce23f271a1e09b1a32a74976c33/cuPHY-CP/data_lake/e3_agent.cpp#L1545-L1546) ("telemetry-only, no control dispatch yet"), [L1671 to L1699](https://github.com/NVIDIA/aerial-cuda-accelerated-ran/blob/1d15a7ec60febce23f271a1e09b1a32a74976c33/cuPHY-CP/data_lake/e3_agent.cpp#L1671-L1699) (the answer); [#197](https://github.com/wineslab/libe3/issues/197) |

## Known differences

All open ones are sub-issues of [#209](https://github.com/wineslab/libe3/issues/209), which also holds
the table of places where Aerial and OCUDU pull in different directions. Read that for the evidence;
the next two sections say which way libe3 goes.

## Found while writing the specifications

Differences between the grammar, the encoders and the code that came up while writing the
specifications in [e3ap](e3ap/README.md), [e2sm-dapp](e2sm-dapp/README.md) and
[e3sm](e3sm/README.md). This page is where they are kept. The specifications do not list them, and
neither do their Word editions, because they change with the code and not with the specification.
Each row is *Source*: read from the code, not run. Open a #209 sub-issue for a row when someone
picks it up.

Differences between peers that already have their own place on this page (units, id ranges, the
version string, the SCTP mapping, the asn1c build, OCUDU's optional additions) are in the tables above
and below, and are not repeated here.

### E3AP

libe3, the grammar and the three encodings. The last column is what the specification expects.

| Where | What differs | Effect | Expected resolution |
|---|---|---|---|
| Setup, dApp side | A negative `E3-SetupResponse` is a failed setup: `wait_for_setup` returns `CONNECTION_FAILED` and the dApp has no id. The response's `requestId` is not compared with the request. A dApp with no id after setup tries again every `reconnect_interval_ms` | A late response to an older attempt completes the current one | Compare the two ids and drop a response that does not match |
| Setup, RAN side | The dApp's `e3apProtocolVersion` is logged and never compared. Aerial accepts only the exact string `1.0.0`, OCUDU any string that starts with `1.` | A version string cannot flag a wire change. A dApp that works with libe3 can fail against Aerial | Accept any string that starts with `1.`. Use the string to flag a wire change |
| Setup, RAN side | A second request from a dApp that presents no `dAppInstance` registers a new dApp. A request with the `dAppInstance` of a registered dApp removes that dApp first and closes its connection ([#189](https://github.com/wineslab/libe3/issues/189)) | A retry after a slow reply from a dApp without a `dAppInstance` leaves an id with no owner. The id leaks until a release names it, or until the idle time removes it | Present a `dAppInstance` at every setup, as a libe3 dApp does |
| Setup, RAN side | A negative reply for "no free dApp id" carries `ranFunctionList`. A negative reply for a bad request does not | Two shapes of "negative" | Send no `ranFunctionList` in any negative reply |
| Setup, RAN side | An encode failure of the setup response ends the process | One bad RAN function can stop the RAN node. Sizes are checked first, other failures are not | Leave the failing function out and answer. libe3 does so for the sizes it checks |
| Subscription | A repeat returns the existing subscription in libe3, with the lists and interval it holds. Aerial's dApp manager refuses it before sending it. Aerial's agent adds a second subscription for every request. OCUDU at `6ec72045` returns the subscription it holds for a request that is equal in every parameter but `subscriptionTime`, and adds a new one for any other ([#97](https://github.com/wineslab/libe3/issues/97)) | A dApp that subscribes twice gets three different results, and a repeat uses up one of its subscriptions on Aerial's agent | Subscribe once, and delete before subscribing again, which behaves the same on all three. Aerial's agent returns the existing subscription, as libe3 and OCUDU do |
| `E3-MessageAck` | It has no `dAppIdentifier`, and on a link that broadcasts the RAN sends it to every dApp | A dApp can read another dApp's refusal | A libe3 RAN sends one only to refuse a message that has no response of its own, on the connection of that message where the link tells connections apart. A libe3 dApp gives its handler only an ack whose `requestId` names one of the last 1024 messages that it sent ([#191](https://github.com/wineslab/libe3/issues/191)) |
| xApp control | `E3Agent::send_xapp_control` does not refuse `sequence_id` 0. It fails later, in the encoder | The error is far from the call | Refuse the value at the call |
| dApp report | No check of the dApp id, the function or the sequence id on the RAN | A bad report reaches the E2-E3 bridge | Validate the report before it leaves the RAN |
| Release | A libe3 RAN sends an `E3-ReleaseMessage` to a dApp that sent nothing for `dapp_idle_timeout_s`, and to every registered dApp when it stops. A dApp whose connection closed gets none. OCUDU sends one to every dApp that completed setup when it stops and before it closes an idle association, and none for a bad PDU or a setup timeout. Aerial's agent sends one only from its idle reaper and none when it stops | A dApp learns of the end from a release, or from a lost link. NVIDIA's dApp manager treats a release as final: it turns automatic setup and subscribe off ([#192](https://github.com/wineslab/libe3/issues/192)) | Send a release before the RAN drops a dApp, and to every dApp when the RAN stops, where the link is still there. A dApp should treat a release like a lost link and set up again |
| Release | OCUDU closes an association with no live subscription after 30 s idle, and sends a release first. Aerial sends one after 1800 s idle, and libe3 after 1800 s of silence from the dApp (`dapp_idle_timeout_s`). All three keep a dApp that holds a subscription; libe3 can drop one too with `subscribed_dapp_idle_timeout_s` | A dApp with no subscription is dropped after 30 s by OCUDU and after 1800 s by the others | Agree one idle time for a dApp with no subscription |
| Release | A release is not authenticated by the protocol. A POSIX libe3 RAN binds a dApp id to the connection of its setup request and drops a message that names it on another. OCUDU at `6ec72045` refuses a release, a report or a subscription that names another dApp than the one of its association. Over ZeroMQ, and in Aerial's agent, any dApp can name another dApp | Over ZeroMQ a dApp can end another dApp | Bind the id to the connection that answered setup, on a link that has connections to bind |
| POSIX framing | SCTP and IPC (a sequenced-packet socket) carry one PDU per message with no prefix. TCP carries a 4-octet length prefix in both directions. One limit, 262144 octets, applies to every transport and direction (chapter 04, "Framing on each link") | A peer that frames another way is read wrongly: TCP waits for a prefix that IPC and SCTP never send | One rule for each transport, in chapter 04 |
| ZMQ framing | `zmq_recv` into a fixed buffer cuts a message that does not fit and returns its full size. libe3 did this with a 60000-octet buffer; it receives each message at its own size now, refuses one above 262144 octets in the encoder with a log line, and lets libzmq cut the connection above 1 MiB | A receiver that reads a short buffer as a whole message reads a cut PDU | Receive by message (`zmq_msg_recv`), or refuse a message that does not fit |
| POSIX link | No heartbeat and no keepalive. ZMQ has a heartbeat on the dApp side. A libe3 RAN ties a dApp to its connection when it registers and removes it when the connection closes, whether or not it sent anything after its setup request. A ZMQ dApp stays until the idle time | Over ZMQ a dApp that crashes keeps a service model running for up to the idle time. A POSIX peer that keeps its connection open and says nothing is not noticed before then | A heartbeat or a keepalive, if a link needs one |
| `ranFunctionData` | 1..262144 octets in the grammar, 1..32768 in libe3. OCUDU allows 262144 for `ranFunctionData` only; the payload fields stay 1..32768 | A peer's larger value is refused | Raise libe3's limit, or lower the grammar. The grammar is the reference. Keep 32768 for the payload fields |
| Ranges | JSON and Protobuf do not check ranges. APER does | A message that works in JSON can fail to encode in APER | Check the ranges in every encoder |
| Protobuf | A response code that is not `NEGATIVE` reads as `POSITIVE`. APER and JSON read an unknown value as negative | An unknown code is a success in one encoding | Read an unknown code as negative everywhere |
| JSON | `timestamp` is written even when 0. APER and Protobuf leave 0 out. A missing member decodes as 0 or an empty string, not as an error | A receiver that reads the key by name sees 0. A malformed message can look valid | Treat 0 as absent in every encoding. Refuse a message that lacks a mandatory field |
| Build | A build with only Protobuf defaults to the ASN.1 encoding | The default config does not start | Choose the encoding explicitly |
| Config | `connect_timeout_ms`, `recv_timeout_ms`, `send_timeout_ms`, `receive_buffer_size` and `send_buffer_size` are not read anywhere | Setting them does nothing | |

### E3 service models

Spectrum (E3SM-SPEC, RAN function 1) and L1-KPM (E3SM-L1-KPM, RAN function 2).

| Where | What differs | Effect |
|---|---|---|
| Spectrum grammar | The two OAI copies differ. The first lacks the apply-outcome types and `maxSlotIndex`, yet the xApp-side build file says all copies are byte identical. The revisions are in the table below | A codec built from the first copy cannot carry the outcome |
| L1-KPM telemetry ids | The identifiers (1 for the IQ reference, 4 to 6 for time stamp, frame and slot, 2 and 3 unused) are defined by Aerial's dApps, not by the grammar. A comment in the RAN code calls them "bit position plus one", but no code uses a bit mask. The L1-KPM specification does not adopt that convention | The numbers have no owner in this repository. To clear with Aerial: which side defines them, and what 2 and 3 mean |
| Spectrum telemetry ids | The RAN advertises ids 2 to 5. The indication does not depend on them | An id a dApp subscribes to does nothing |
| Spectrum JSON | The report and the xApp control have no JSON codec. The xApp side reads and writes APER only. The specification now requires the JSON form. The dApp control follows the encoding of the run (verified) | A run with JSON delivers binary octets in a field that holds nested JSON. A deployment with an xApp has to use APER for the whole run, until the codecs are added |
| Spectrum JSON | The indication nests `sensing_shm{shm_name, write_idx, n_ranges}`. ASN.1 uses `shmName`, `shmWriteIdx`, `nRanges`. Protobuf uses `shm_name`, `shm_write_idx`, `n_ranges`. `timestamp`, `sfn`, `slot` and `beam` stay at the top level in all three | One field, three spellings. A JSON consumer written from the grammar does not find its keys |
| Spectrum JSON | The cell configuration indication writes every field in lower case with underscores (`ul_carrier_prbs` for `ulCarrierPRBs`) and has no Protobuf form. A JSON indication holds the member `indicationType`, which is not in the grammar. A Protobuf indication is a sensing indication with no wrapper | Nothing in a Protobuf indication tells the two kinds apart |
| Spectrum codecs | `Spectrum-PRBBlockedControl` has an xApp encoder and a dApp decoder, and no other xApp control alternative has one. The apply outcome has a RAN encoder and an xApp decoder, in APER only. The dApp report has an xApp decoder in APER only | The other forms do not exist, in any encoding |
| Spectrum controls | `samplingThreshold` and `validityPeriod` are decoded and never used: the PRB block ignores `validityPeriod`, the sensing policy writes it to a log line. A block or a policy does not expire. APER range-checks `validityPeriod` (1..3600000), JSON and Protobuf do not. PRB index 0..272, PRB list at most 273, symbol mask 0..16383 and mask list 1..160 are checked in all three | E3SM-SPEC requires the RAN to clear a block or a policy when its `validityPeriod` runs out, as OCUDU at `6ec72045` does ([source](https://gitlab.com/ocudu/work_groups/wg2_ai_ran/ocudu-dapp-platform/-/blob/6ec7204510d954beff2d91bcc8281379b4161c12/lib/dapp/e3/ran_functions/spectrum_function.cpp#L486-573)). Against these OAI revisions, a dApp that needs a block or a policy to end has to clear it itself. A value of 5000000 is refused by APER and accepted by JSON and Protobuf. These revisions ignore the field, so nothing shows |
| Spectrum controls | `Spectrum-ConfigControl` (`noiseFloorThreshold`, `averagingFrames`, `enable`) has no encoder, decoder or handler on the RAN, the dApp or the xApp side. The unit of `noiseFloorThreshold` is not defined anywhere | The xApp control alternative exists on the wire only |
| Spectrum controls | A "deactivate" sensing policy still needs one mask value, because `maskPerSlot` is `SIZE (1..160)`. An empty list is rejected in all three encodings | A policy cannot be cleared with an empty mask; a dApp usually sends the list it used before |
| Spectrum fields | `sfn` is 0..65535 in the sensing indication (a frame number has 10 bits; the apply outcome uses 0..1023). `slot` is 0..65535 (at most 159; the apply outcome uses 0..159). `shmWriteIdx` is 0..65535 and the ring has 256 slots. `beam` is 0..3 and optional, and the RAN always sends it; what a RAN does with an index above 3 is not stated, an APER encoder is expected to refuse it, and no test of this case was found. `shmName` has no size limit here, the L1-KPM shared memory reference limits its name to 1..63 octets | Wider fields cost bits in APER and hide errors. They are not wrong |
| Spectrum dead code | The RAN clamps the number of listed PRBs to 275, the size of the largest bandwidth part, and ignores a PRB index of 275 or more when it builds the block mask. The grammar limits the list to 273 entries and the index to 272 | Neither check can trigger |
| Spectrum revisions | The apply outcome needs the E3AP sequence id in the control. A RAN of the first revision does not pass the id to the service model, so it cannot report an apply outcome for the procedure. The pending procedure table and its timeout exist in the later revision only | An xApp that waits for the outcome gets the answer after the timeout, with no timestamps |
| L1-KPM Protobuf | `L1KPMRanFunctionData` exists and is unused. A Protobuf session carries JSON text in `ranFunctionData` | A Protobuf dApp reads the wrong type |
| L1-KPM grammar | `cellId`, `nRxAnt` and `validSymbolMask` are `OPTIONAL`, but the RAN always sends them. `cellId` is always 0 | A peer cannot tell "no cell" from cell 0 |
| L1-KPM `timestamp` | Unconstrained integer in ASN.1, `int64` in Protobuf, signed in the codec | Large values can differ across encodings |
| L1-KPM shared memory | The rows carry no marker, and the header has no FP16 scale. A source comment claims about 64 ms before a row is reused. The code has 32 rows, so the time depends on the uplink slot rate | A dApp cannot detect an overwrite or recover the scale from the region |
| L1-KPM Protobuf | The header comment names a grammar file that does not exist | A reader looks for a missing file |

**Revisions of the Spectrum grammar.** The grammar exists in more than one copy and revision. The
[E3SM-SPEC specification](e3sm/spectrum/README.md) describes the latest grammar without the sensing
reservation, the PUSCH slots and the sampling threshold.

| Item | First RAN revision | Later revision, used by the RAN, the dApp and the xApp side | E3SM-SPEC |
|---|---|---|---|
| Apply outcome (`Spectrum-PRBBlockApplyOutcome`, `Spectrum-ApplyOutcomePayload`, `Spectrum-ApplyOutcomeData`) | absent | present | present |
| constant `maxSlotIndex` | absent | 159 | 159 |
| content of `protocolData` | `Spectrum-SensingIndication` | `Spectrum-Indication`, with the cell configuration indication | `Spectrum-Indication` |
| alternatives of the dApp control | the PRB block in the root, the sensing policy as an extension | as the first revision, plus the sensing reservation and the PUSCH slots as extensions | as the first revision |
| alternatives of the xApp control | `prbBlockedControl` and `configControl`, both in the root | the same | the same |
| optional fields of the PRB block control | `samplingThreshold` and `validityPeriod` | the same | `validityPeriod` only |
| unit and range of `validityPeriod`, in the PRB block and in the sensing policy | seconds, 1..3600 | the same | milliseconds, 1..3600000 |

What that means on the wire, checked by encoding the same values with the grammar of the later revision
and with E3SM-SPEC:

* A dApp report, a sensing indication, a cell configuration indication, an apply outcome and an xApp
  control of either alternative have the same octets in both grammars.
* A PRB block control with neither optional field has the same octets in both. A control with one of them
  does not: E3SM-SPEC has one presence bit where the later revision has two, and its `validityPeriod`
  has a length field. The table below gives examples.
* In Protobuf and JSON, `validity_period` and `validityPeriod` keep their field number and key, and the
  unit changes. A value of 60 from a sender of the later revision means one minute. A receiver of
  E3SM-SPEC reads it as 60 ms.
* In Protobuf, a receiver of E3SM-SPEC skips field 2, `sampling_threshold`, as an unknown field. In JSON
  it ignores the key `samplingThreshold`.
* A sensing policy control without `validityPeriod` has the same octets in both grammars. It is the
  first extension alternative in both. With a `validityPeriod` the field is wider in E3SM-SPEC. The open
  type keeps the error inside the alternative: the later revision reads 60000 ms as 16619, and
  E3SM-SPEC reads 60 s as 60 ms.
* A sensing reservation or PUSCH slots control of the later revision is an extension alternative that
  E3SM-SPEC does not know. A receiver rejects it ([clause 9](e3sm/spectrum/05-semantics-and-constraints.md)).
* The indication of the first revision is a bare `Spectrum-SensingIndication`. A receiver of the later
  revisions decodes `protocolData` as `Spectrum-Indication`, so the two do not interwork.
* A RAN of the first revision cannot send an apply outcome.

| Sent with the grammar of | Optional fields sent | Read by the other grammar as |
|---|---|---|
| the later revision | `samplingThreshold` 5, `validityPeriod` 60 | `validityPeriod` 1 |
| the later revision | `validityPeriod` 60 | no `validityPeriod` |
| the later revision | `samplingThreshold` 5 | a decoding error |
| E3SM-SPEC | `validityPeriod` 60000 | `samplingThreshold` 32, no `validityPeriod` |

Only the third case reports an error. In the others the receiver accepts wrong values.

**Open items for Spectrum.** None of these has an owner yet.

| Item | State |
|---|---|
| What a version bump means. The field `version` is "1" and the ring header has `version` "1". No rule says how a dApp reacts to another value | Not defined |
| What a dApp does with a ring when the RAN stops and starts the service model. The RAN removes the region and creates a new one. A mapping that the dApp holds still points to the old region | Not defined. A dApp should unmap and map again on every new subscription. Not verified |
| The wire values of the telemetry identifiers. A comment says that they follow a convention of the L1-KPM service model, in which the identifier is a bit position plus one | The convention is not a rule of E3SM-SPEC, and no code uses a bit mask. See the L1-KPM telemetry ids row above |
| Unit and range of `noiseFloorThreshold` | Not defined |
| `Spectrum-Indication` has no extension marker. A third kind of indication would change the width of its alternative index | Open. An extension marker added now would change the encoding of every indication once |
| The JSON codecs of the dApp report and of the xApp control | Required by E3SM-SPEC ([encoding](e3sm/spectrum/04-encoding.md#json)) and missing |
| What the decoder reports for an unknown extension alternative in an APER choice. The RAN rejects a control that holds an alternative other than the one for its control identifier | Not tested |
| An end to end test of the sensing indication, the ring and the apply outcome against a second implementation | None found. No golden vectors exist for this service model |

<a id="e2sm-dapp"></a>
### E2SM-DAPP

[E2SM-DAPP](e2sm-dapp/README.md) carries dApp traffic between an E2 node and an xApp. The
specification names the implementations by letter, and so does this subsection:

* **A**, flexric: the original C implementation of the service model, in an E2 agent and a RIC library.
* **B**, libe3: the C++ and C codec that ships with this repository.
* **C**, OCUDU: a C++ RAN stack with a hand-ported codec.
* **OAI**: the RAN bridge described in reference [i.2] of the README.
* **An xApp framework**: a Python framework that wraps flexric.

File names, line numbers and code roots for each entry are in the
[integrator guide](e2sm-dapp/integrator-guide.md) and [code pointers](e2sm-dapp/code-pointers.md).
Nothing here is a design decision; those are in the specification.

Severity: **abort** means an assertion or equivalent takes the process down in a build with assertions
on. **wrong** means a wrong result with no error. **latent** means only a corner case triggers it.
**doc** means documentation only.

**1. Dead code**

| # | What | Notes |
|---|---|---|
| 1.1 | The plain and FlatBuffers encoders and decoders of flexric | All 31 functions fail with "not implemented". The build allows only the ASN.1 encoding. A build branch for the plain encoding would still build the stubs. A branch for FlatBuffers stops the build. The generic dispatch macros still point to them. **doc** |
| 1.2 | Unused includes of the headers of other service models in flexric's codec | Nothing from them is used. Building the codec alone requires deleting them |
| 1.3 | `Bool-Type ::= BOOLEAN` | Defined and referenced nowhere. The ASN.1 compiler still generates code for it |
| 1.4 | A structure with a pointer to a control outcome in flexric | Used nowhere |
| 1.5 | A RIC Service Update structure in the read union of flexric | Nothing fills or reads it for E2SM-DAPP. The RIC Service Update goes through the generic path |
| 1.6 | The sweep of pending controls in flexric | **Nothing calls it**, in the library or in OAI. The 200 ms safety net for an unanswered deferred control never runs. The only timeout in effect is the 150 ms timeout of OAI. **latent** |
| 1.7 | The function that sends a RIC Control Failure in flexric | Nothing calls it. A control for E2SM-DAPP always ends in a RIC Control Acknowledge. An xApp framework registers failure handlers that a flexric RAN never triggers |
| 1.8 | The handlers of the RIC Service Update in the agent and in the RIC of flexric | They are stubs. The agent comment says that the RIC Service Update is not used for this service model, yet the RAN sends one. The stub is the hook for *receiving* one. Sending does not go through it. **doc** |
| 1.9 | Commented-out code in an xApp framework | Dead branches left in place |

**2. Where the grammar and the implementations disagree**

| # | What | Effect |
|---|---|---|
| 2.1 | **`data-size` duplicates the octet string length** in `IndicationMessage-Format1` and `ControlMessage-Format1`. flexric writes its own `data_size` into both the ASN.1 field and the octet string length. On decode it takes the size from the octet string and ignores the ASN.1 field. libe3 and OCUDU keep the ASN.1 field as its own value on encode and decode. They check neither against the octet count | A sender that writes different values is read as the octet length by flexric and as the field by libe3 and OCUDU. **wrong**. Always send equal values |
| 2.2 | The grammar allows **0..256** dApps and **1..64** functions per dApp. flexric accepts fewer. Its decoder, its encoder for the report and control item lists, and its list helpers assert on 256 dApps and on 64 functions. The generator of the reference test vectors documents this | A list of 256 dApps, a list of 0 items in a definition, or a dApp with 64 functions **aborts** flexric. The indication message format 2 path tolerates an empty list. It does not tolerate 256 items on decode. **abort** |
| 2.3 | The definition item lists. flexric checks `0 < n < 64`. The grammar allows 1 or 2 report styles and 1 control style | flexric accepts what the grammar forbids and leaves the rejection to the ASN.1 runtime |
| 2.4 | `ranFunction-Instance` is in the grammar and unusable in flexric. Its encoder asserts that the instance is absent. Its decoder never reads it | A definition with an instance is lost on decode and cannot be encoded. libe3 and OCUDU support it |
| 2.5 | `RIC-Style-Type` and `RIC-Format-Type` are unbounded `INTEGER`. flexric stores 32 bits | A style above `4294967295` or a negative style cannot be represented. libe3 and OCUDU hold 64 bits. **latent** |
| 2.6 | `Timestamp` and `SequenceId` are unbounded `INTEGER`. Every implementation holds 64 bits | A value that needs more than 8 octets cannot be decoded. OCUDU rejects it. libe3 checks that it fits |
| 2.7 | `node-plmn-id` is `OCTET STRING (SIZE(3))`, not the 3GPP `PLMN-Identity`. OAI writes the digits as three shifted values. This drops a digit of a three-digit MNC and is not BCD | A consumer cannot read the PLMN without knowing the packing of the RAN. The grammar does not define a packing |
| 2.8 | The dApp E3 subscription list may be empty (`SIZE(0..256)`). A **subscription item** needs at least one function. The report and control item path of flexric needs at least one item | OAI omits the field when no dApp has a function. An empty list in indication message format 2 is legal and works |
| 2.9 | E2SM-DAPP ids are `0..4294967295`. E3AP ids are `1..65535` | Values that E3 cannot carry are legal in E2SM-DAPP. The reference test vectors include them |
| 2.10 | `SequenceId` is unbounded. `E3-SequenceID` is `1..4294967295`. The control path has no range check. flexric converts a signed value to an unsigned key. OAI truncates it to 32 bits | An id above `2^32 - 1` or a negative id makes the parked key and the completion key differ. The relay never completes the control. The 150 ms timeout of OAI retires it. **latent** |
| 2.11 | The OID text. The grammar and the string use `e2sm(255)`. One comment uses `e2sm(2)` | Stale comment. **doc** |
| 2.12 | The grammar file in flexric has a `v0` in its name and its module is version 1 | The `v0` does not mean a version 0 grammar. The grammar files of flexric and libe3 are byte-identical. **doc** |
| 2.13 | The control header carries no style number | This works while there is one control style. A second control style needs a new header format |
| 2.14 | The control outcome carries no `ran-function-id` | The xApp shall remember the E3 RAN function per `sequence-id` to decode the payload. See [02-ie-mapping.md](e2sm-dapp/02-ie-mapping.md#73-e2sm-dapp-controloutcome) |
| 2.15 | An absent `timestamp` or `sequence-id` is not an error in the grammar. In flexric, `0` means absent | flexric cannot send a present `0`. See [05-semantics-and-constraints.md](e2sm-dapp/05-semantics-and-constraints.md#4-optional-fields-absent-is-not-an-error) |

**3. Aborts and error handling in flexric**

| # | What |
|---|---|
| 3.1 | Every decoder asserts a successful decode. A malformed or truncated PDU aborts the process |
| 3.2 | The encoders of the event trigger, action definition, control header, control message, control outcome and definition assert instead of returning an error. Only the encoders of the indication header and message return an empty buffer |
| 3.3 | A control request without "ack requested" aborts the E2 agent |
| 3.4 | A subscription with more or fewer than one action, or with an insert or policy action, aborts the agent |
| 3.5 | An unknown report style. OAI returns an empty answer, then an assertion of the agent aborts |
| 3.6 | A deferred control with key `0` aborts the agent. The service model defers on whatever `sequence-id` the header holds, and the table asserts that it is not `0`. OAI avoids this by answering at once when the id is `0` |
| 3.7 | The inner decode on the RIC side asserts. A format 1 indication whose `ran-function-id` has no decoder aborts the xApp. Only id `1` (Spectrum) is known. An unknown indication format aborts too |
| 3.8 | The control path on the RIC side aborts when it cannot encode the inner control payload. It returns an **empty** request without error when the E3 type is "none" or the message already carries data |
| 3.9 | The RIC Service Update handler on the RIC side does not decode the new definition |
| 3.10 | The first RIC Service Update repeats the revision of the E2 Setup. The specification describes a counter that increases on every update, the first one included. libe3's maintainers state on [#207](https://github.com/wineslab/libe3/issues/207) that the revision follows the version of the E2SM-DAPP documents, so flexric's revision 1 is right until the documents move to version 2. The trigger also finds the service model by the literal `255` |
| 3.11 | A comment says that unanswered controls are acknowledged "negatively". The sweep sends a RIC Control Acknowledge with no outcome. **doc** |
| 3.12 | Two parked controls with the same key. A completion releases one. The other waits for a sweep that nothing runs (see 1.6) |
| 3.13 | A fixed encode buffer means that large elements abort. The sizes are 512 KiB for the event trigger, 1 KiB for the action definition, 1 KiB for the indication header, 128 KiB for the indication message, 16 KiB for the control header, control message and control outcome, and 16 KiB for the definition. A control message above about 16 KiB aborts although the grammar allows 32768. The reference test vector for a large control message stops at 16000 octets. A definition with the map for 256 dApps of 64 functions each (about 83 KiB per copy, listed twice) does not fit either |
| 3.14 | The clock helper returns `-1` on error and OAI uses it unchecked |
| 3.15 | OAI does not clamp the dApp list to the grammar. More than 256 dApps, or a dApp with more than 64 functions, would reach flexric's encoder |
| 3.16 | The equality helper of the event trigger compares the format of the first argument only. **latent** (there is one format) |

**4. Consumers**

| # | What | Effect |
|---|---|---|
| 4.1 | The wrapper of the control outcome in an xApp framework has an open "to do" and **no free binding** for the outcome. The likely reason is that the library hides symbols by default and the free function for the outcome is not exported, unlike the free functions of the indication header, indication message and definition | The `e3-control-outcome` buffer leaks at every acknowledge. **latent** |
| 4.2 | An xApp framework mirrors flexric's C structures field by field | The layouts of the library are an **ABI**. A changed field order or type reads the wrong numbers without an error. The decoders return structures by value |
| 4.3 | The mirror of the event trigger definition has two fields. The structure of flexric is empty | Reading a field of a decoded definition that has the event trigger section reads outside the allocation. OAI omits the section, so it does not trigger today. **latent** |
| 4.4 | An xApp framework finds the control style by the name `DAPP-CONTROL-STYLE-1` | A RAN that names it differently is refused. The name is free text in the grammar |
| 4.5 | An xApp framework sends a call process id of `1` in every control request | flexric ignores it. A conforming sender omits it |
| 4.6 | An xApp framework hard-codes RAN function id `255` | |
| 4.7 | A decision engine caches the decoded definition per gNB for its lifetime | The cache is stale after a RIC Service Update. The engine takes the `dapp-id` from reports, so this does not matter today |

**5. Differences between the implementations.** The behavior below differs between flexric (A), libe3
(B) and OCUDU (C) for the same input. The reference test vectors do not detect these differences,
because every vector is a valid message and none sets a present `0` or disagreeing sizes.

| # | Input | flexric (A) | libe3 (B) | OCUDU (C) |
|---|---|---|---|---|
| 5.1 | present `timestamp` or `sequence-id` equal to `0` | encoded as absent | encoded as present `0` | encoded as present `0` |
| 5.2 | `data-size` different from the octet count | encoded as the stored value, decoded as the octet length | encoded and decoded as the field | encoded and decoded as the field |
| 5.3 | extension additions on a `SEQUENCE` | skipped by the ASN.1 runtime | skipped by the ASN.1 runtime | skipped as opaque open types |
| 5.4 | extension bit on a structure to be packed | not applicable | the member is never read when packing. The bit is always `0` | a set member makes `pack` fail |
| 5.5 | a `PrintableString` with a character outside the alphabet | encoded, no check | rejected on encode and decode | rejected on encode, accepted on decode |
| 5.6 | an `INTEGER` of exactly `2^(8k-1)`, for example a `SequenceId` of 128 | correct (two octets `00 80`) | correct | handled by a local routine. The generic helpers of its runtime size it wrongly |
| 5.7 | an empty subscription list in a definition | **abort** | allowed | allowed |
| 5.8 | a dApp item with 0 functions | the ASN.1 encoder rejects it | rejected on encode and decode | rejected on encode and decode |
| 5.9 | the unbounded octet string above 16383 octets | not reachable (16 KiB buffer) | handed to the ASN.1 runtime, untested | rejected on encode |
| 5.10 | malformed input | **abort** | decoding failure code | decoding failure code |
| 5.11 | the format number | enumeration from `0` | `to_number()` from `1` | `to_number()` from `1` |

OCUDU's E2 module against flexric and OAI, read before OCUDU dApp platform `6ec72045`. At `6ec72045`,
OCUDU's `docs/e2/e2sm_dapp.md` (L205 to L233) gives the choice it made for each row. Two rows were
checked in its source: OCUDU announces revision 1 in the E2 Setup, and it sends a RIC Service Update
when the map of dApps changes. It advances the revision by one before each update, so the first update
carries revision 2 ([`e2sm_dapp_asn1_packer.cpp` L18 and L67 to L70](https://gitlab.com/ocudu/work_groups/wg2_ai_ran/ocudu-dapp-platform/-/blob/6ec7204510d954beff2d91bcc8281379b4161c12/lib/e2/e2sm/e2sm_dapp/e2sm_dapp_asn1_packer.cpp#L67-70),
[`e2sm_dapp_impl.cpp` L202 to L203](https://gitlab.com/ocudu/work_groups/wg2_ai_ran/ocudu-dapp-platform/-/blob/6ec7204510d954beff2d91bcc8281379b4161c12/lib/e2/e2sm/e2sm_dapp/e2sm_dapp_impl.cpp#L202-203)). The ask
is in the OCUDU table ([#207](https://github.com/wineslab/libe3/issues/207)).

| # | Item | OCUDU | flexric and OAI |
|---|---|---|---|
| 5.12 | RAN function revision in the E2 Setup Request | `0`, although its service model class holds `1` | `1` |
| 5.13 | dApp E3 subscription map in the definition | never present ("dynamic, so not part of the definition") | present in report style 1 and control style 1 when any dApp has a function |
| 5.14 | RIC Service Update for E2SM-DAPP | never sent | sent when the dApp set changes |
| 5.15 | Style names | `E3 Data Report`, `E3 Subscription Map`, `dApp Control` | `DAPP-E3-DATA-REPORT`, `DAPP-E3-SUBSCRIPTION-MAP`, `DAPP-CONTROL-STYLE-1` (the name an xApp framework requires) |
| 5.16 | Event trigger section in the definition | present | absent in OAI |
| 5.17 | `timestamp` of the control outcome | echoes the **control header's** timestamp | the time the outcome was built, on the gNB clock |
| 5.18 | Outcome on failure | RIC Control Failure with the cause of the sink, outcome included | RIC Control Acknowledge only. No failure path exists |
| 5.19 | Control without "ack requested" | applied, not answered | flexric's agent aborts |
| 5.20 | `data-size` not equal to the octet count | an indication is dropped. A control is refused with `ctrl_msg_invalid` | not checked. The ASN.1 field is ignored on decode |
| 5.21 | Reporting rate | one indication per subscription per 10 ms poll | event driven, one indication per report |
| 5.22 | Size caps | indication header plus message at most 16319 octets. `e3-control-outcome` at most 16287 octets. The E2AP codec cannot carry 16384 octets or more | the fixed buffers of flexric (section 3) |
| 5.23 | Where it is enabled | the DU-high only, by a configuration flag | not applicable |
| 5.24 | An unknown report style | not admitted in the RIC Subscription Response | aborts (3.5) |

Limits of the shared ASN.1 helpers of OCUDU, found while its authors hand-ported the grammar. They
affect any other generated E2 service model there and are listed for whoever maintains that runtime.
The E2SM-DAPP codec does not depend on them.

| # | Helper | Problem | What the E2SM-DAPP codec does |
|---|---|---|---|
| 5.25 | the packer for an unconstrained integer | It sizes the values `2^(8k-1)` wrongly. `128` goes out as the single octet `0x80`, which a conforming peer reads as `-128`. Decode zero-extends, so negative values come back wrong | A local two's complement encoder and decoder. `128` encodes as `02 00 80` |
| 5.26 | the packer for an 8-bit integer with upper bound 255 | It treats the field as unbounded and writes nothing | `node-type` is held in a 16-bit integer while packing |
| 5.27 | the integer unpacker, extension path | It can reach an assertion on a long length read from the wire | Out-of-root values are rejected before that path |
| 5.28 | the string unpacker | It ignores the result of its length decode, so an out-of-range length is accepted. There is no alphabet check | A wrapper checks the size on decode. It checks the size and the PrintableString alphabet on encode |
| 5.29 | the unbounded octet string, length packer and unpacker | They cannot produce or parse OCTET STRINGs of 16384 octets or more | The codec refuses to emit such payloads (see 5.22) |

**6. What the reference test vectors prove and what they do not**

* They prove that libe3 and OCUDU **encode** every listed input to the exact bytes of flexric and
  **decode** those bytes back (see the
  [integrator guide](e2sm-dapp/integrator-guide.md#the-contract-the-golden-vectors)).
* flexric produces them, so they inherit its limits. There is no present `0`, no
  `ranFunction-Instance`, no control message above 16000 octets, no `e3-control-outcome` longer than 10
  octets and no extension bits.
* They say nothing about invalid input. Section 5 lists the places where the three codecs differ on it.
* The expected behavior on extension bits, trailing octets and outcome payloads above 127 octets
  (two-octet length form) comes from ITU-T X.691 and the ASN.1 runtime. It does not come from a vector.

**7. Open items**

| # | Item | Owner | Status |
|---|---|---|---|
| 7.1 | The real E3 link and the Spectrum codec are **out of scope** of the codec work of libe3 and OCUDU. The E2SM-DAPP codec does not touch E3 | | not scheduled |
| 7.2 | Decide the `data-size` rule: equal and enforced, or ignored | the specification owners | open. Recommendation: send equal values |
| 7.3 | Define the `node-plmn-id` packing and the `node-type` values | the specification owners | open |
| 7.4 | Fix the limits of flexric (2.2, 3.13) or document them as the limits of that implementation | maintainers of flexric | open |
| 7.5 | Wire the sweep of pending controls into a RAN, or remove it | maintainers of flexric and of RAN stacks | open |
| 7.6 | Add a free binding for the control outcome to the xApp framework | maintainers of the xApp framework | open |
| 7.7 | Extend the reference test vectors with cases that flexric cannot produce (present zero, instance, long payload outcome), from a second source | | not scheduled |
| 7.8 | The E3 side of OCUDU's E2SM-DAPP module: the indication source and the control sink that carry the dApp traffic. Only the no-op versions exist | maintainers of OCUDU | not in the module |

## Aerial: what to change to align

Every statement about Aerial is *Source* (dApps v1.2.1 `aed8e997`, agent Release 26.2.1 `1d15a7ec`),
and the rows are asks, not claims about what Aerial will do. The conformance test decodes the examples
of dApps v1.2.1 (`aed8e997`), so the difference in the first row is pinned for those examples.

At these commits Aerial names the granted lists of a subscription response `telemetryIdentifierList`
and `controlIdentifierList`, as libe3 does ([`e3_agent.cpp` L1586 to L1587](https://github.com/NVIDIA/aerial-cuda-accelerated-ran/blob/1d15a7ec60febce23f271a1e09b1a32a74976c33/cuPHY-CP/data_lake/e3_agent.cpp#L1586-L1587),
`e3_message_schemas.json`). dApps v1.1.0 named them `telemetryGrantedList` and `controlGrantedList`.
libe3 reads both, so that ask is gone.

| Where Aerial differs | What to change | Why |
|---|---|---|
| No `timestamp` in the schema; `subscriptionId` on an indication and `dAppIdentifier` on a message ack. libe3 has neither. OCUDU's grammar has `subscriptionId` on an indication as an addition after the extension marker ([`e3ap-shared-1.0.0.asn1` L117](https://gitlab.com/ocudu/work_groups/wg2_ai_ran/ocudu-dapp-platform/-/blob/6ec7204510d954beff2d91bcc8281379b4161c12/schemas/e3/e3ap-shared-1.0.0.asn1#L117)) | Add the optional `timestamp`. Drop `dAppIdentifier` on a message ack, which the grammars of libe3 and OCUDU do not have. Keep `subscriptionId` on an indication: whether E3AP takes it is decided with OCUDU's additions ([#176](https://github.com/wineslab/libe3/issues/176)), and libe3 reads past it until then ([#198](https://github.com/wineslab/libe3/issues/198)) | One schema that all three read without special cases |
| A negative setup response has no `ranIdentifier`. The grammar makes it mandatory, and Aerial writes it only in a positive response ([`e3_agent.cpp` L1294 to L1295](https://github.com/NVIDIA/aerial-cuda-accelerated-ran/blob/1d15a7ec60febce23f271a1e09b1a32a74976c33/cuPHY-CP/data_lake/e3_agent.cpp#L1294-L1295), [L1312 to L1315](https://github.com/NVIDIA/aerial-cuda-accelerated-ran/blob/1d15a7ec60febce23f271a1e09b1a32a74976c33/cuPHY-CP/data_lake/e3_agent.cpp#L1312-L1315), [#198](https://github.com/wineslab/libe3/issues/198)) | Write `ranIdentifier` in every setup response | libe3 writes it in both and reads a missing one as empty. A receiver that follows the grammar needs it |
| Sends the reason of a refusal as one string, `message`, on a negative setup response, subscription response and message ack ([#100](https://github.com/wineslab/libe3/issues/100)) | Send `cause` and `detail` as OCUDU's grammar has them: `detail` carries the text that `message` carries now, and `cause` is one of the `E3-Cause` names (in JSON its camel case name, for example `unsupportedRanFunction`, `unsupportedIdentifier`, `invalidRequest`). Keep `message` in the schema as deprecated. For a control, see the next row | libe3 now writes `cause` and `detail` and reads `message` as `detail`, so nothing breaks while Aerial keeps `message`, and a refusal then reads the same on all three RANs. Aerial's checks of the function, the empty list and the identifier ([#96](https://github.com/wineslab/libe3/issues/96)) already match libe3's and OCUDU's; only the spelling of the reason moves |
| Answers a control with a `messageAck`: always negative, "control actions not implemented", because the agent implements no controls ([#111](https://github.com/wineslab/libe3/issues/111), [#197](https://github.com/wineslab/libe3/issues/197); see "What a peer does not do"). The 25.3 agent answered with an `e3_control_response` | Answer a control that carries `requestAck` with an `E3-ControlResponse` as libe3's grammar has it, with `cause` and `detail`: `unsupportedRanFunction` today and `unsupportedIdentifier` for an unknown control id once it has controls. A `messageAck` only refuses a message that has no response of its own ([#191](https://github.com/wineslab/libe3/issues/191)) | A libe3 dApp reads the `messageAck` as before, and a libe3 RAN sends a response, to a dApp that asked and for a refusal either way |
| Accepts exactly the version `1.0.0` ([`handleSetupRequest`](https://github.com/NVIDIA/aerial-cuda-accelerated-ran/blob/1d15a7ec60febce23f271a1e09b1a32a74976c33/cuPHY-CP/data_lake/e3_agent.cpp#L1287-L1299), [#89](https://github.com/wineslab/libe3/issues/89)) | Accept any `1.` prefix, as OCUDU does | A version string can then flag a wire change without failing Aerial |
| No `dAppReport` or `xAppControlAction`, and no `sequenceId` ([#116](https://github.com/wineslab/libe3/issues/116)) | Add both messages with the mandatory `sequenceId` libe3 0.2.0 uses | The E2-E3 loop needs them; libe3 and OCUDU have the messages and the id |
| Answers nothing to a message that it does not take: a message that does not parse is logged ([`managerSubscriptionThread`](https://github.com/NVIDIA/aerial-cuda-accelerated-ran/blob/1d15a7ec60febce23f271a1e09b1a32a74976c33/cuPHY-CP/data_lake/e3_agent.cpp#L1003-L1008)), a `releaseMessage` for an unknown dApp is logged and dropped ([`releaseDapp`](https://github.com/NVIDIA/aerial-cuda-accelerated-ran/blob/1d15a7ec60febce23f271a1e09b1a32a74976c33/cuPHY-CP/data_lake/e3_agent.cpp#L1109-L1113)), and a type that it does not handle is not read ([`handleManagerMessage`](https://github.com/NVIDIA/aerial-cuda-accelerated-ran/blob/1d15a7ec60febce23f271a1e09b1a32a74976c33/cuPHY-CP/data_lake/e3_agent.cpp#L1024-L1092)). A message for a dApp that the agent does not own is ignored, because one dApp manager can talk to several agents ([#191](https://github.com/wineslab/libe3/issues/191)) | Refuse with a negative `messageAck`, with `cause` and `detail`, a message that the agent reads and cannot take, as libe3 and OCUDU do: `protocolError` for a message that does not parse or that a dApp does not send, and `setupRequired` or `invalidRequest` for a report or a release that it cannot take. `requestId` is the id of the refused message. A message that names a dApp of another agent stays unanswered | A dApp learns why the RAN dropped its message, from all three RANs |
| Has no `dAppInstance` in the setup request and no `ranInstance` in the setup response ([`handleSetupRequest`](https://github.com/NVIDIA/aerial-cuda-accelerated-ran/blob/1d15a7ec60febce23f271a1e09b1a32a74976c33/cuPHY-CP/data_lake/e3_agent.cpp#L1270-L1282), [L1309 to L1315](https://github.com/NVIDIA/aerial-cuda-accelerated-ran/blob/1d15a7ec60febce23f271a1e09b1a32a74976c33/cuPHY-CP/data_lake/e3_agent.cpp#L1309-L1315); [#187](https://github.com/wineslab/libe3/issues/187)) | Present a `dAppInstance` from the dApp manager, the same at every setup, and send a `ranInstance` that the agent makes again at each start in every positive setup response. In JSON each is 32 lowercase hexadecimal digits | A RAN can then tell a dApp that returns from a new one, and a dApp can tell a restarted RAN, which holds none of its subscriptions, from a link that was only interrupted |
| Gives every setup a new dApp id and keeps the registration of a dApp that set up before, with its subscriptions ([`handleSetupRequest`](https://github.com/NVIDIA/aerial-cuda-accelerated-ran/blob/1d15a7ec60febce23f271a1e09b1a32a74976c33/cuPHY-CP/data_lake/e3_agent.cpp#L1301-L1305); [#189](https://github.com/wineslab/libe3/issues/189)) | Recognize a returning dApp by its `dAppInstance`, as libe3 and OCUDU do: a setup with the `dAppInstance` of a registered dApp removes that dApp and its subscriptions. Where the agent sees a lost link, keep the dApp id and the subscription ids of the dApp for a grace time, 10 s by default, for a setup with the same `dAppInstance` | A dApp that restarts while it holds a subscription leaves the old subscription running, with its service model, until a release arrives |
| The dApp manager refuses a second subscription before it sends it ("limit one subscription per agent for now"), and the agent adds a subscription for every request, with no check for an existing one ([#97](https://github.com/wineslab/libe3/issues/97)) | Return the existing subscription in the agent on a repeat, as libe3 does | libe3 proposes the idempotent form. An agent that adds one per request gives a dApp that retries subscriptions it did not ask for, with ids it cannot tell apart |
| Keeps a quiet subscribed dApp alive and sends a `releaseMessage` when it drops one ([#90](https://github.com/wineslab/libe3/issues/90), [#91](https://github.com/wineslab/libe3/issues/91), [#93](https://github.com/wineslab/libe3/issues/93)) | Nothing for the idle rule: libe3 keeps a quiet subscribed dApp too, since 0.7.2 ([#190](https://github.com/wineslab/libe3/issues/190)), sends a `releaseMessage` before it drops a dApp with no subscription for 1800 s of silence, and counts only what the dApp sends | A dApp that crashed with a subscription stays in Aerial's agent, with its service model running, until a release arrives. A libe3 RAN on ZeroMQ has the same limit and offers `subscribed_dapp_idle_timeout_s` for it. A dApp that only watches for a release did not notice an OCUDU that closed the association. OCUDU at `6ec72045` sends a release before it closes an idle association ([source](https://gitlab.com/ocudu/work_groups/wg2_ai_ran/ocudu-dapp-platform/-/blob/6ec7204510d954beff2d91bcc8281379b4161c12/lib/dapp/e3/e3ap_sctp_server.cpp#L2580-2592)) |
| After a `releaseMessage` from the RAN, the dApp manager turns `auto_setup_active` and `auto_subscribe_active` off, and nothing turns them on again ([`ProcessE3Release`](https://github.com/NVIDIA/aerial-sample-apps/blob/aed8e9978b3cf376f3026883a8d4a1a9e4bb08c7/dapps/common/e3_manager/e3_manager.cpp#L956-L985); only the constructor sets them, L57 to L58). After a RAN restart an NVIDIA dApp stays down until a manual setup or a restart ([#192](https://github.com/wineslab/libe3/issues/192)) | Keep automatic setup and subscribe on after a release from the RAN, and set up again as after a lost link | A libe3 RAN sends a release to every dApp when it stops, since 0.7.3, and OCUDU does too. libe3's dApp role and the dApp library set up again after a release. libe3 adds no workaround |
| Sets no size limit on its ZeroMQ sockets: the agent's publisher has no `maxmsgsize` and no high-water mark and sends without looking at the result, and the dApp manager receives into a `zmq::message_t` of any size. It sends one JSON message per indication with an entry in `ues[]` for each UE, 593 octets for PUSCH and 641 for SRS (E3SM-L1-KPM Table 8-21). cuPHY bounds the entries, not the message: 192 transport blocks per cell group (256 with `ENABLE_64C`), 20 cells (40) and 512 SRS users. That makes a PUSCH indication of 192 UEs about 122 KB and an SRS one of 512 UEs about 328 KB; both are estimates from the code and the table, not measured. Read at the commits above, as cited on [#175](https://github.com/wineslab/libe3/issues/175) | Split the data of a slot over several indications, as E3SM-L1-KPM chapter 06 says ("Indications above the limits"), or cap `ues[]`, so that no message is above 262144 octets | libe3 refuses a PDU above 262144 octets on every link and encoding. An SRS indication above it is dropped with a log line, and the application is told through the dropped-message handler |
| Counts subscription ids with one 32-bit counter for the whole process: from 1, one more per subscription, never reused ([`e3_agent.cpp` L1177 to L1181](https://github.com/NVIDIA/aerial-cuda-accelerated-ran/blob/1d15a7ec60febce23f271a1e09b1a32a74976c33/cuPHY-CP/data_lake/e3_agent.cpp#L1177-L1181)). The schema gives the id no upper bound ([`e3_message_schemas.json` L224 to L227](https://github.com/NVIDIA/aerial-sample-apps/blob/aed8e9978b3cf376f3026883a8d4a1a9e4bb08c7/dapps/docs/e3_message_schemas.json#L224-L227), [#185](https://github.com/wineslab/libe3/issues/185)) | Keep the id in 1..65535: wrap after 65535, and skip an id that the dApp still holds. Give the id that range in the schema | E3AP gives a subscription id the range 1 to 65535 and makes it unique within its dApp. After 65535 subscriptions in one process, Aerial's ids leave that range |
| Defines its JSON in its own JSON Schema (draft-07), with no grammar behind it and no code that reads it ([`e3_message_schemas.json`](https://github.com/NVIDIA/aerial-sample-apps/blob/aed8e9978b3cf376f3026883a8d4a1a9e4bb08c7/dapps/docs/e3_message_schemas.json), [#199](https://github.com/wineslab/libe3/issues/199)) | Use libe3's JSON Schema, `messages/json/V1/e3ap-1.0.0.schema.json`, in place of its own. The rows above list where Aerial's messages differ from it | One definition of the JSON encoding, derived from the grammar, that a third JSON peer can follow and test against |
| Runs no test that compares an E3 message with an expected one. The examples file and the JSON Schema are documents only ([#200](https://github.com/wineslab/libe3/issues/200)) | Decode libe3's reference vectors, `tests/vectors/e3ap-1.0.0.json`, in CI: the JSON text of each vector. Refresh the copy with each libe3 release | A change of the JSON on either side then fails a test before it reaches a live link |
| ZMQ and JSON only ([#85](https://github.com/wineslab/libe3/issues/85)) | Nothing in libe3 or in Aerial. A RAN that serves Aerial and OCUDU runs one agent for each | Each peer talks to an agent configured for its link and encoding |

## OCUDU: what to change to align

Every statement about OCUDU is *Source* (dApp platform `6ec72045`), and the rows are asks.

| Where OCUDU differs | What to change | Why |
|---|---|---|
| E2SM-DAPP: OCUDU announces RAN function revision 1 in the E2 Setup and advances the revision by one before each RIC Service Update, so its first update carries revision 2. flexric and OAI keep 1 ([`e2sm_dapp_asn1_packer.cpp` L67 to L70](https://gitlab.com/ocudu/work_groups/wg2_ai_ran/ocudu-dapp-platform/-/blob/6ec7204510d954beff2d91bcc8281379b4161c12/lib/e2/e2sm/e2sm_dapp/e2sm_dapp_asn1_packer.cpp#L67-70), [`e2sm_dapp_impl.cpp` L202 to L203](https://gitlab.com/ocudu/work_groups/wg2_ai_ran/ocudu-dapp-platform/-/blob/6ec7204510d954beff2d91bcc8281379b4161c12/lib/e2/e2sm/e2sm_dapp/e2sm_dapp_impl.cpp#L202-203); [#207](https://github.com/wineslab/libe3/issues/207)) | Send the revision of the E2SM-DAPP documents as the RAN function revision. It stays 1 until the documents move to version 2 | The revision follows the version of the documents, not the count of RIC Service Updates. See item 3.10 of [E2SM-DAPP](#e2sm-dapp) |
| E2SM-DAPP: OCUDU checks the `PrintableString` alphabet of a name on encode, and only the length on decode, so it decodes a name with a character outside the alphabet ([`e2sm_dapp.cpp` L143 to L160](https://gitlab.com/ocudu/work_groups/wg2_ai_ran/ocudu-dapp-platform/-/blob/6ec7204510d954beff2d91bcc8281379b4161c12/lib/asn1/e2sm/e2sm_dapp.cpp#L143-160); [#208](https://github.com/wineslab/libe3/issues/208)) | Check the `PrintableString` alphabet on decode, and refuse such a name | libe3's E2SM-DAPP specification says that a receiver refuses such a name, and libe3's codec does (item 5.5 of [E2SM-DAPP](#e2sm-dapp)). A decoder that accepts it gives a value that no encoder writes again. In the long term, libe3 proposes `OCTET STRING` for these names, so that no alphabet applies |
| E3AP: OCUDU pins the vectors of libe3 0.6.0 (`2d337a4`) and publishes no octets of its own codec ([#200](https://github.com/wineslab/libe3/issues/200)) | Take the pinned libe3 vectors from `tests/vectors/e3ap-1.0.0.json` at the libe3 release that OCUDU targets; `scripts/regen_libe3_vectors.py` already rewrites them when the libe3 submodule moves. Publish the octets that OCUDU's own codec writes for the same PDUs | libe3 then decodes OCUDU's octets in CI, as it decodes Aerial's examples, and a change on either side fails a test |

At `6ec72045`, OCUDU's E3AP grammar is libe3's grammar, which has not changed since libe3 0.6.0, with
OCUDU's additions after each extension marker (`schemas/e3/e3ap-shared-1.0.0.asn1`;
`schemas/e3/interop/libe3/README.md`). OCUDU has no separate libe3-compatible mode. Each E3AP ask
that libe3 made of OCUDU at `38fc00bb526c` is met at `6ec72045`:

| Ask at `38fc00bb526c` | What OCUDU does at `6ec72045` | Source |
|---|---|---|
| `periodicity` in microseconds, `0..60000000` ([#98](https://github.com/wineslab/libe3/issues/98)) | Microseconds, `0..60000000`, in requests and responses | [`e3ap-shared-1.0.0.asn1` L53](https://gitlab.com/ocudu/work_groups/wg2_ai_ran/ocudu-dapp-platform/-/blob/6ec7204510d954beff2d91bcc8281379b4161c12/schemas/e3/e3ap-shared-1.0.0.asn1#L53), [`e3ap-shared-1.0.0.asn1` L87](https://gitlab.com/ocudu/work_groups/wg2_ai_ran/ocudu-dapp-platform/-/blob/6ec7204510d954beff2d91bcc8281379b4161c12/schemas/e3/e3ap-shared-1.0.0.asn1#L87); `e3ap_protocol.h` L325 to L327 |
| One pool of dApp ids, `1..65535`, for every peer ([#99](https://github.com/wineslab/libe3/issues/99)) | One pool, `1..65535`. A never-used id first, then the one freed longest ago, after `identifier_quarantine` (default 60 s) | [`e3ap_sctp_server.cpp` L555 to L572](https://gitlab.com/ocudu/work_groups/wg2_ai_ran/ocudu-dapp-platform/-/blob/6ec7204510d954beff2d91bcc8281379b4161c12/lib/dapp/e3/e3ap_sctp_server.cpp#L555-572); `e3ap_sctp_server.h` L205 |
| `OCTET STRING` setup names and versions, libe3's bounds, no clamp of `subscriptionTime` ([#108](https://github.com/wineslab/libe3/issues/108), [#113](https://github.com/wineslab/libe3/issues/113)) | libe3's types and bounds; `subscriptionTime` `0..86400` | [`e3ap-shared-1.0.0.asn1` L245 to L246](https://gitlab.com/ocudu/work_groups/wg2_ai_ran/ocudu-dapp-platform/-/blob/6ec7204510d954beff2d91bcc8281379b4161c12/schemas/e3/e3ap-shared-1.0.0.asn1#L245-246), [`e3ap-shared-1.0.0.asn1` L52](https://gitlab.com/ocudu/work_groups/wg2_ai_ran/ocudu-dapp-platform/-/blob/6ec7204510d954beff2d91bcc8281379b4161c12/schemas/e3/e3ap-shared-1.0.0.asn1#L52) |
| The timestamp in the root of the `E3-PDU` ([#114](https://github.com/wineslab/libe3/issues/114)) | In the root | [`e3ap-shared-1.0.0.asn1` L288 to L290](https://gitlab.com/ocudu/work_groups/wg2_ai_ran/ocudu-dapp-platform/-/blob/6ec7204510d954beff2d91bcc8281379b4161c12/schemas/e3/e3ap-shared-1.0.0.asn1#L288-290) |
| A closed `E3-ResponseCode` ([#115](https://github.com/wineslab/libe3/issues/115)) | Closed, `{ positive, negative }` | [`e3ap-shared-1.0.0.asn1` L251](https://gitlab.com/ocudu/work_groups/wg2_ai_ran/ocudu-dapp-platform/-/blob/6ec7204510d954beff2d91bcc8281379b4161c12/schemas/e3/e3ap-shared-1.0.0.asn1#L251) |
| A wire guide that describes libe3 as it is | The guide describes libe3 0.6.0 | [`e3_wire.md` L21 to L27](https://gitlab.com/ocudu/work_groups/wg2_ai_ran/ocudu-dapp-platform/-/blob/6ec7204510d954beff2d91bcc8281379b4161c12/docs/dapp/e3_wire.md#L21-27) |
| asn1c `e4ee5e4` ([#109](https://github.com/wineslab/libe3/issues/109)) | The asn1c submodule is at `e4ee5e4`. OCUDU's build adds a patch so that its APER decoder skips every unknown extension addition | `third_party/asn1c`; `cmake/modules/asn1c-patches/0001-aper-skip-every-unknown-extension-addition.patch` |
| One SCTP association per dApp, one PDU per message, payload protocol id `0x00E3A001`, indications on stream 1 ([#104](https://github.com/wineslab/libe3/issues/104) to [#107](https://github.com/wineslab/libe3/issues/107)) | The same. OCUDU records runs of libe3 0.6.0's dApp against its agent over SCTP and over libe3's ZMQ link; libe3 has not run them | [`e3_wire.md` L118](https://gitlab.com/ocudu/work_groups/wg2_ai_ran/ocudu-dapp-platform/-/blob/6ec7204510d954beff2d91bcc8281379b4161c12/docs/dapp/e3_wire.md#L118); `tests/interop/libe3/README.md` |
| `sequenceId` on the report, the xApp control and the dApp control ([#116](https://github.com/wineslab/libe3/issues/116)) | Mandatory on the report and the xApp control, optional on the dApp control | [`e3ap-shared-1.0.0.asn1` L141](https://gitlab.com/ocudu/work_groups/wg2_ai_ran/ocudu-dapp-platform/-/blob/6ec7204510d954beff2d91bcc8281379b4161c12/schemas/e3/e3ap-shared-1.0.0.asn1#L141), [`e3ap-shared-1.0.0.asn1` L168](https://gitlab.com/ocudu/work_groups/wg2_ai_ran/ocudu-dapp-platform/-/blob/6ec7204510d954beff2d91bcc8281379b4161c12/schemas/e3/e3ap-shared-1.0.0.asn1#L168), [`e3ap-shared-1.0.0.asn1` L179](https://gitlab.com/ocudu/work_groups/wg2_ai_ran/ocudu-dapp-platform/-/blob/6ec7204510d954beff2d91bcc8281379b4161c12/schemas/e3/e3ap-shared-1.0.0.asn1#L179) |
| Fragments, bulk data and instance fields optional and negotiated at setup ([#110](https://github.com/wineslab/libe3/issues/110), [#112](https://github.com/wineslab/libe3/issues/112)) | Sent only to a peer that stated the capability in its setup request | `docs/dapp/e3_alignment.md` (Decisions); [`e3ap_sctp_server.cpp` L1399 to L1408](https://gitlab.com/ocudu/work_groups/wg2_ai_ran/ocudu-dapp-platform/-/blob/6ec7204510d954beff2d91bcc8281379b4161c12/lib/dapp/e3/e3ap_sctp_server.cpp#L1399-1408) |
| One `E3-ControlResponse` for a control that sets `requestAck` ([#111](https://github.com/wineslab/libe3/issues/111)) | One `E3-ControlResponse`, and none before it. A `messageAck` only refuses a report, a release or a PDU that does not decode | [`e3ap_sctp_server.cpp` L1965 to L2000](https://gitlab.com/ocudu/work_groups/wg2_ai_ran/ocudu-dapp-platform/-/blob/6ec7204510d954beff2d91bcc8281379b4161c12/lib/dapp/e3/e3ap_sctp_server.cpp#L1965-2000), [`e3ap_sctp_server.cpp` L980 to L995](https://gitlab.com/ocudu/work_groups/wg2_ai_ran/ocudu-dapp-platform/-/blob/6ec7204510d954beff2d91bcc8281379b4161c12/lib/dapp/e3/e3ap_sctp_server.cpp#L980-995) |
| A `releaseMessage` before the RAN closes the association ([#90](https://github.com/wineslab/libe3/issues/90), [#93](https://github.com/wineslab/libe3/issues/93)) | A release before an idle close and on `stop()`. None for a setup timeout, a bad PDU or a peer without a role | [`e3ap_sctp_server.cpp` L1050 to L1059](https://gitlab.com/ocudu/work_groups/wg2_ai_ran/ocudu-dapp-platform/-/blob/6ec7204510d954beff2d91bcc8281379b4161c12/lib/dapp/e3/e3ap_sctp_server.cpp#L1050-1059), [`e3ap_sctp_server.cpp` L2581 to L2592](https://gitlab.com/ocudu/work_groups/wg2_ai_ran/ocudu-dapp-platform/-/blob/6ec7204510d954beff2d91bcc8281379b4161c12/lib/dapp/e3/e3ap_sctp_server.cpp#L2581-2592), [`e3ap_sctp_server.cpp` L2799 to L2818](https://gitlab.com/ocudu/work_groups/wg2_ai_ran/ocudu-dapp-platform/-/blob/6ec7204510d954beff2d91bcc8281379b4161c12/lib/dapp/e3/e3ap_sctp_server.cpp#L2799-2818) |
| End a subscription when its `subscriptionTime` is up ([#95](https://github.com/wineslab/libe3/issues/95)) | Ends it, counted from admission, and sends nothing | [`e3ap_sctp_server.cpp` L1466 to L1467](https://gitlab.com/ocudu/work_groups/wg2_ai_ran/ocudu-dapp-platform/-/blob/6ec7204510d954beff2d91bcc8281379b4161c12/lib/dapp/e3/e3ap_sctp_server.cpp#L1466-1467), [`e3ap_sctp_server.cpp` L1703 to L1716](https://gitlab.com/ocudu/work_groups/wg2_ai_ran/ocudu-dapp-platform/-/blob/6ec7204510d954beff2d91bcc8281379b4161c12/lib/dapp/e3/e3ap_sctp_server.cpp#L1703-1716) |
| Return the existing subscription on a repeat ([#97](https://github.com/wineslab/libe3/issues/97)) | Returns the held subscription for a request equal in every parameter but `subscriptionTime`, also at the limit per dApp | [`e3ap_sctp_server.cpp` L135 to L165](https://gitlab.com/ocudu/work_groups/wg2_ai_ran/ocudu-dapp-platform/-/blob/6ec7204510d954beff2d91bcc8281379b4161c12/lib/dapp/e3/e3ap_sctp_server.cpp#L135-165), [`e3ap_sctp_server.cpp` L1537 to L1549](https://gitlab.com/ocudu/work_groups/wg2_ai_ran/ocudu-dapp-platform/-/blob/6ec7204510d954beff2d91bcc8281379b4161c12/lib/dapp/e3/e3ap_sctp_server.cpp#L1537-1549) |
| Accept a control id that the RAN function advertises in a subscription ([#96](https://github.com/wineslab/libe3/issues/96)) | Accepts it. An unadvertised id gets `unsupportedIdentifier`, a request with no id `invalidRequest` | [`e3ap_sctp_server.cpp` L1364 to L1382](https://gitlab.com/ocudu/work_groups/wg2_ai_ran/ocudu-dapp-platform/-/blob/6ec7204510d954beff2d91bcc8281379b4161c12/lib/dapp/e3/e3ap_sctp_server.cpp#L1364-1382) |
| `cause` and `detail` where libe3's grammar has them ([#100](https://github.com/wineslab/libe3/issues/100)) | libe3's additions come first in every message, OCUDU's after them | `schemas/e3/interop/libe3/README.md`; [`e3ap-shared-1.0.0.asn1` L83 to L90](https://gitlab.com/ocudu/work_groups/wg2_ai_ran/ocudu-dapp-platform/-/blob/6ec7204510d954beff2d91bcc8281379b4161c12/schemas/e3/e3ap-shared-1.0.0.asn1#L83-90) |

## Change ledger

One row for every change that alters the wire format or something a peer can observe. Add a row in
the same PR as the change. Newest first.

**PR** is the pull request that carries the change's commits. A change that came without one names
its commit. **Who has to act** names the components that must be rebuilt together or that will
notice. **Since** is the first libe3 version that carries the change. It comes from git: it is the
first tag that contains the change's commit (`git tag --contains <commit>`). For a commit that no
tag contains yet, it is the version that the first change of `VERSION` at or after that commit
sets. Each tag is the version in its `VERSION` file.

| Change | PR | Kind | Who has to act | Since |
|---|---|---|---|---|
| E2SM-DAPP: the static codec keeps its asn1c runtime to itself. `liblibe3_e2sm_dapp.a` carried the runtime under its usual names with hidden visibility, which does not separate two runtimes in one static link: behind another runtime of another layout, the codec called that one and crashed in `asn_check_constraints`. The symbols of the runtime and of the generated types now have the prefix `libe3_e2sm_dapp_rt_` in the archive. The C++ and C API of the codec, `libe3::e2sm_dapp_shared` and the encoded bytes do not change. `libe3.a` is not changed: it still shares one runtime with whatever a program links statically next to it ([#250](https://github.com/wineslab/libe3/issues/250)) | [#253](https://github.com/wineslab/libe3/pull/253) | ABI and build | **FlexRIC has to change before it uses this version.** At `170a1877` the Spectrum codec of its `dapp_sm` compiles 7 generated files and no runtime, and took the runtime from this archive, whose layout is another one (FlexRIC's files come from asn1c 0.9.29), so it crashed when it encoded a Spectrum payload. Now `dapp_sm_static` fails to link with `undefined reference to 'asn_DEF_NativeInteger'` and others, and `libdapp_sm.so` links but fails to load with `undefined symbol`, unless the program that loads it exports an asn1c runtime. The runtime that it needs is in its tree: with all of `compiled_output/*.c` compiled into `e2sm_dapp_e3_spectrum_asn1_obj`, its `test_dapp_sm` passes. OAI's gNB gets the codec through FlexRIC: it needs that FlexRIC and a rebuild, and can link the static codec after its own asn1c 0.9.29 runtimes. OCUDU and Aerial do not use this library. A build of libe3 with the codec needs `nm` and `objcopy` | 0.7.6 |
| E2SM-DAPP: the static codec declares libm. Its asn1c runtime calls `ilogb` and others. `libe3::e2sm_dapp` now puts `-lm` after the archive, and `libe3_e2sm_dapp.pc` has `Libs.private: -lm`, which `pkg-config --static` prints. A C project that linked the archive with `--as-needed` failed with `undefined reference to symbol 'ilogb'` ([#249](https://github.com/wineslab/libe3/issues/249)) | [#253](https://github.com/wineslab/libe3/pull/253) | Build | Nothing on the wire. Nobody has to change: a consumer that adds `-lm` after the archive itself can drop it. FlexRIC at `170a1877` links its `test_dapp_sm` with no change for this | 0.7.6 |
| E3AP: a returning dApp keeps its ids, as in OCUDU. When the POSIX or io_uring connection of a dApp that presented a `dAppInstance` closes without a release, a libe3 RAN removes the dApp and its subscriptions and keeps its dApp id and subscription ids for the new setting `dapp_restore_grace_s` (default 10 s, OCUDU's `restore_grace`; 0 is off). A setup with the same `dAppInstance` in that time gets the same dApp id, and a subscription request equal to one that the dApp held (RAN function, identifier lists, periodicity) gets the same subscription id. After the grace the dApp id is held for `dapp_id_hold_s`. A setup with the `dAppInstance` of a registered dApp removes that dApp and its subscriptions and closes its POSIX or io_uring connection, as OCUDU does, and gets a new id ([#189](https://github.com/wineslab/libe3/issues/189)) | [#247](https://github.com/wineslab/libe3/pull/247) | Behavior, C++ API, C API, libe3py, specification | Nothing changes on the wire. A dApp subscribes again after every new setup: libe3 leaves that to the application, and the dApp library does so since its 0.5.4. OAI's E3 agent gets the rule when it rebuilds libe3. A dApp that returns within the grace has the id it had, not a new one. On ZeroMQ a libe3 dApp that starts again now replaces its old registration, which no longer stays until the idle time. Two dApps that present one `dAppInstance` now push each other out, since each registers again when the RAN closes its connection; OCUDU also compares the address or certificate of the dApp, and a libe3 dApp makes a random `dAppInstance`. New API: `E3Config::dapp_restore_grace_s`; `set_dapp_restore_grace` and `dapp_restore_grace_s` at the end of `e3_config_t`, which grows by two fields; the virtual `E3Connector::close_peer`, which a connector outside libe3 may override; a zeroed `e3_config_t` keeps the 10 s default. OCUDU at `6ec72045` does the same and needs no change. Aerial is asked to recognize a returning dApp | 0.7.5 |
| E3AP: OCUDU's `dAppInstance` (setup request) and `ranInstance` (setup response), with OCUDU's meaning, and OCUDU's `capabilities` before each, in OCUDU's place after the extension marker, with OCUDU's types `E3-Identifier` (16 octets) and `E3-Capabilities`. Protobuf: fields 100 and 101 of both messages; JSON: `dAppInstance` and `ranInstance` as 32 lowercase hexadecimal digits, no `capabilities`. A libe3 dApp makes its `dAppInstance` at random once per agent and presents it at every setup. A libe3 RAN makes a new `ranInstance` at random at every `start()` and sends it in every positive setup response. A libe3 dApp that sees another `ranInstance` than at its previous setup logs a warning and calls the new RAN-restart handler, before the setup response handler. libe3 reads `capabilities`, does not act on it and does not send it ([#187](https://github.com/wineslab/libe3/issues/187)) | [#246](https://github.com/wineslab/libe3/pull/246) | Wire, behavior, API, specification | An older peer ignores the new fields, in every encoding. The APER octets of a setup response that carries an extension addition change: the presence bitmap has a bit for each of the 4 additions that libe3 declares now, not 2 (a negative response: `03` becomes `07`). Every APER decoder reads it, as libe3 already reads OCUDU's 7 bits. A setup request with `dAppInstance` is the same octets as OCUDU's. New API: `E3Agent::set_ran_restart_handler`, `E3_EVENT_RAN_RESTARTED`, `SetupRequest::dapp_instance`, `SetupResponse::ran_instance`, and a last parameter of `encode_setup_request` and `encode_setup_response`, so code built against an older libe3 is rebuilt. OAI's E3 agent and the dApp library get both fields when they rebuild libe3. OCUDU at `6ec72045` reads `dAppInstance` from any dApp, and sends `ranInstance` only to a dApp that sent `capabilities`. Aerial is asked to add both. No new setting | 0.7.5 |
| E3AP: `E3-MessageAck` is no longer deprecated. A libe3 RAN refuses with a negative `E3-MessageAck`, with `cause` and `detail`, a message that has no response of its own: a report from a connection that did not complete setup (`setupRequired`), a report or a release that names another dApp (`invalidRequest`), a message that a dApp does not send and a PDU that does not decode (`protocolError`). `requestId` is the id of the refused message, or a new id when the RAN cannot read it. The RAN sends the ack on the connection of the message, or to every dApp on ZeroMQ. It sends no positive ack, and it ignores an ack from a dApp. A libe3 dApp gives its ack handler only an ack whose `requestId` names one of the last 1024 messages that it sent. The ack handler, `E3_EVENT_MESSAGE_ACK` and the three grammars are no longer marked deprecated; the helpers that send an ack still are. VERSION 0.7.5 ([#191](https://github.com/wineslab/libe3/issues/191)) | [#245](https://github.com/wineslab/libe3/pull/245) | Behavior, specification | Nothing changes on the wire: the message is the one of 0.5.0. A libe3 dApp before 0.7.5 gives every ack to its handler with a warning, those for other dApps included. A libe3 RAN before 0.7.5 drops these messages with no answer. OCUDU at `6ec72045` sends the same refusals and needs no change. Aerial is asked to send them. The dApp library is to report a refusal to its application. No new setting | 0.7.5 |
| Tests: libe3 publishes reference vectors for its peers, `tests/vectors/e3ap-1.0.0.json`: the APER octets, the Protobuf octets and the JSON text that its encoders write for 26 E3-PDUs. The PDUs move from `tests/test_asn1_golden.cpp` to `tests/e3ap_golden_pdus.hpp`, which both tests read; six new PDUs carry payloads that are JSON text. `test_e3ap_vectors` checks every encoder of the build against the file. Aerial's examples move from dApps v1.1.0 to v1.2.1 ([#200](https://github.com/wineslab/libe3/issues/200)) | [#243](https://github.com/wineslab/libe3/pull/243) | Tests, nothing on the wire | OCUDU and Aerial can pin the file. The 20 earlier PDUs keep their APER bytes | 0.7.4 |
| E3AP: JSON is for development, for debugging and for peers that support no other encoding, not for deployment, which uses APER or Protobuf. The JSON encoding is not JER. The JSON Schema `messages/json/V1/e3ap-1.0.0.schema.json` states what a sender writes, and a test checks libe3's JSON encoder against it ([#199](https://github.com/wineslab/libe3/issues/199)) | [#242](https://github.com/wineslab/libe3/pull/242) | Specification | A JSON peer can validate its messages against the schema. Aerial is asked to use it in place of its own. Nothing changes on the wire. `./build_libe3 -I` installs the Python module jsonschema for the test | 0.7.4 |
| E3AP: a subscription identifier is unique within its dApp. The dApp identifier and the subscription identifier together identify a subscription, and two dApps can hold the same subscription identifier. The E3 Agent assigns one in 1..65535 that the dApp does not hold; the specification no longer requires the lowest free number ([#185](https://github.com/wineslab/libe3/issues/185)) | [#240](https://github.com/wineslab/libe3/pull/240) | Specification | A tool or a dApp that keys subscriptions by the subscription identifier alone adds the dApp identifier. OCUDU at `6ec72045` already counts for each dApp. libe3 does not change: it still assigns the lowest number that no dApp holds | 0.7.4 |
| E3SM-SPEC: the RAN clears a PRB block or a sensing policy when its `validityPeriod` runs out, as OCUDU does. A block or a policy without `validityPeriod` does not expire, and a new one replaces the period of the one before it. The specification said that the RAN does not use the field. The unit stays milliseconds, 1..3600000 ([#217](https://github.com/wineslab/libe3/issues/217)) | [#239](https://github.com/wineslab/libe3/pull/239) | Specification | A RAN that implements E3SM-SPEC. OCUDU at `6ec72045` already does this. OAI's E3 agent, at the revisions on this page, takes seconds and ignores the field. A dApp that sends `validityPeriod` gets its control ended after that many milliseconds. libe3 does not change | 0.7.4 |
| libe3's APER decoder skips every extension addition that its grammar does not declare. It skipped only the first one in a SEQUENCE and read the next as whatever followed, so a setup response whose first RAN function entry carried two of OCUDU's additions (`ranFunctionName`, `ranFunctionVersion`, `ranFunctionOid`) and was followed by another entry failed with `DECODE_FAILED`. `build_libe3 -I` and `scripts/wheel_deps.sh` apply `scripts/asn1c-patches/0001-aper-skip-every-unknown-extension-addition.patch` (the same fix as OCUDU's asn1c patch) to the pinned asn1c, and CMake warns when the asn1c it uses has the defect. No encoded byte changes ([#178](https://github.com/wineslab/libe3/issues/178)) | [#235](https://github.com/wineslab/libe3/pull/235) | Behavior, build | Run `./build_libe3 -I` again: the asn1c stamp names the patches, so the asn1c in `/opt/libe3/asn1c` is rebuilt with them, and the CI caches miss once. A build with another asn1c (OAI's `/opt/asn1c`, `-DASN1C_EXEC`) keeps the defect until that asn1c is patched; CMake says so. OAI's E3 agent and the dApp library get the fix when they rebuild libe3. A libe3 dApp of this version decodes a setup response that carries them, so OCUDU can stop gating them behind the capabilities exchange for it. The asn1c move to v1.5.4 ([#163](https://github.com/wineslab/libe3/issues/163)) keeps the patch unless the release contains the fix | 0.7.4 |
| A libe3 RAN holds the id of a removed dApp (released, released for being quiet, or its POSIX connection closed) for `dapp_id_hold_s` before a new dApp gets it. The default is 60 s, OCUDU's `identifier_quarantine`; 0 gives the id to the next dApp at once, as before. A new dApp gets the lowest id that is neither in use nor held, so ids stay low. Setup is refused with `resourceExhausted` only when every id is in use or held. `stop()` forgets the held ids. Also in `e3_config_t`, with the flag `set_dapp_id_hold` ([#188](https://github.com/wineslab/libe3/issues/188)) | [#236](https://github.com/wineslab/libe3/pull/236) | Behavior, C++ API, C API, libe3py | A dApp that sets up within 60 s of another dApp's removal gets a different id than before, so a late message or an xApp control relayed through E2SM-DAPP that names the old id finds no dApp instead of the new one. OAI's E3 agent and the dApp library rebuilt together with the new `E3Config` and `e3_config_t`, which grows by two fields; a zeroed `e3_config_t` keeps the 60 s default. Nothing on the wire changes but the value of `dAppIdentifier` | 0.7.2 |
| A libe3 RAN no longer releases a quiet dApp that holds a live subscription, as Aerial and OCUDU do. `dapp_idle_timeout_s` (default 1800 s) now applies to a dApp with no subscription only, and its time restarts when the dApp's last subscription runs out. The new `E3Config::subscribed_dapp_idle_timeout_s` (default 0, never), also in `e3_config_t`, releases a quiet subscribed dApp too, for a ZeroMQ RAN that cannot see a closed connection ([#190](https://github.com/wineslab/libe3/issues/190)) | [#236](https://github.com/wineslab/libe3/pull/236) | Behavior, C++ API, C API, libe3py | A dApp that subscribes and then only listens, such as NVIDIA's sample dApps, is no longer released after 30 minutes. On ZeroMQ, a subscribed dApp that has gone away keeps its Service Models running until the RAN stops, unless the RAN sets the new time. OAI's E3 agent and the dApp library rebuilt together with the new `E3Config` and `e3_config_t`, which grows by one field; a zeroed `e3_config_t` keeps the default. Nothing on the wire | 0.7.2 |
| A libe3 RAN sends an `E3-ReleaseMessage` to every dApp that is set up when `stop()` runs, as OCUDU does, and waits up to 500 ms for the outbound thread to send them before it shuts the connector down. A RAN with no dApp stops as before. A ZMQ outbound socket now lingers up to 100 ms when it is closed, so that the last release leaves ([#192](https://github.com/wineslab/libe3/issues/192)) | [#237](https://github.com/wineslab/libe3/pull/237) | Behavior | A dApp that saw a lost link when the RAN stopped now reports `RELEASED_BY_RAN`, and a libe3 dApp registers again as after any release. NVIDIA's dApp manager turns automatic setup and subscribe off for good after a release from the RAN (`e3_manager.cpp`, `ProcessE3Release`), so an NVIDIA dApp stays down after a libe3 RAN restarts until NVIDIA keeps automatic setup on; libe3 adds no workaround. No new setting, no new field in `E3Config` or `e3_config_t`, nothing on the wire but the release. OAI's E3 agent calls `stop()` from `e3_destroy()`, so it releases its dApps with no source change | 0.7.3 |
| The largest E3-PDU is 262144 octets on every encoding and every link. It was 65536 on ASN.1 and on the POSIX links and 60000 on ZeroMQ, so a setup response of 60 functions with full identifier lists (about 65 KB) failed to encode under APER. The APER encoder grows its output to the size of the PDU instead of filling a 64 KiB buffer, and a PDU above the limit fails with `ENCODE_FAILED` and a log line that names the limit. A RAN whose setup response is above the limit leaves out the last functions instead of ending the process. IPC sockets raise their send buffer to 512 KiB, since a sequenced-packet message must fit the 208 KiB default of Linux. ZeroMQ receives by message, so nothing is cut at 60000 octets, which a libe3 dApp subscribed to Aerial's agent lost ([#138](https://github.com/wineslab/libe3/issues/138), [#175](https://github.com/wineslab/libe3/issues/175)). The ASN.1, JSON and Protobuf encoders each refuse a PDU above the limit on encode and on decode, with a log line that names the size and the limit. A ZeroMQ message above the limit is delivered to the encoder and refused there, and the connection stays; libzmq cuts the connection of a peer that sends more than 1 MiB (four times the limit), with no log line. A ZeroMQ send above the limit fails with `INVALID_PARAM`. The application is told of each message dropped for its length through `E3Agent::set_message_dropped_handler`, with the reason, the size (0 where the link cannot say) and the limit, in the C API through `e3_agent_set_message_dropped_handler` (RAN side), and in the Python session through an `E3_EVENT_MESSAGE_DROPPED` event | [#233](https://github.com/wineslab/libe3/pull/233) | Behavior, wire limit | A libe3 RAN and a libe3 dApp, built from this change, set up and exchange PDUs up to 262144 octets. Aerial's agent sets no limit of its own and an SRS indication of more than about 400 UEs is above this one: see "Aerial: what to change to align". A peer built before it refuses a PDU above 65536 on POSIX and above 60000 on ZeroMQ, as it did. Whether OCUDU's and Aerial's agents accept a PDU above 65536 octets was not checked; a libe3 RAN that advertises more than that may not set up with them. `ranFunctionData` is still at most 32768 octets per function ([#113](https://github.com/wineslab/libe3/issues/113)). io_uring registered buffers (`LIBE3_URING_FIXED_BUFFERS`, off by default) pin 256 to 512 KiB per connection instead of 64 to 128 KiB | 0.7.2 |
| A libe3 RAN refuses a second SetupRequest on a connection that already holds a registered dApp: it answers with a negative SetupResponse that has the cause `SETUP_ALREADY_COMPLETE` (`setupAlreadyComplete`) and no dApp id, and registers no second dApp. It sent no such cause and registered another dApp. The RAN's ZeroMQ setup socket is a ROUTER now, not a REP, so that it can name the connection of a request; a REQ peer talks to it as before ([#160](https://github.com/wineslab/libe3/issues/160)) | [#232](https://github.com/wineslab/libe3/pull/232) | Behavior, ZeroMQ setup socket | A dApp that sends a second SetupRequest on one connection, and does not read the refusal, is no longer registered twice. A libe3 dApp ignores a SetupResponse that comes after its setup and so is not affected; any other dApp that reads setup responses at any time should expect this cause. A retry that a dApp sends on a new ZeroMQ REQ socket, or on a new connection, is a new association and is still registered again; #93 covers the registration it leaves behind. A ZeroMQ peer that is not a REQ or DEALER socket has to send the frames of one of those. Nothing on the ASN.1, JSON or Protobuf wire changes, the cause is in the grammar already. OAI's E3 agent and the dApp library need no change | 0.7.2 |
| The IPC socket file of a POSIX or io_uring libe3 RAN has mode 0666 after bind, whatever the umask of the RAN. It had the mode of the RAN's umask, so under `sudo` (umask 022) a dApp of another user failed to connect with `CONNECTION_FAILED`. If the `chmod` fails, the RAN fails to listen. ZeroMQ's IPC sockets were already 0666 ([#168](https://github.com/wineslab/libe3/issues/168)) | [#231](https://github.com/wineslab/libe3/pull/231) | Behavior (IPC socket file mode) | A dApp of any local user can now connect to a libe3 RAN's IPC socket. A deployment that relied on the umask to keep other users off the E3 link has to restrict the directory of the socket (`/tmp/dapps` is open to every user today) instead. The sticky bit on that directory is not part of this change. Nothing on the wire changes and nothing has to be rebuilt | 0.7.2 |
| A libe3 RAN answers a SubscriptionDelete that names a dApp it has not registered with a negative response, the cause `SETUP_REQUIRED` and the detail "complete setup before deleting a subscription", and removes nothing. It answered `NOT_FOUND`, as it still does for a registered dApp that deletes a subscription it does not hold; the subscription and control handlers already answered `SETUP_REQUIRED` ([#157](https://github.com/wineslab/libe3/issues/157)) | [#230](https://github.com/wineslab/libe3/pull/230) | Behavior | A dApp that reads `NOT_FOUND` to a delete as "already gone" and sends deletes before it has set up, or after the RAN removed it, now gets `SETUP_REQUIRED` and has to set up again first. A libe3 dApp registers again by itself. Nothing on the wire changes and nothing has to be rebuilt in OAI's E3 agent or the dApp library | 0.7.2 |
| `stop()` of a RAN agent, and so its destructor, removes only the Service Models that agent registered through `register_sm()`. It cleared the whole process-wide registry, so stopping or destroying one RAN agent, even one that never started, left every other RAN agent in the process with no Service Model ([#161](https://github.com/wineslab/libe3/issues/161)) | [#227](https://github.com/wineslab/libe3/pull/227) | Behavior, C++ API, C API, libe3py | A program that runs several RAN agents in one process keeps the Service Models of the others when one stops. A Service Model registered straight on `SmRegistry::instance()`, not through `register_sm()`, is no longer removed by a `stop()`: remove it with `unregister_sm()` or `clear()`. Nothing on the wire, and nothing to rebuild in OAI's E3 agent or the dApp library | 0.7.2 |
| `wait_for_setup()` returns `CONNECTION_FAILED` when the RAN answers the SetupRequest with a negative SetupResponse. It returned `SUCCESS`, as for a positive one, and the dApp had no id ([#155](https://github.com/wineslab/libe3/issues/155)) | [#226](https://github.com/wineslab/libe3/pull/226) | Behavior, C++ API, C API, libe3py | A program that read `SUCCESS` from `wait_for_setup()` as "the RAN answered" now takes its failure path on a refusal. The setup-response handler still gets the response with its cause and detail, and the dApp still sets up again by itself every `reconnect_interval_ms`. Nothing on the wire, and nothing to rebuild in OAI's E3 agent or the dApp library | 0.7.2 |
| A third link layer, `E3LinkLayer::URING` (2): the POSIX link's endpoint, sockets and bytes driven through Linux io_uring, so a peer cannot tell it from POSIX. The SCTP associations of both socket links now set their retransmission timeout to 120 ms at first and 20 to 250 ms after, instead of Linux's 1 s smallest: a burst of large PDUs could close the peer's window and stall a send past the 500 ms send timeout until the RAN dropped the dApp VERSION 0.7.0 ([#140](https://github.com/wineslab/libe3/issues/140)) | [#167](https://github.com/wineslab/libe3/pull/167) | Behavior (timing), public API (one enumerator) | Nobody has to act: the bytes are unchanged and the timeout is each end's own. A peer sees faster window probes and retransmissions on SCTP. The dApp library and OAI's E3 agent offer `uring` only once their configuration parsers learn it | 0.7.0 |
| The Simple example Service Model's `Simple-Indication` and `Simple-Control` gain an optional `payload OCTET STRING (SIZE (0..2048))` (protobuf: `optional bytes payload`, JSON: an array of integers), which the full-loop benchmark and the e2e workflows fill with a real Service Model's raw payload size: 37 B on the indication (one L1-KPM slot) and 2 B per PRB on the control (0, 50 and 273 PRBs for the Spectrum PRB block). The field is absent unless asked for (`--ind-payload-bytes`, `--ctrl-prbs`). An indication without it encodes as before; a control that carries only `samplingThreshold` does not (2 bytes, not 1), and a peer on the old grammar reads that control, and an indication with a payload, as wrong values with no error | [#172](https://github.com/wineslab/libe3/pull/172) | ASN.1 wire of the example only | `example_simple_agent` and `example_simple_dapp`, rebuilt together, and any Simple SM peer outside this repository (the Python dApp clients README mentions): their decoders need the new `e3sm_simple.asn`. No libe3 message and no other Service Model changes | 0.7.0 |
| libe3's asn1c runtime carries the JSON encoding rules (JER) whenever libe3 is built with JSON, which `build_libe3` does by default. A Service Model that links `libe3::asn1_e3ap` can generate its JSON codec from its grammar with `-gen-JER`. `libe3/asn1_layout_check.h`, which is installed, stops a unit generated the other way at compile time, where it crashed on the first encode; `LIBE3_ASN1_JER` in `find_package(libe3)` says which setting the install has. The runtime is 26 files and about 143 KB bigger, and so is the E2SM-DAPP codec, which follows the same setting so that libe3.a and the static codec still link into one executable. A JER payload in the `ranFunctionData` of a JSON setup response keeps its member order only if that order is also alphabetical: the JSON encoder writes that member again with sorted keys, and asn1c's JER decoder wants the order of the grammar ([#137](https://github.com/wineslab/libe3/issues/137)) | [#164](https://github.com/wineslab/libe3/pull/164) | ABI and build | Nothing on the wire for a peer that does not use JER. A Service Model that links `libe3::asn1_e3ap` and is built against a libe3 with JSON is generated with `-gen-JER` and includes the guard header. A Service Model that carries a runtime of its own, as OAI's Spectrum Service Model does, is not affected by libe3's setting. L1-KPM keeps its hand-written JSON. A program that links the static E2SM-DAPP codec next to an asn1c runtime of its own with JER off (FlexRIC's is) now has two layouts in one executable: link `libe3::e2sm_dapp_shared` instead, or build libe3 with `--disable-json`. Since 0.7.6 the static codec has no such limit | 0.6.1 |
| asn1c moves from `940dd5fa` to `e4ee5e4` (v1.5.3-124). `build_libe3` installs it, CMake refuses an asn1c older than 1.5.1-44 (the asn1c of apt, 0.9.29, and `940dd5fa`, which also prints v0.9.29) and warns below 1.5.3-124, and the files asn1c writes are no longer listed: CMake takes what it wrote, 265 files for the E3AP grammar where 194 were listed ([#109](https://github.com/wineslab/libe3/issues/109)) | [#164](https://github.com/wineslab/libe3/pull/164) | Build, nothing on the wire | Every PDU of the conformance fixtures and the 193 boundary PDUs of `test_asn1_boundary` encode to the same bytes on `940dd5fa`, `844f9caa` and `e4ee5e4`, and each build decodes the others'. Anything compiled against libe3's installed asn1c headers, that is anything that links `libe3::asn1_e3ap`, is rebuilt, since the runtime layout differs from `940dd5fa`'s. A machine whose `/opt/asn1c` still holds `940dd5fa` and passes it to libe3 gets the configure error and runs `./build_libe3 -I`. Two members of the types generated for the E2SM-DAPP codec are pointers now; only libe3's own codec source is affected | 0.6.1 |
| libe3's asn1c runtime is private to the library. `liblibe3.so` exported 268 symbols of it (`asn_*`, `OCTET_STRING_*`, `asn_DEF_E3_*` and others) and exports none now; the installed `libasn1_e3ap.a` is built hidden too, so whatever links it keeps its own copy. A gNB that links libe3 and carries an asn1c runtime of its own (OAI links `-rdynamic`) no longer has libe3's calls resolved to that runtime, which ended in a crash on the first encode whenever the two runtimes had different layouts. asn1c is installed under `/opt/libe3/asn1c`, so building libe3 no longer replaces the one OAI keeps in `/opt/asn1c` ([#109](https://github.com/wineslab/libe3/issues/109)) | [#164](https://github.com/wineslab/libe3/pull/164) | ABI and build | A program that took asn1c symbols from `liblibe3.so` fails to link with `undefined reference` and links `libe3::asn1_e3ap` instead. Nothing on the wire changes. Not isolated: a program that links `libe3.a` statically next to a runtime of another layout still binds to one of the two | 0.6.1 |
| The Simple example Service Model's `name` changes from `UTF8String (SIZE (0..100))` to `OCTET STRING (SIZE (0..100))`, and a test keeps `UTF8String` out of every libe3 grammar. asn1c from v1.5.1 on writes the length of a `UTF8String` with a `SIZE` constraint as a constrained field, where asn1tools and the asn1c libe3 used before write a one octet length, so a peer cannot tell which it gets ([#109](https://github.com/wineslab/libe3/issues/109)) | [#164](https://github.com/wineslab/libe3/pull/164) | ASN.1 wire of the example only | `example_simple_agent` and `example_simple_dapp`, rebuilt together: the length field of `name` changes. No libe3 message and no other Service Model changes | 0.6.1 |
| The POSIX link serves a dApp on one connection to one endpoint, as OCUDU does, on every transport. SCTP and IPC (now a sequenced-packet socket) carry one PDU per message with no length prefix; TCP prefixes every PDU with its length in both directions. SCTP stamps payload protocol id `0x00E3A001`, the RAN sends indications on stream 1 and everything else on stream 0, two streams are requested, send and receive buffers are set to 2 MiB and delayed SACK is off. A dApp is tied to its connection when it registers, and the RAN sends each PDU on the connection of the dApp it is for instead of to all. The IPC default is `/tmp/dapps/e3`; the port stays 9990. TCP and SCTP take IPv6 and a host in the endpoint, a list of peers and a cap on connections. New `E3Config` fields: `socket_buffer_bytes`, `sctp_delayed_sack`, `allowed_peers`, `maximum_associations` ([#104](https://github.com/wineslab/libe3/issues/104), [#105](https://github.com/wineslab/libe3/issues/105), [#106](https://github.com/wineslab/libe3/issues/106), [#107](https://github.com/wineslab/libe3/issues/107)) | [#153](https://github.com/wineslab/libe3/pull/153) | POSIX wire | Every POSIX peer, rebuilt together: libe3 RAN and dApp, OAI's E3 agent and the dApp library through their twin pull requests. Nothing of the old layout is kept: an old dApp meets a new RAN with a setup that times out or does not decode (the RAN logs why), and the reverse; an old IPC path no longer exists. `E3Connector` gains `send_to`, `last_setup_peer_token` and `PduClass`, and `create_connector` a `PosixOptions` argument. The patch OCUDU carries against libe3 is expected to be unnecessary for libe3's dApp role; this was not run against OCUDU's agent | 0.6.0 |
| The interop page says that a libe3 RAN agent serves one link and one encoding, that agents with different configurations can run at the same time, and that a RAN with Aerial and OCUDU peers runs one for each ([#85](https://github.com/wineslab/libe3/issues/85)). It says that OCUDU can propose a third `E3-ResponseCode` on the page, and that libe3 is open to adding the extension marker with it ([#115](https://github.com/wineslab/libe3/issues/115)) | [#150](https://github.com/wineslab/libe3/pull/150) | Documentation | Nobody. libe3 does not change. A RAN application that serves both stacks creates the agents | 0.6.0 |
| `E3-ControlResponse` is the answer to a dApp control and to an xApp control. `E3-MessageAck` stays at index 10 of the PDU choice, marked DEPRECATED TO BE REMOVED, and libe3 sends none. Both controls get an optional `requestAck`, an extension addition written only when true. The response has OCUDU's fields and order without `fragmentIndex`, `fragmentCount` and `payloadBytes`, and `controlOutcome` of 1..32768 bytes. It takes index 11 of the PDU choice, as in OCUDU's grammar. The RAN answers a control it refuses itself (no setup, unknown function, unknown control id, no running Service Model) whether it asked or not, and a Service Model through `respond_to_control` only when the control asked. An xApp control that asks is answered by the dApp. A dApp reads only the responses that name it. JSON: type `controlResponse`, `controlOutcome` nested, `requestAck` only when true. Protobuf: `ControlResponse`, case 14. API: `respond_to_control`, `send_control_response`, `set_control_response_handler`, `e3_service_model_emit_control_response`, `e3_agent_set_control_response_handler`, `request_ack` on the two sends and `out_message_id` on `send_xapp_control` are new; the ack's helpers and handlers stay, deprecated. VERSION 0.5.0 ([#111](https://github.com/wineslab/libe3/issues/111)) | [#149](https://github.com/wineslab/libe3/pull/149) | ASN.1 wire, JSON and Protobuf, C++ API, C API, libe3py, behavior | libe3, OAI's E3 agent and the dApp library rebuilt together. Measured in a Linux container: libe3 0.4.3 refuses 0.5.0's response with `DECODE_FAILED`, so an unmatched dApp hears nothing where it heard an ack, and every earlier vector keeps its bytes. A Service Model that answered a control with the ack helpers should answer with `respond_to_control` or `e3_service_model_emit_control_response`: a message ack still goes out, and a libe3 dApp still reads it, but it is deprecated and no new code should send it. A dApp that sent controls and read nothing back sees negative responses for refusals now, as events, and no positive answer unless it sets `requestAck`. OCUDU's libe3-compatible mode re-vendors the grammar. Native OCUDU is unaffected and still not byte-compatible with libe3 for this message (outcome length, response code; measured, not run against its agent) | 0.5.0 |
| The `periodicity` of a libe3 RAN's subscription response is the least time its Service Model keeps between two indications, in microseconds, and is present only when the SM reports it through the new `ServiceModel::granted_periodicity()`. A value of 0, or above 60000000, is left out. It was the periodicity of the request, whatever the SM did with it ([#119](https://github.com/wineslab/libe3/issues/119)) | [#148](https://github.com/wineslab/libe3/pull/148) | Behavior, C++ API, C API | A dApp that read the response's periodicity as the one it asked for sees none now (`E3Event.periodicity` is -1 in libe3py), until the SM reports one. An SM that keeps an interval overrides the hook; a C SM sets it with the new `e3_service_model_set_granted_periodicity_cb()`. OAI's SMs do not set it yet, so OAI dApps see none. A C++ Service Model built against an older header is rebuilt. ASN.1, JSON and Protobuf are unchanged, and the C API only gains that function, so a C caller built before it keeps working: the bytes of a response lose a field that is optional | 0.4.3 |
| A libe3 RAN answers a repeated subscription (same dApp, same RAN function) with the subscription it holds: the same identifier and the telemetry and control lists and interval it stores. It answered with the lists and interval of the repeat, which it had dropped ([#97](https://github.com/wineslab/libe3/issues/97)) | [#147](https://github.com/wineslab/libe3/pull/147) | Behavior | A dApp that subscribed again to change lists or the interval and read them from the response sees the old ones now, and has to delete the subscription and subscribe again. Nothing on the wire, in the C API or in libe3py, and nothing to rebuild in OAI's E3 agent | 0.4.2 |
| After a release, a lost link, or a setup that no RAN answered or that the RAN refused, a libe3 dApp registers again by itself every `reconnect_interval_ms` (default 1000, `0` never), with a new dApp id and none of its old subscriptions, as Aerial's manager does. `release()` and `stop()` end it. The setup response handler runs on every setup, so the application learns it is back there and subscribes again ([#121](https://github.com/wineslab/libe3/issues/121)) | [#146](https://github.com/wineslab/libe3/pull/146) | Behavior | A dApp that waited for the program to call `stop()` then `start()` now registers by itself; one that does so too races with the library, so set `reconnect_interval_ms` to 0 or leave it to the library. The Python dApp framework has to subscribe again on the setup response event. OAI's E3 agent and the dApp library rebuilt together with the new `E3Config`. Nothing on the wire | 0.4.1 |
| A POSIX libe3 RAN (TCP, SCTP, IPC) removes a dApp whose connection closes without a release, at once and with nothing sent, if the dApp had sent a message that names it on that connection. It also binds a dApp id to the connection that first named it and drops a later message that names it on another connection, so one dApp can no longer release or control another ([#93](https://github.com/wineslab/libe3/issues/93)) | [#146](https://github.com/wineslab/libe3/pull/146) | Behavior | A dApp that relied on naming another dApp's id from its own connection on POSIX is now dropped. A dApp that closes before its first message, and every ZeroMQ dApp, are still left to the idle time. OAI's E3 agent and the dApp library rebuilt together with the new `E3Connector`, which gains two virtual functions. Nothing on the wire | 0.4.1 |
| A libe3 RAN removes a dApp that has vanished. After `dapp_idle_timeout_s` (default 1800 s, `0` never) without a message from the dApp it sends a `releaseMessage` naming it, then drops its registration and subscriptions, stops a RAN function it was the last subscriber of and calls the dApp status handler. Only what the dApp sends resets the time, never what the RAN sends it. A RAN built through the C API sets the time with `set_dapp_idle_timeout` and `dapp_idle_timeout_s` in `e3_config_t` ([#93](https://github.com/wineslab/libe3/issues/93)) | [#146](https://github.com/wineslab/libe3/pull/146) | Behavior | A dApp that only listens, or is subscribed and never sends, is released after 30 minutes and has to be started again by the program (`stop()` then `start()`), or the RAN sets `dapp_idle_timeout_s` to 0 for the old behavior. A libe3-compatible peer must handle a release that names it: OCUDU's does not send one and Aerial's agent does. OAI's E3 agent and the dApp library rebuilt together with the new `E3Config` and `e3_config_t`, which grows by two fields. Nothing on the wire, the release is the existing message | 0.4.1 |
| A negative setup response, subscription response and answer to a control carry a `cause` and a `detail` ([#100](https://github.com/wineslab/libe3/issues/100)), and a RAN refuses a subscription to an unknown RAN function, with no identifier or with an identifier the function does not advertise, and a control for an unknown function, an unknown control id or a function with no subscription, where it answered positive or not at all ([#96](https://github.com/wineslab/libe3/issues/96)). `cause` is OCUDU's `E3-Cause`, 15 values, extensible. `detail` is UTF-8 text of up to 512 bytes. JSON writes `cause` as its camel case name and `detail`, and reads Aerial's `message` as `detail`. ASN.1: `cause` and `detail` are the first extension additions of the setup response and the subscription response, as in OCUDU's grammar | [#145](https://github.com/wineslab/libe3/pull/145) | ASN.1 wire, JSON and Protobuf extension, behavior | libe3, OAI's E3 agent and the dApp library rebuilt together: in the subscription response `cause` and `detail` now come before `ranFunctionIdentifier` and `periodicity`, so every subscription response that carries those has other bytes, and an older libe3 reads `cause` as the RAN function. Setup response bytes change only when a reason is present. A dApp that subscribes to an id its RAN function does not advertise is refused now, so one that relied on the positive answer has to name the advertised ids. OCUDU's libe3-compatible mode has to re-vendor the grammar. Aerial sends `message`, which libe3 reads | 0.4.0 |
| A libe3 RAN ends a subscription when its `subscriptionTime` runs out, as Aerial's agent does (it decoded the field and dropped it, so a subscription asked for 60 s ran until the dApp deleted it or was released). `0` or no time still means no limit. The RAN sends nothing to the dApp, stops the Service Model if that was its last subscriber and calls the dApp status handler as for a delete; a libe3 dApp forgets it too, counted from the response, so never before the RAN ([#95](https://github.com/wineslab/libe3/issues/95)) | [#129](https://github.com/wineslab/libe3/pull/129) | Behavior | A dApp that relied on a subscription running forever after sending a non-zero `subscriptionTime` will see it end: send 0, or leave the field out, or subscribe again when it ends. Against an OCUDU RAN nothing changes, it still never expires one. Nothing on the wire, on any encoding | 0.2.10 |
| ASN.1 bounds match OCUDU's: telemetry and control id lists 0..256 entries (were 0..1000), `ranFunctionData` 1..262144 bytes (was 1..32768), at most 64 functions in a setup response (was unbounded), `subscriptionTime` 0..86400 seconds (was 0..3600). A RAN refuses to register a 65th function or one with over 256 ids, and a setup response omits such an entry instead of failing to encode ([#113](https://github.com/wineslab/libe3/issues/113)) | [#123](https://github.com/wineslab/libe3/pull/123) | ASN.1 wire | libe3, OAI's E3 agent and the dApp library rebuilt together, tracked on duranta#495: a different range changes the bits APER uses, so old and new cannot exchange these PDUs. OCUDU's libe3-compatible codec must take the new bounds. libe3 still carries at most 32768 bytes of `ranFunctionData` and about 60 KB per setup response, because the encode buffer, the receive buffers and the POSIX frame cap are unchanged. JSON and Protobuf unchanged | 0.2.9 |
| Tests pin what peers send and what libe3 writes (Aerial's 17 JSON examples, the ASN.1 bytes of one PDU per type). ASN.1 `decode` reports a malformed PDU as `DECODE_FAILED`; it returned `ENCODE_FAILED` ([#102](https://github.com/wineslab/libe3/issues/102)) | [#123](https://github.com/wineslab/libe3/pull/123) | Behavior | Nothing on the wire. A caller that matched `ENCODE_FAILED` on an ASN.1 decode now sees `DECODE_FAILED`, as JSON and Protobuf already returned; libe3 itself does not distinguish them | 0.2.9 |
| ASN.1 `dAppName`, `vendor`, `ranIdentifier` and the two version fields change from `UTF8String` to `OCTET STRING`, sizes 1..64 and 1..32 bytes (a version was 1..11 characters). Each string's length was a whole octet and is now 6 bits (names) or 5 bits (versions). An empty name, a name over 64 bytes or a version over 32 bytes now fails to encode, where it went out unchecked before, so over ASN.1 `init()` returns `INVALID_PARAM` for a config string outside those sizes instead of failing the first setup. A dApp with no `vendor` and a RAN with no `ranIdentifier` send `unknown`, on every encoding ([#108](https://github.com/wineslab/libe3/issues/108)) | [#123](https://github.com/wineslab/libe3/pull/123) | ASN.1 wire | libe3, OAI's E3 agent and the dApp library rebuilt together, tracked on duranta#495: old and new cannot exchange `SetupRequest` or `SetupResponse`. OCUDU's libe3-compatible mode must switch to `OCTET STRING`; its native grammar already uses these types and sizes. JSON and Protobuf wire unchanged, apart from `unknown` where the config left a name empty | 0.2.9 |
| ASN.1 `periodicity` widened from 0..1000 to 0..60000000, on the request and the granted value in the response. The unit is microseconds ([#98](https://github.com/wineslab/libe3/issues/98)) | [#122](https://github.com/wineslab/libe3/pull/122) | ASN.1 wire | libe3, OAI's E3 agent and the dApp library rebuilt together: APER sizes the field from the constraint, so old and new cannot exchange subscription requests or responses. JSON and Protobuf unchanged. OCUDU must convert from microseconds | 0.2.8 |
| dApp reports `CONNECTION_LOST` and `RELEASED_BY_RAN` and acts on a release for itself; `stop()` then `start()` works; setup retry over ZMQ opens a fresh socket ([#90](https://github.com/wineslab/libe3/issues/90), [#91](https://github.com/wineslab/libe3/issues/91), [#92](https://github.com/wineslab/libe3/issues/92)) | [#120](https://github.com/wineslab/libe3/pull/120) | Behavior | The Python dApp framework needs a handler for the new event | 0.2.7 |
| JSON payloads nested like Aerial's; subscription response reports granted ids, function id and periodicity ([#86](https://github.com/wineslab/libe3/issues/86), [#94](https://github.com/wineslab/libe3/issues/94), [#88](https://github.com/wineslab/libe3/issues/88)) | [#118](https://github.com/wineslab/libe3/pull/118) | JSON wire, ASN.1 and Protobuf extension | JSON peers: both ends need this version for `ranFunctionData`, `actionData`, `reportData` and `protocolData`, because older libe3 writes hex and cannot read the nested form. ASN.1: `ranFunctionIdentifier` and `periodicity` in the response are extension additions after `...`, so older decoders skip them | 0.2.6 |
| The RAN agent hands out dApp ids and subscription ids from 1..65535, lowest free first (was 1..100, next free after the last, wrapping and overwriting a live subscription id), and echoes any non-zero request id of a peer's setup request (was 1..1000 only). Python `DAppSession.subscribe` returns `int64` (was `int`, so an id above 2^31 read as an error code) ([#99](https://github.com/wineslab/libe3/issues/99)) | [#126](https://github.com/wineslab/libe3/pull/126) | Behavior | A libe3 RAN with more than 100 dApps connected at once gives the 101st an id above 100, which OCUDU's libe3-compatible peers reject; fewer than that, ids stay low however often dApps reconnect. Aerial's large message ids now reach the setup response unchanged. No wire change | 0.2.4 |
| `sequenceId` on three messages; dApp, function, telemetry and control ids widened to 1..65535, message id to 1..4294967295, identifier lists to 1000 ([commit 3be38cd](https://github.com/wineslab/libe3/commit/3be38cdfac4dd1e26d8b7d04339d22ae3fca8275)) | [#78](https://github.com/wineslab/libe3/pull/78) | ASN.1 wire | libe3, OAI and the dApp library rebuilt together. OCUDU's libe3-compatible mode is the 0.1.3 grammar and decodes none of this ([#89](https://github.com/wineslab/libe3/issues/89)) | 0.2.0 |
