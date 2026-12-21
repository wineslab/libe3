# Reference vectors

`e3ap-1.0.0.json` is the set of E3AP vectors that libe3 publishes for its peers
([#200](https://github.com/wineslab/libe3/issues/200)). Each vector is one E3-PDU, given as the octets
and the text that libe3's encoders write for it:

| Member | Content |
|---|---|
| `name` | The name of the vector, as in `tests/e3ap_golden_pdus.hpp` |
| `type` | The E3AP message type, as the JSON encoding names it |
| `aper` | ASN.1 APER of `messages/asn1/V1/e3ap-1.0.0.asn1`, as lowercase hex |
| `protobuf` | Protocol Buffers, message `E3Pdu` of `messages/proto/V1/e3ap-1.0.0.proto`, as lowercase hex |
| `json` | The JSON encoding, as the object that libe3 writes. It validates against `messages/json/V1/e3ap-1.0.0.schema.json` |

Every vector uses message id 42 and timestamp 1756800000123456789. Every vector has APER and Protobuf
octets. The JSON encoding carries a payload only as nested JSON, so `json` is `null` for a PDU whose
payload is raw octets. The vectors whose names end in `JsonPayload` carry JSON payloads and give every
message type a JSON form.

## How a peer uses the file

Copy the file from the libe3 release that you target, and check your codec against it:

1. Decode each vector in each encoding that you support. The encodings of one vector carry the same
   message.
2. Encode the decoded message again. APER and Protobuf must give the same octets. JSON must give an
   object equal to `json`; the order of the members does not matter.

A difference is either a bug or a wire change. libe3 records each wire change in the change ledger of
`docs/interop.md`.

## How libe3 keeps the file current

`test_e3ap_vectors` (`tests/test_e3ap_vectors.py`) runs `e3ap_vectors_fixture`, which writes the PDUs
of `tests/e3ap_golden_pdus.hpp` with every encoder of the build. It fails when an encoder writes
something other than the file. `tests/test_asn1_golden.cpp` pins the same APER octets without Python.

After a wire change, or after a new PDU in `tests/e3ap_golden_pdus.hpp`, update the APER hex there and
regenerate the file from a build with all three encoders:

```sh
./build_libe3 --enable-protobuf --cmake-opt "-DLIBE3_ENABLE_JSON=ON"
python3 tests/test_e3ap_vectors.py build/e3ap_vectors_fixture tests/vectors/e3ap-1.0.0.json \
    messages/json/V1/e3ap-1.0.0.schema.json --write
```
