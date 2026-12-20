#!/usr/bin/env python3
# SPDX-FileCopyrightText: Copyright (c) 2026 Northeastern University
# SPDX-License-Identifier: Apache-2.0
"""Write vectors/{aper,json,pb}.json, the PDUs that gen_pcap.py puts in captures.

  aper  the APER PDUs of tests/e3ap_golden_pdus.hpp, which tests/test_asn1_golden.cpp pins
        (libe3's own encoder's output)
  json  the Aerial dApps examples that tests/test_interop_aerial.cpp decodes
  pb    the APER vectors again, encoded as Protobuf by the stock protobuf library, so the
        bytes do not come from the code under test

Needs asn1tools, protobuf, protoc (build time only). Run from anywhere.
"""

import json
import os
import re
import subprocess
import sys
import tempfile

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.abspath(os.path.join(HERE, "..", ".."))
OUT = os.path.join(HERE, "vectors")
KNOWN = {"setupRequest", "setupResponse", "subscriptionRequest", "subscriptionDelete",
         "subscriptionResponse", "indicationMessage", "dAppControlAction", "dAppReport",
         "xAppControlAction", "releaseMessage", "messageAck", "controlResponse"}


def norm(s):
    return s.replace("_", "").lower()


def aper_vectors():
    import asn1tools

    codec = asn1tools.compile_files(os.path.join(ROOT, "messages/asn1/V1/e3ap-1.0.0.asn1"), "per")
    src = open(os.path.join(ROOT, "tests/e3ap_golden_pdus.hpp")).read()
    out = []
    for name, h in re.findall(r'\{"(\w+)",\s*make\([^"]*?"([0-9a-f]{20,})"\}', src, re.S):
        pdu = codec.decode("E3-PDU", bytes.fromhex(h))
        out.append({"name": name, "type": pdu["msg"][0], "hex": h})
    return out, codec


def json_vectors():
    d = json.load(open(os.path.join(ROOT, "tests/fixtures/aerial/e3_message_examples.json")))
    out = []
    for name, ex in d["e3ap_message_examples"].items():
        m = ex["message"]
        if m.get("type") in KNOWN:
            out.append({"name": name, "type": m["type"], "json": m})
    return out


def pb_vectors(aper, codec):
    from google.protobuf import descriptor_pb2, descriptor_pool, message_factory

    with tempfile.TemporaryDirectory() as tmp:
        ds = os.path.join(tmp, "d.pb")
        subprocess.check_call(["protoc", "-I", os.path.join(ROOT, "messages/proto/V1"),
                               "--descriptor_set_out=" + ds,
                               os.path.join(ROOT, "messages/proto/V1/e3ap-1.0.0.proto")])
        fds = descriptor_pb2.FileDescriptorSet()
        fds.ParseFromString(open(ds, "rb").read())
    pool = descriptor_pool.DescriptorPool()
    for f in fds.file:
        pool.Add(f)
    fd = pool.FindFileByName(fds.file[0].name)
    E3Pdu = message_factory.GetMessageClass(fd.message_types_by_name["E3Pdu"])

    def fill(msg, data):
        desc = msg.DESCRIPTOR
        byname = {norm(f.name): f for f in desc.fields}
        for k, v in data.items():
            f = byname[norm(k)]
            if f.message_type is not None and f.message_type.name == "IdentifierList":
                getattr(msg, f.name).id.extend(v)
            elif f.is_repeated and f.message_type is not None:
                for item in v:
                    fill(getattr(msg, f.name).add(), item)
            elif f.is_repeated:
                getattr(msg, f.name).extend(v)
            elif f.message_type is not None:
                fill(getattr(msg, f.name), v)
            elif f.enum_type is not None:
                want = norm(v)
                (val,) = [e.number for e in f.enum_type.values if norm(e.name).endswith(want)]
                setattr(msg, f.name, val)
            elif f.type == f.TYPE_STRING:
                setattr(msg, f.name, v.decode())
            else:
                setattr(msg, f.name, v)

    out = []
    for v in aper:
        pdu = codec.decode("E3-PDU", bytes.fromhex(v["hex"]))
        m = E3Pdu()
        m.id = pdu["id"]
        if "timestamp" in pdu:
            m.timestamp = pdu["timestamp"]
        kind, body = pdu["msg"]
        fill(getattr(m, [f.name for f in E3Pdu.DESCRIPTOR.fields if norm(f.name) == norm(kind)][0]), body)
        out.append({"name": v["name"], "type": v["type"], "hex": m.SerializeToString().hex()})
    return out


def main():
    os.makedirs(OUT, exist_ok=True)
    aper, codec = aper_vectors()
    for name, data in (("aper", aper), ("json", json_vectors()), ("pb", pb_vectors(aper, codec))):
        with open(os.path.join(OUT, name + ".json"), "w") as f:
            json.dump(data, f, indent=1)
            f.write("\n")
        print("%-5s %d vectors" % (name, len(data)))


if __name__ == "__main__":
    sys.exit(main())
