# E3AP: semantics and constraints

What the numbers mean, the units and clocks, which rules a message shall satisfy, and
what each side does when the input is wrong or unknown.

This is clause 9 of the specification. The index is [README.md](../e3ap/README.md). The
fields are in [02-ie-mapping.md](02-ie-mapping.md). The procedures are in
[03-procedure-flow.md](03-procedure-flow.md).

## Units and ranges

Table: Units and ranges

| Field | Unit | Range | Meaning of 0 | Meaning of absent |
|---|---|---|---|---|
| `subscriptionTime` | seconds | 0 to 86400 in APER. Any 32-bit value in JSON and Protobuf | no limit | no limit |
| `periodicity` | microseconds | 0 to 60000000 in APER. Any 32-bit value in JSON and Protobuf | one indication for each event | the service model sets the rate |
| `timestamp` | nanoseconds since the Unix epoch | not constrained | no timestamp (JSON and Protobuf) | no timestamp |
| Message identifier | none | 1 to 4294967295 | not valid | not applicable |
| Sequence identifier | none | 1 to 4294967295 | not valid on a report and on an xApp control. Means "absent" on a dApp control in Protobuf | on a dApp control: the dApp decided on its own |

Some implementations read `periodicity` in milliseconds. A sender that talks to such
an implementation shall convert the value.

## Clocks

The `timestamp` of the `E3-PDU` uses the realtime clock (UTC). A sender stamps the
message when it creates it, not when it encodes or sends it.

A receiver shall not subtract a realtime timestamp from a reading of a monotonic
clock, and it shall not do the reverse. The clocks have different origins. The
difference has no meaning.

Two hosts have different clocks. A difference of two realtime stamps from two hosts is
as good as the time synchronization between the hosts.

The timestamp is optional on purpose. A sender that does not want to read the clock on
its data path leaves it out. A receiver shall treat a message without a timestamp as a
normal message.

## Absent versus zero

Table: Absent, zero and empty

| Case | Meaning |
|---|---|
| `subscriptionTime` absent or 0 | the subscription has no time limit |
| `periodicity` absent | the service model sets the rate |
| `periodicity` 0 | one indication for each event |
| Granted list absent | the E3 Agent does not report the grant |
| Granted list present and empty | the E3 Agent grants nothing |
| `periodicity` absent in a response | the E3 Agent does not report an interval. It may still keep one |
| `sequenceId` absent on a dApp control | the dApp decided on its own. No procedure is behind it |
| `timestamp` absent | no producer reference |

JSON and Protobuf cannot tell "0" from "absent" for a number that has no presence
bit. For `timestamp`, `periodicity` of a response and `sequenceId` of a dApp control,
the value 0 stands for "absent".

## What is mandatory

Table: Mandatory content

| Message | Mandatory rule |
|---|---|
| E3-DAppReport | `sequenceId` shall be present and not 0 |
| E3-XAppControlAction | `sequenceId` shall be present and not 0. A relayed control without one cannot be matched to the acknowledge that the RIC owes the xApp |
| E3-ControlResponse | `requestId`, `dAppIdentifier`, `ranFunctionIdentifier`, `controlIdentifier` and `responseCode` shall be present. A `controlOutcome` shall have 1 or more octets, and a sender that has none leaves the field out. `cause` and `detail` are for a response whose code is "negative" |
| E3-SetupResponse | `ranIdentifier` shall be present. `dAppIdentifier` shall be present when `responseCode` is "positive" |
| E3-SubscriptionResponse | `subscriptionId` shall be present when the request succeeded |
| Every payload field | the payload shall have 1 or more octets |
| Every name and version | the text shall have 1 or more octets. A sender with no value sends a placeholder such as "unknown" |

## Validation

Table: What a receiver checks

| Check | Rule |
|---|---|
| Decoding | A message that does not decode is an abstract syntax error. See below |
| dApp identifier | The E3 Agent shall refuse a SUBSCRIPTION REQUEST message from a dApp that is not registered. It shall refuse a dApp REPORT message and a RELEASE message that names a dApp that is not the dApp of the association. See "Messages that have no response of their own". The dApp shall ignore a message for another dApp |
| Subscription key | A dApp has at most one subscription for a RAN function |
| RAN function and identifiers | An E3 Agent shall refuse a subscription to a RAN function that it does not list, a subscription that names no identifier, and a subscription to telemetry or control identifiers that the RAN function does not offer. It shall refuse a dApp control action for a RAN function that it does not list and for a control identifier that the RAN function does not offer. The response carries the cause. See the Subscription and dApp Control procedures |
| Ranges | APER refuses a value outside its range at the encoder and the decoder. JSON and Protobuf do not. A sender shall keep every value in range |
| Payload content | E3AP does not check the payload. The service model does |

## Handling of unknown, unforeseen and erroneous data

### Abstract syntax errors

A message that does not decode is an abstract syntax error. This covers wrong bytes,
the wrong encoding, a value out of range for APER, an empty envelope for Protobuf and
an unknown `type` for JSON.

* On the setup channel the E3 Agent shall answer with a negative SETUP RESPONSE message. The response has no dApp identifier and no RAN function list.
* On another channel the E3 Agent shall refuse the message with a negative MESSAGE ACK message with the cause protocolError. See "Messages that have no response of their own". The E3 Agent may keep the link open. A stream link that lost its frame boundaries shall close.
* A dApp shall drop the message. It shall not send a response.

### Unexpected messages

An E3 Agent that gets a message that a dApp does not send shall refuse it with a
negative MESSAGE ACK message with the cause protocolError. These messages are SETUP
RESPONSE, SUBSCRIPTION RESPONSE, INDICATION and xApp CONTROL ACTION. An E3 Agent shall
ignore a MESSAGE ACK message from a dApp. It shall not send a response.

Another receiver that gets a message that is not valid on that channel or in that
direction shall drop it. For example, a dApp drops a CONTROL RESPONSE message that
names another dApp.

### Messages that have no response of their own

A dApp REPORT message and a RELEASE message from a dApp have no response. When the E3
Agent cannot take one of them, it shall refuse it with a MESSAGE ACK message. It shall
also refuse with a MESSAGE ACK message the messages of the two sections above.

Table: Refusals with a MESSAGE ACK message

| Message | Condition | Cause |
|---|---|---|
| dApp REPORT | The dApp did not complete setup on the association | setupRequired |
| dApp REPORT | It names a dApp that is not the dApp of the association | invalidRequest |
| RELEASE | It names a dApp that is not the dApp of the association | invalidRequest |
| SETUP RESPONSE, SUBSCRIPTION RESPONSE, INDICATION, xApp CONTROL ACTION | A dApp does not send it | protocolError |
| A message that does not decode, on a channel other than the setup channel | Always | protocolError |

The MESSAGE ACK message has `responseCode` "negative", the cause and a `detail`.
`requestId` holds the message identifier of the refused message. When the E3 Agent
cannot read that identifier, or the identifier is 0, `requestId` holds a new message
identifier. The E3 Agent drops the refused message. A refused RELEASE message removes
nothing.

An E3 Agent shall not send a positive MESSAGE ACK message, and it shall not send one
for a message that it takes. A message that has a response of its own gets that
response and not a MESSAGE ACK message. For example, the answer to a dApp CONTROL
ACTION message is a CONTROL RESPONSE message.

A MESSAGE ACK message names no dApp. On a POSIX link the E3 Agent sends it on the
association of the refused message. On a link that broadcasts (ZeroMQ) every dApp gets
it. A dApp shall compare `requestId` with the identifiers of the messages that it sent,
and it shall ignore a MESSAGE ACK message that names none of them. An E3 Agent that
cannot tell its associations apart (ZeroMQ) knows only the dApp identifier. For it, a
dApp that did not complete setup is a dApp identifier that is not registered.

### Unknown extension additions

A decoder shall ignore an extension addition that it does not know. A decoder shall not
fail because of it.

### Unknown response codes

`E3-ResponseCode` has no extension marker. A value other than 0 reads as "negative"
in APER and JSON. In Protobuf a value other than "negative" reads as "positive".
New codes need a new version of E3AP. See [README.md](../e3ap/README.md).

### Unknown cause

`E3-Cause` has an extension marker. A value that the receiver does not know reads as
"unspecified". The response stays a refusal.

### Unknown RAN function or stopped service model

A dApp CONTROL ACTION message for an unknown RAN function, for a control identifier
that the RAN function does not offer, or for a RAN function whose service model does
not run is answered with a CONTROL RESPONSE message with `responseCode` "negative" and
the cause, whether the dApp asked for an answer or not. It does not reach the service model.

### Queues that are full

The E3 Agent has a queue for outbound messages and a queue for reports. A full queue
drops the new message. The sender gets no notice, except a failed call on the E3 Agent
side.

### Lost links

A dApp that loses its link reports the reason "connection lost". It may run the Setup
procedure again by itself, and then has no subscriptions. It presents the same
`dAppInstance` again. Within the grace time the E3 Agent gives it the dApp identifier that
it had, otherwise a new one (see
[01-identity-and-registration.md](01-identity-and-registration.md#a-dapp-that-returns)). A
changed `ranInstance` in the response tells it that the E3 Agent restarted. An E3 Agent that loses a dApp, or that has heard nothing from it for a long
time, should send a RELEASE message where the link is still there, and should remove the
registration and the subscriptions of that dApp. An E3 Agent that stops should send a RELEASE message to every dApp that completed setup before it closes the links. Some implementations do not detect this, so the
registration stays. A dApp that holds a subscription can listen and send nothing for a long time.
An E3 Agent should not remove such a dApp only because it has sent nothing.

## Identifiers over time

* A dApp identifier is free again when the E3 Agent stops holding it, a time after the dApp goes away. A new dApp can then get the same number. An E3 Agent that holds nothing makes it free at once. When the link of a dApp closes without a RELEASE message, the hold starts at the end of the grace time in which the dApp can return with its `dAppInstance`.
* A dApp that returns within the grace time has the dApp identifier that it had, and a subscription identifier that it had for each equal request.
* A subscription identifier is unique within its dApp. A receiver identifies a subscription by the dApp identifier and the subscription identifier together. A subscription identifier alone can name subscriptions of several dApps.
* A subscription identifier is free again as soon as the subscription ends. A new subscription can get the same number.
* A message identifier is not reused in a realistic run. A 32-bit counter does not wrap.
* A sequence identifier belongs to one procedure. The component that starts the procedure shall not reuse it while the procedure is open.
* A `dAppInstance` stays the same for as long as the dApp runs, across every new setup. A `ranInstance` stays the same from one start of the E3 Agent to its next stop. A dApp that sees a new `ranInstance` knows that the E3 Agent lost its registration and its subscriptions.

## Subscription time

An E3 Agent that gets a `subscriptionTime` above 0 shall end the subscription when
the time is up. It sends no message to the dApp. It stops the service model if that
subscription was the last one for the RAN function.

The dApp keeps its own deadline, counted from the SUBSCRIPTION RESPONSE message. The
E3 Agent counts from the moment it handled the request, so the dApp deadline is never
earlier than that of the E3 Agent. A dApp that renews the moment its deadline passes
always reaches the E3 Agent after the old subscription is gone.

An E3 Agent that does not act on `subscriptionTime` keeps the subscription until the
dApp deletes it or releases. A dApp that needs to end a subscription shall delete it.
