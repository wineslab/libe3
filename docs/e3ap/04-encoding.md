# E3AP: encoding

How an implementation turns an E3AP message into bytes, how the bytes cross a link,
and the limits on their size. Worked examples are checked against the pinned test
vectors.

This is clause 8 of the specification. The index is [README.md](../e3ap/README.md). The
messages are in [02-ie-mapping.md](02-ie-mapping.md). The validation rules are in
[05-semantics-and-constraints.md](05-semantics-and-constraints.md). Code pointers and
build switches are in [integrator-guide.md](integrator-guide.md).

## What is on the wire

Every E3AP message is one `E3-PDU`. An implementation shall encode the `E3-PDU` with
one of three encodings.

Table: The three encodings of an E3-PDU

| Encoding | Rules | Reference |
|---|---|---|
| APER | Aligned Packed Encoding Rules of the ASN.1 grammar in the last clause of this chapter | X.691 [3] |
| JSON | One flat JSON object for each message. The keys are the ASN.1 field names | RFC 8259 [4] |
| Protobuf | One `E3Pdu` message of the proto3 schema of E3AP. The `oneof` case names the message | [i.1] |

The encoding is not part of the message. There is no indicator on the wire. Both
sides shall use the same encoding on a link. A receiver that gets bytes in another
encoding cannot decode them. An E3 Agent shall answer such a SETUP REQUEST message
with a negative SETUP RESPONSE message, if it can still send a response.

The payloads (`ranFunctionData`, `protocolData`, `actionData`, `reportData`,
`xAppControlData` and `controlOutcome`) follow the encoding of the link. APER carries them as octet strings.
JSON carries them as nested JSON values, not as hexadecimal text. Protobuf carries
them as `bytes`.

## APER

### The rules that decide almost every byte

1. **Alignment.** In aligned PER a value that needs whole octets first skips to the next octet boundary. The skipped bits are zero. Small fields (extension bits, presence bits, choice indices, short length codes) are not aligned. They are packed from the most significant bit.
2. **Extension bit.** Every `SEQUENCE` and the `CHOICE` of `E3-PDU` has an extension marker. An encoder writes the extension bit as 0, unless the message carries an extension addition. Each marker costs one bit.
3. **Presence bits.** Each `OPTIONAL` field costs one bit. The bits come before the first field, in the order of the grammar. A cleared bit means that the field is absent and takes no more space.

### Rules for each construct

Table: APER bits for each construct of the grammar

| Construct | APER encoding | Where it appears |
|---|---|---|
| `INTEGER (1..65535)` | 16 bits, aligned: the value minus 1 | dApp, RAN function, telemetry, control and subscription identifiers |
| `INTEGER (1..4294967295)` | a 2 bit length code (octets minus 1), padding to the octet boundary, then the value minus 1 in that many octets | message identifier, sequence identifier |
| `INTEGER (0..86400)` | a 2 bit length code, padding, then the value in 1 to 3 octets | `subscriptionTime` |
| `INTEGER (0..60000000)` | a 2 bit length code, padding, then the value in 1 to 4 octets | `periodicity` |
| `INTEGER` with no constraint | a length octet, then the value in the fewest octets | `timestamp` |
| `ENUMERATED` with two values and no extension | 1 bit | `E3-ResponseCode` |
| `CHOICE` with 12 alternatives and an extension marker | 1 extension bit, then the index in 4 bits | `msg` |
| `SEQUENCE (SIZE (0..256)) OF` | the count in 16 bits, aligned, then the elements | identifier lists |
| `SEQUENCE (SIZE (0..64)) OF` | the count in 7 bits, then the elements | RAN function list |
| `OCTET STRING (SIZE (1..64))` | the length minus 1 in 6 bits, padding, then the octets | `E3-Name` |
| `OCTET STRING (SIZE (1..32))` | the length minus 1 in 5 bits, padding, then the octets | `E3-Version` |
| `OCTET STRING (SIZE (1..32768))` | the length minus 1 in 15 bits, padding, then the octets | payload fields |
| `OCTET STRING (SIZE (1..262144))` | the length in an aligned length determinant, then the octets | `ranFunctionData` |

The examples below pin the rows for the identifiers, the time limit, the interval,
the response code, the choice index and the short counts. The rows for the long
lists and for the payload strings come from X.691. No test vector covers them. They are
not checked.

### Worked examples

Each example is a complete `E3-PDU`. The message identifier is 42 and the timestamp is
1756800000123456789 nanoseconds. The bytes equal the pinned test vectors.

**Example 1: RELEASE message for dApp 7.**

```text
40 29 08 18 61 68 4a cc c3 cd 15 48 00 06
```

Table: Release message, byte by byte

| Bytes | Meaning |
|---|---|
| `40` | extension bit 0, timestamp present 1, length code `00` (one octet), 4 padding bits |
| `29` | message identifier 42, sent as 41 (42 minus 1) |
| `08` | the timestamp is 8 octets long |
| `18 61 68 4a cc c3 cd 15` | the timestamp, 1756800000123456789 |
| `48` | `msg` extension bit 0, index `1001` (9, the RELEASE message), message extension bit 0, 2 padding bits |
| `00 06` | dApp identifier 7, sent as 6 |

**Example 2: CONTROL RESPONSE, "positive", for the control with message identifier 42,
from dApp 7, RAN function 1, control 1.** No cause, no detail and no outcome.

```text
40 29 08 18 61 68 4a cc c3 cd 15 58 00 29 00 06 00 00 00 00 00
```

Table: Control response, byte by byte

| Bytes | Meaning |
|---|---|
| `40 29 08 18 61 68 4a cc c3 cd 15` | the envelope, as in example 1 |
| `58` | `msg` extension bit 0, index `1011` (11, the CONTROL RESPONSE message), message extension bit 0, presence bits `00` for `cause` and `detail` |
| `00` | presence bit `0` for `controlOutcome`, length code `00` (one octet), 5 padding bits |
| `29` | `requestId` 42, sent as 41 |
| `00 06` | `dAppIdentifier` 7, sent as 6 |
| `00 00` | `ranFunctionIdentifier` 1, sent as 0 |
| `00 00` | `controlIdentifier` 1, sent as 0 |
| `00` | `responseCode` "positive" as bit 0, 7 padding bits |

**Example 3: dApp CONTROL ACTION with `requestAck`.** dApp 7, RAN function 1, control 1,
payload `aa bb`, no sequence identifier.

```text
40 29 08 18 61 68 4a cc c3 cd 15 34 00 06 00 00 00 00 00 01 aa bb 01 01 80
```

Table: Control action that asks for an answer, byte by byte

| Bytes | Meaning |
|---|---|
| `40 29 08 18 61 68 4a cc c3 cd 15` | the envelope, as in example 1 |
| `34` | `msg` extension bit 0, index `0110` (6, the dApp CONTROL ACTION message), message extension bit `1` (an extension addition is present), presence bit `0` for `sequenceId`, 1 padding bit |
| `00 06`, `00 00`, `00 00` | dApp 7, RAN function 1 and control 1 |
| `00 01` | `actionData` is 2 octets long, sent as 1 |
| `aa bb` | the payload |
| `01` | the number of extension additions minus 1, as 7 bits `0000000`, then presence bit `1` for `requestAck` |
| `01` | `requestAck` is 1 octet long |
| `80` | `requestAck` "true" as bit 1, 7 padding bits |

A control that does not ask ends after `aa bb` and starts with `30`: its bytes are the bytes
of a control before `requestAck` existed.

**Example 4: SUBSCRIPTION REQUEST.** dApp 7, RAN function 1, telemetry identifiers 1
and 2, no control identifiers, time limit 60 seconds, interval 100 microseconds.

```text
40 29 08 18 61 68 4a cc c3 cd 15 13 00 06 00 00 00 02 00 00 00 01 00 00 00 3c 00 64
```

Table: Subscription request, byte by byte

| Bytes | Meaning |
|---|---|
| `40 29 08 18 61 68 4a cc c3 cd 15` | the envelope, as in example 1 |
| `13` | `msg` extension bit 0, index `0010` (2, the SUBSCRIPTION REQUEST message), message extension bit 0, presence bits `11` for `subscriptionTime` and `periodicity` |
| `00 06` | dApp identifier 7 |
| `00 00` | RAN function identifier 1 |
| `00 02` | the telemetry list has 2 elements |
| `00 00`, `00 01` | telemetry identifiers 1 and 2 |
| `00 00` | the control list has 0 elements |
| `00 3c` | length code `00` (one octet) with padding, then `subscriptionTime` 60 |
| `00 64` | length code `00` with padding, then `periodicity` 100 |

### Size of the encoding

The envelope with a timestamp of 1756800000123456789 takes 11 octets before the
message: 1 octet for the extension, presence and length bits, 1 octet for the message
identifier, 1 length octet and 8 octets of timestamp. A message without a timestamp is
9 octets shorter. A message identifier up to 256 takes 1 octet, up to 65536 takes 2,
up to 16777216 takes 3, and a larger one takes 4. A long list or a payload grows the
message by the size of its elements.

### A receiver that sees extension additions

A decoder shall ignore an extension addition that it does not know. `cause` and
`detail` are the first extension additions of `E3-SetupResponse` and
`E3-SubscriptionResponse` and `E3-MessageAck`, in that order. In `E3-SubscriptionResponse`
`ranFunctionIdentifier` and `periodicity` follow them. In `E3-SetupResponse` `capabilities`
and `ranInstance` follow them. `capabilities` and `dAppInstance` are the extension additions of
`E3-SetupRequest`, in that order. `requestAck` is the first and only
extension addition of `E3-DAppControlAction` and `E3-XAppControlAction`. A sender writes it
only when it is "true", so the bytes of a control that does not ask do not change. APER
sends one presence bit for each extension addition of the grammar, so the order is
part of the encoding: a decoder that has the additions in another order reads one
field as another. The number of presence bits is the number of additions that the
sender's grammar has, so a grammar with more additions writes a longer bitmap for the
same message, and both decode it. A change of a constraint is not an extension addition either. It
changes the bytes.

## JSON

JSON is for development, for debugging, and for peers that support no other
encoding. It is not an encoding for deployment. Text parsing costs time on the
low-latency path. An implementation that serves a deployment shall use APER or
Protobuf.

The JSON encoding is not the JSON Encoding Rules of ASN.1 (JER, ITU-T X.697). JER
writes every `OCTET STRING` as hexadecimal text. In E3AP the payloads of the
service models, the names and the versions are `OCTET STRING`s. JER would carry
all of them as hexadecimal text, and only a change of the grammar (open types for
the payloads, string types for the names) would avoid it.

The JSON Schema `messages/json/V1/e3ap-1.0.0.schema.json` of the libe3 repository
states what a sender writes in machine-readable form: the members of each message,
their ranges and the form of the payloads. If the schema and this clause disagree,
this clause takes precedence. A receiver ignores a member that the schema does not
define.

An implementation shall encode an `E3-PDU` as one flat JSON object. The object has
the members `type`, `id` and `timestamp`. The members of the message follow at the
same level.

Table: Rules of the JSON encoding

| Rule | Value |
|---|---|
| `type` | the name of the message in camel case: `setupRequest`, `setupResponse`, `subscriptionRequest`, `subscriptionDelete`, `subscriptionResponse`, `indicationMessage`, `dAppControlAction`, `dAppReport`, `xAppControlAction`, `releaseMessage`, `messageAck`, `controlResponse` |
| Keys | the ASN.1 field names, for example `dAppIdentifier`, `ranFunctionIdentifier`, `telemetryIdentifierList`, `subscriptionTime`, `periodicity`, `subscriptionId`, `requestId`, `sequenceId`, `controlIdentifier`, `requestAck` |
| `responseCode` | the string "positive" or the string "negative". An unknown string means "negative" |
| `cause` | the name of the `E3-Cause` value in camel case, for example `unsupportedIdentifier`. A name that the decoder does not know reads as `unspecified`. A decoder reads it from a SETUP RESPONSE, SUBSCRIPTION RESPONSE, MESSAGE ACK or CONTROL RESPONSE message |
| `detail` | the text, as a JSON string. A decoder also reads the key `message` as `detail`, when `detail` is not there |
| `timestamp` | written on every message. The value 0 means that there is no timestamp |
| Payload fields | a JSON object or array. `ranFunctionData`, `actionData`, `reportData`, `xAppControlData` and `controlOutcome` shall be an object or an array. An empty payload does not encode, and an empty `controlOutcome` is not written. `protocolData` may be any valid JSON value |
| `requestAck` | the JSON value `true`, written only when it is true. A decoder reads a missing member and `false` as "false" |
| `dAppInstance`, `ranInstance` | 32 hexadecimal digits for the 16 octets, written in lowercase. A decoder also reads uppercase. A value that is not 16 octets does not decode. `capabilities` is not part of the JSON encoding |
| Wrapper | a message with a nested `data` wrapper is refused |
| Granted lists | `telemetryIdentifierList` and `controlIdentifierList` of a SUBSCRIPTION RESPONSE are present when the E3 Agent reports them. A missing list means "not reported". An empty list means "none granted". A decoder may also read the names `telemetryGrantedList` and `controlGrantedList` |
| Missing fields | a decoder sets a missing field to 0 or to the empty string. It does not refuse the message |

Example of a SUBSCRIPTION REQUEST message (not checked against a pinned vector; the
order of the members does not matter):

```json
{
  "type": "subscriptionRequest",
  "id": 42,
  "timestamp": 1756800000123456789,
  "dAppIdentifier": 7,
  "ranFunctionIdentifier": 1,
  "telemetryIdentifierList": [1, 2],
  "controlIdentifierList": [],
  "subscriptionTime": 60,
  "periodicity": 100
}
```

JSON and Protobuf do not check the ranges of the grammar. A sender shall keep every
value inside the range of [02-ie-mapping.md](02-ie-mapping.md), so that the same
message can move to APER.

## Protobuf

The proto3 schema of E3AP has one message for each E3AP message and one `E3Pdu`
envelope. The `oneof` case of `E3Pdu` follows the order of the `CHOICE` tags.

Table: Rules of the Protobuf encoding

| Rule | Value |
|---|---|
| Names | the field names are the ASN.1 names in snake case, for example `dapp_identifier` |
| Optional fields | `optional` fields keep their presence |
| Zero values | `timestamp` and `sequence_id` of a dApp CONTROL ACTION message use the value 0 for "absent", and `request_ack` the value false |
| Control outcome | `optional bytes control_outcome` of CONTROL RESPONSE. The `oneof` case 13 of the envelope is the MESSAGE ACK and case 14 the CONTROL RESPONSE |
| Granted lists | a wrapper message `IdentifierList` makes "not reported" differ from "none granted" |
| Response code | an enumeration with the values "positive" (0) and "negative" (1). A value that is not "negative" reads as "positive" |
| Cause | an enumeration `Cause` with the values of `E3-Cause`, and an `optional string detail`, on the four messages that carry them (SETUP RESPONSE, SUBSCRIPTION RESPONSE, MESSAGE ACK and CONTROL RESPONSE). A value that is not in the enumeration reads as unspecified |
| Extension additions | `capabilities` (`optional uint64`, bit n of `E3-Capabilities` in bit n) and `dapp_instance` or `ran_instance` (`optional bytes`, 16 bytes) have the numbers 100 and 101 in SETUP REQUEST and SETUP RESPONSE. An instance of another length does not decode |
| Unknown fields | a decoder ignores them |
| Empty envelope | an envelope with no `oneof` case does not decode |

## Framing on each link

Table: Connections, endpoints and message boundaries of each link

| Link and transport | Connections of a dApp | Default endpoint | One E3-PDU is | Length prefix |
|---|---|---|---|---|
| ZeroMQ over IPC | 3, one for each channel | `ipc:///tmp/dapps/setup`, `ipc:///tmp/dapps/dapp_socket`, `ipc:///tmp/dapps/e3_socket` | one ZeroMQ message | none |
| ZeroMQ over TCP | 3, one for each channel | port 9990 (setup), port 9999 (inbound to the E3 Agent), port 9991 (outbound from the E3 Agent) | one ZeroMQ message | none |
| POSIX over IPC | 1 | `ipc:///tmp/dapps/e3` | one message of a sequenced-packet Unix domain socket | **none** |
| POSIX over TCP | 1 | port 9990 | the length prefix and the E3-PDU, on a byte stream | **4 octets, in both directions** |
| POSIX over SCTP | 1 | port 9990 | one SCTP message | **none** |

**The length prefix differs between the POSIX transports.** TCP is a byte stream, so
every E3-PDU on it starts with its length. IPC and SCTP keep message boundaries, so
nothing is added. A sender shall not add a prefix on IPC or on SCTP, and a receiver
shall not look for one.

An implementation may use other endpoints and ports. Both sides shall use the same
values. On a TCP or SCTP link the E3 Agent listens on all addresses of the host, on
IPv4 and on IPv6, unless it is told one. The three channels of
[01-identity-and-registration.md](01-identity-and-registration.md#links-and-transports)
are the same on every link; what differs is how many connections carry them.

### ZeroMQ

One E3AP message is one ZeroMQ message. There is no extra framing. The setup channel
uses the request and reply pattern, and the two other channels use publish and
subscribe. A subscriber shall subscribe to every message (an empty filter).

On a ZeroMQ link the E3 Agent binds all three sockets and the dApp connects to them.
On a link over TCP the E3 Agent listens on the port of each channel. On a link over
IPC the endpoints are the paths of the table above. Every message of the outbound
channel reaches every dApp, and each dApp keeps the messages that name its own dApp
identifier.

### POSIX sockets

The POSIX link layer uses one connection for each dApp, to one endpoint. The setup
channel, the inbound channel and the outbound channel all travel on it. The E3 Agent
listens, and the dApp connects.

The present document defines what travels on the sockets, not how an implementation
waits for them or writes to them. An implementation may drive them with ordinary system
calls or through an asynchronous interface of the operating system, such as io_uring on
Linux; to a peer the two are the same link.

The first E3-PDU of a connection is the SETUP REQUEST message of the dApp. Every
later E3-PDU of the connection belongs to the dApp that sent it. A dApp that sends
its SETUP REQUEST again, after a refusal, uses a new connection. The E3 Agent ties the
dApp identifier it assigns to the connection of the SETUP REQUEST. It acts on a
message that names a dApp only if the message came on the connection of that dApp,
and it removes a dApp whose connection has closed without a RELEASE message.

The E3 Agent sends each E3-PDU on the connection of the dApp the E3-PDU is for. An
E3-PDU that names no dApp that the E3 Agent can tie to a connection goes to every
connection, and each dApp keeps the ones that name its own identifier. The E3 Agent
closes the connection to a dApp whose socket stalls for 500 ms.

An E3 Agent may close, at once, a connection from an address that is not on a list
that it holds, and a connection that would exceed a limit of connections that it
holds. Neither is a part of E3AP.

#### IPC

The socket is a sequenced-packet Unix domain socket. One send is one E3-PDU and one
receive is one E3-PDU. A receiver shall refuse an E3-PDU that does not fit in 262144
octets, and shall treat an empty message as the end of the connection. A sender raises
the send buffer of the socket to at least that size, because the default of a
sequenced-packet socket on Linux, 208 KiB, is below it.

#### TCP

Every E3-PDU is the length of the E3-PDU in 4 octets, in network byte order, then the
E3-PDU. This holds in both directions and for the SETUP REQUEST and the SETUP
RESPONSE. A receiver shall refuse a length of 0 and a length above 262144. TCP does not
keep message boundaries, so a sender may write the prefix and the E3-PDU together, and
a receiver shall expect two E3-PDUs in one read and one E3-PDU in two.

#### SCTP

The socket is an SCTP socket in one-to-one mode, and one E3-PDU is one SCTP message.
A sender shall not split an E3-PDU over messages. A receiver joins the partial
deliveries of a message up to the end of the message.

Table: What a sender sets on an SCTP message

| Item | Value |
|---|---|
| Payload protocol identifier | `0x00E3A001` on every message. The value is private to this specification: no payload protocol identifier is registered for E3AP |
| Stream, from the E3 Agent | 1 for an INDICATION message, 0 for every other message |
| Stream, from the dApp | 0 for every message |

Both peers shall request two streams when they set up the association. A receiver
accepts the payload protocol identifier 0 on stream 0, so that a sender that stamps
nothing is served. A receiver shall close the association when a message carries
another payload protocol identifier. A receiver does not use the stream number of a
message to tell one E3-PDU from another.

## Size limits

Table: Size limits

| Item | Limit | Where it is enforced |
|---|---|---|
| Payload (`protocolData`, `actionData`, `reportData`, `xAppControlData`, `controlOutcome`) | 1 to 32768 octets | APER |
| `ranFunctionData` | 1 to 262144 octets in the grammar | APER |
| Name | 1 to 64 octets | APER |
| Version | 1 to 32 octets | APER |
| Telemetry list, control list | 0 to 256 entries | APER |
| RAN function list | 0 to 64 entries | APER |
| Encoded E3-PDU | at most 262144 octets, in ASN.1, JSON and Protobuf; an encoder refuses a longer PDU on encode and on decode | the encoder |
| E3-PDU on POSIX | 1 to 262144 octets, on every transport and in both directions | the receiver |
| E3-PDU on ZeroMQ | at most 262144 octets; a longer message is refused by the encoder, and a message of more than 1 MiB makes the socket close the connection | the receiver |

## Abstract syntax

The ASN.1 definition of E3AP conforms to ITU-T X.680 [1] and X.681 [2]. If a table
and the grammar disagree, the grammar takes precedence, except for the conditions of
presence, where the table takes precedence.

```asn1
-- ASN1START
-- SPDX-FileCopyrightText: Copyright (c) 2026 Northeastern University
-- SPDX-License-Identifier: Apache-2.0

E3 DEFINITIONS AUTOMATIC TAGS ::= BEGIN

    E3-SetupRequest ::= SEQUENCE {
        e3apProtocolVersion  E3-Version,
        dAppName             E3-Name,
        dAppVersion          E3-Version,
        vendor               E3-Name,
        ...,
        -- OCUDU's optional features, in OCUDU's place, so that dAppInstance is
        -- where OCUDU writes it. libe3 reads it, does not act on it and does not
        -- send it (wineslab/libe3#176).
        capabilities         E3-Capabilities OPTIONAL,
        -- An identity that the dApp presents again at every setup, so that the
        -- RAN can tell a dApp that returns from a new one.
        dAppInstance         E3-Identifier OPTIONAL
    }

    E3-SetupResponse ::= SEQUENCE {
        requestId            E3-MessageID,
        responseCode         E3-ResponseCode,
        ranIdentifier        E3-Name,
        e3apProtocolVersion  E3-Version OPTIONAL,
        dAppIdentifier       E3-DAppID OPTIONAL,
        ranFunctionList      SEQUENCE (SIZE (0..64)) OF E3-RanFunctionDefinition OPTIONAL,
        ...,
        cause                E3-Cause OPTIONAL,
        detail               E3-Text OPTIONAL,
        -- OCUDU's granted features, in OCUDU's place. libe3 reads it, does not act
        -- on it and does not send it.
        capabilities         E3-Capabilities OPTIONAL,
        -- Changes when the RAN restarts, so that a dApp can tell a restart from a
        -- link that was only interrupted.
        ranInstance          E3-Identifier OPTIONAL
    }

    E3-SubscriptionRequest ::= SEQUENCE {
        dAppIdentifier          E3-DAppID,
        ranFunctionIdentifier   INTEGER (1..65535),
        telemetryIdentifierList SEQUENCE (SIZE (0..256)) OF INTEGER (1..65535),
        controlIdentifierList   SEQUENCE (SIZE (0..256)) OF INTEGER (1..65535),
        subscriptionTime        INTEGER (0..86400) OPTIONAL,
        -- Microseconds between indications, 0 = every event.
        periodicity             INTEGER (0..60000000) OPTIONAL,
        ...
    }

    E3-SubscriptionDelete ::= SEQUENCE {
        dAppIdentifier        E3-DAppID,
        subscriptionId        INTEGER (1..65535),
        ...
    }

    E3-SubscriptionResponse ::= SEQUENCE {
        requestId            E3-MessageID,
        dAppIdentifier       E3-DAppID,
        responseCode         E3-ResponseCode,
        subscriptionId       INTEGER (1..65535) OPTIONAL,
        telemetryIdentifierList SEQUENCE (SIZE (0..256)) OF INTEGER (1..65535) OPTIONAL,
        controlIdentifierList   SEQUENCE (SIZE (0..256)) OF INTEGER (1..65535) OPTIONAL,
        ...,
        -- Extension additions, in this order.
        cause                   E3-Cause OPTIONAL,
        detail                  E3-Text OPTIONAL,
        ranFunctionIdentifier   INTEGER (1..65535) OPTIONAL,
        -- Least microseconds the E3 Agent keeps between two indications. Absent: not reported.
        periodicity             INTEGER (0..60000000) OPTIONAL
    }

    E3-RanFunctionDefinition ::= SEQUENCE {
        ranFunctionIdentifier   INTEGER (1..65535),
        telemetryIdentifierList SEQUENCE (SIZE (0..256)) OF INTEGER (1..65535),
        controlIdentifierList   SEQUENCE (SIZE (0..256)) OF INTEGER (1..65535),
        ranFunctionData         OCTET STRING (SIZE (1..262144)),
        ...
    }

    E3-IndicationMessage ::= SEQUENCE {
        dAppIdentifier          E3-DAppID,
        ranFunctionIdentifier   INTEGER (1..65535),
        protocolData            OCTET STRING (SIZE (1..32768)),
        ...
    }

    E3-DAppControlAction ::= SEQUENCE {
        dAppIdentifier          E3-DAppID,
        ranFunctionIdentifier   INTEGER (1..65535),
        controlIdentifier       INTEGER (1..65535),
        -- Present only when the dApp is re-issuing a control it received as an
        -- E3-XAppControlAction, carrying that action's sequenceId back down so the
        -- RAN can match the applied control to the xApp procedure that asked for
        -- it. Absent on a control the dApp decided on its own.
        sequenceId              E3-SequenceID OPTIONAL,
        actionData              OCTET STRING (SIZE (1..32768)),
        ...,
        -- True when the dApp wants an E3-ControlResponse for this control. Absent
        -- reads as false. An extension addition, so a control that does not ask
        -- is encoded as it always was.
        requestAck              BOOLEAN OPTIONAL
    }

    E3-DAppReport ::= SEQUENCE {
        dAppIdentifier          E3-DAppID,
        ranFunctionIdentifier   INTEGER (1..65535),
        -- Assigned by the dApp. A report is the head of the E2-E3 loop, so this is
        -- the identifier every later message in that procedure carries: the RAN
        -- copies it into the E2SM-DAPP indication header as sequence-id, and an
        -- xApp reacting to this report echoes it on its control.
        sequenceId              E3-SequenceID,
        reportData              OCTET STRING (SIZE (1..32768)),
        ...
    }

    E3-XAppControlAction ::= SEQUENCE {
        dAppIdentifier          E3-DAppID,
        ranFunctionIdentifier   INTEGER (1..65535),
        -- Copied by the RAN's E2-E3 bridge from the E2SM-DAPP control header's
        -- sequence-id. Mandatory: a relayed xApp control that carried no id could
        -- never be matched to the control acknowledge the RAN owes the xApp.
        sequenceId              E3-SequenceID,
        xAppControlData         OCTET STRING (SIZE (1..32768)),
        ...,
        -- True when the RAN wants an E3-ControlResponse from the dApp for this
        -- control. Absent reads as false.
        requestAck              BOOLEAN OPTIONAL
    }

    E3-ReleaseMessage ::= SEQUENCE {
        dAppIdentifier       E3-DAppID,
        ...
    }

    -- The RAN's refusal of a message that has no response of its own: a report or
    -- a release that it cannot take, a message that a dApp does not send, a PDU that
    -- does not decode. It is negative and carries cause and detail. requestId is the
    -- id of the refused message's E3-PDU. The answer to a control is E3-ControlResponse.
    E3-MessageAck ::= SEQUENCE {
        requestId            E3-MessageID,
        responseCode         E3-ResponseCode,
        ...,
        cause                E3-Cause OPTIONAL,
        detail               E3-Text OPTIONAL
    }

    -- The answer to a dApp control or an xApp control that carried requestAck
    -- true, sent by the receiver of the control: the RAN for a dApp control, the
    -- dApp for an xApp control. requestId is the id of the control's E3-PDU.
    -- The fields and their order are those of OCUDU's E3-ControlResponse minus
    -- fragmentIndex, fragmentCount and payloadBytes, which libe3 does not carry,
    -- so the encoding differs from OCUDU's. controlOutcome is service-model
    -- content and opaque here.
    E3-ControlResponse ::= SEQUENCE {
        requestId             E3-MessageID,
        dAppIdentifier        E3-DAppID,
        ranFunctionIdentifier INTEGER (1..65535),
        controlIdentifier     INTEGER (1..65535),
        responseCode          E3-ResponseCode,
        cause                 E3-Cause OPTIONAL,
        detail                E3-Text OPTIONAL,
        controlOutcome        OCTET STRING (SIZE (1..32768)) OPTIONAL,
        ...
    }

    -- Correlation identifier for one detection-to-mitigation procedure, assigned
    -- by whichever component originates it and propagated unchanged by everyone
    -- downstream. It is what crosses into E2SM-DAPP as sequence-id, so the E2 and
    -- E3 legs of a loop join per message instead of by nearest-in-time pairing.
    --
    -- Same range as E3-MessageID deliberately: both are producer-assigned counters
    -- with the same lifetime, and a shared range means neither can silently
    -- truncate when one is stored in a field sized for the other. Unlike a message
    -- id it is not reassigned per hop.
    E3-SequenceID ::= INTEGER (1..4294967295)

    E3-DAppID ::= INTEGER (1..65535)
    E3-MessageID ::= INTEGER (1..4294967295)
    E3-Name ::= OCTET STRING (SIZE (1..64))
    E3-Version ::= OCTET STRING (SIZE (1..32))
    -- Deliberately not extensible. An extensible ENUMERATED makes asn1c pass
    -- unknown values through as bare integers, which would turn every
    -- response-code switch in the encoders into a partial function. Adding a
    -- response code is a wire change we are willing to pay for explicitly.
    E3-ResponseCode ::= ENUMERATED { positive(0), negative(1) }

    -- Why a request was refused. Sent with a negative response next to a
    -- free-text detail. The names, the values and the text bound are OCUDU's,
    -- so a refusal reads the same on every RAN; the enumeration is extensible
    -- as it is there, and a receiver reads a value it does not know as
    -- unspecified. A negative response is still negative without either field.
    E3-Cause ::= ENUMERATED {
        unspecified(0), protocolError(1), setupRequired(2), setupAlreadyComplete(3),
        unsupportedProtocolVersion(4), unsupportedRanFunction(5), unsupportedIdentifier(6),
        invalidRequest(7), notFound(8), duplicate(9), resourceExhausted(10),
        authorizationRejected(11), payloadTooLarge(12), transportOverrun(13),
        shuttingDown(14), ...
    }

    -- UTF-8 text of up to 512 bytes, carried as an OCTET STRING as E3-Name is.
    E3-Text ::= OCTET STRING (SIZE (0..512))

    -- A 16-octet identity, OCUDU's type: dAppInstance and ranInstance.
    E3-Identifier ::= OCTET STRING (SIZE (16))

    -- OCUDU's optional features of the shared grammar, its type and its bits. A
    -- peer sets the bits of the features it implements; a bit a peer does not
    -- know is ignored. libe3 implements none of them.
    E3-Capabilities ::= BIT STRING {
        fragmentation(0),
        byReference(1),
        radioTime(2),
        dataChannel(3),
        subscriptionModification(4),
        serviceUpdate(5)
    } (SIZE (1..64))

    -- Nanoseconds since the Unix epoch on the realtime (UTC) clock. Never
    -- subtract it from a monotonic stamp.
    --
    -- Absent means "no producer reference", which is a normal message, not a
    -- malformed one: a producer that does not want the clock read on its data
    -- path simply omits it.
    --
    -- Unconstrained on purpose. asn1c renders this as a native signed integer
    -- and APER length-prefixes it, so the field widens by itself instead of
    -- capping the range, and the codec stays allocation-free on the
    -- indication path.
    --
    -- Do not "tighten" this to INTEGER (0..MAX): a semi-constrained INTEGER is
    -- APC_SEMI_CONSTRAINED, and asn1c 0.9.29's APER decoder has no branch for
    -- that flag and fails every decode. An explicit upper bound works but
    -- forces the arbitrary-precision INTEGER_t and a heap allocation per PDU.
    E3-Timestamp ::= INTEGER

    E3-PDU ::= SEQUENCE {
        id        E3-MessageID,
        timestamp E3-Timestamp OPTIONAL,
        msg       CHOICE {
            setupRequest          [0]  E3-SetupRequest,
            setupResponse         [1]  E3-SetupResponse,
            subscriptionRequest   [2]  E3-SubscriptionRequest,
            subscriptionDelete    [3]  E3-SubscriptionDelete,
            subscriptionResponse  [4]  E3-SubscriptionResponse,
            indicationMessage     [5]  E3-IndicationMessage,
            dAppControlAction     [6]  E3-DAppControlAction,
            dAppReport            [7]  E3-DAppReport,
            xAppControlAction     [8]  E3-XAppControlAction,
            releaseMessage        [9]  E3-ReleaseMessage,
            messageAck            [10] E3-MessageAck,
            controlResponse       [11] E3-ControlResponse,
            ...
        },
        ...
    }

END
-- ASN1STOP
```
