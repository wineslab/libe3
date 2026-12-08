#!/usr/bin/env python3
# SPDX-FileCopyrightText: Copyright (c) 2026 Northeastern University
# SPDX-License-Identifier: Apache-2.0
"""Write the reference captures in captures/ from the vectors.

Open one in Wireshark with e3ap.lua installed to see what a correct decode looks like.
Needs asn1tools and pyzmq (build time only).
"""

import json
import os
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.abspath(os.path.join(HERE, "..", ".."))
sys.path.insert(0, HERE)
sys.path.insert(0, os.path.join(HERE, "tests"))

import gen_pcap  # noqa: E402

OUT = os.path.join(HERE, "captures")


def vec(name):
    return json.load(open(os.path.join(HERE, "vectors", name + ".json")))


def main():
    import asn1tools

    os.makedirs(OUT, exist_ok=True)
    aper, pb, js = vec("aper"), vec("pb"), vec("json")
    for transport in ("posix", "sctp", "zmq"):
        gen_pcap.BUILDERS[transport](aper).write(os.path.join(OUT, "e3ap_aper_%s.pcap" % transport))
    gen_pcap.build_posix(pb).write(os.path.join(OUT, "e3ap_protobuf_posix.pcap"))
    gen_pcap.build_zmq(js).write(os.path.join(OUT, "e3ap_json_zmq.pcap"))

    # service-model payloads inside E3AP: the simple SM, RAN function 1
    codec = asn1tools.compile_files(os.path.join(ROOT, "messages/asn1/V1/e3ap-1.0.0.asn1"), "per")
    sm = asn1tools.compile_files(os.path.join(ROOT, "examples/sm_simple/e3sm_simple.asn"), "per")

    def pdu(kind, body):
        return codec.encode("E3-PDU", {"id": 7, "msg": (kind, body)}).hex()

    sm_vectors = [
        {"name": "setup", "type": "setupResponse", "hex": pdu("setupResponse", {
            "requestId": 7, "responseCode": "positive", "ranIdentifier": b"demo-ran", "dAppIdentifier": 1,
            "ranFunctionList": [{"ranFunctionIdentifier": 1, "telemetryIdentifierList": [1],
                                 "controlIdentifierList": [1],
                                 "ranFunctionData": sm.encode("Simple-RanFunctionData", {"name": b"simple_sm"})}]})},
        {"name": "indication", "type": "indicationMessage", "hex": pdu("indicationMessage", {
            "dAppIdentifier": 1, "ranFunctionIdentifier": 1,
            "protocolData": sm.encode("Simple-Indication", {"data1": 41, "timestamp": 1700000000, "payload": b"abc"})})},
        {"name": "control", "type": "dAppControlAction", "hex": pdu("dAppControlAction", {
            "dAppIdentifier": 1, "ranFunctionIdentifier": 1, "controlIdentifier": 1,
            "actionData": sm.encode("Simple-Control", {"samplingThreshold": 80})})},
    ]
    gen_pcap.build_posix(sm_vectors).write(os.path.join(OUT, "e3ap_aper_simple_sm_posix.pcap"))

    try:
        import zmq_live
        zmq_live.record(aper, os.path.join(OUT, "e3ap_aper_libzmq_real.pcap"))
    except ImportError:
        print("pyzmq missing: skipped e3ap_aper_libzmq_real.pcap")
    for f in sorted(os.listdir(OUT)):
        print(f, os.path.getsize(os.path.join(OUT, f)))


if __name__ == "__main__":
    main()
