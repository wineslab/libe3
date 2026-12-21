#!/usr/bin/env python3
# SPDX-FileCopyrightText: Copyright (c) 2026 Northeastern University
# SPDX-License-Identifier: Apache-2.0
"""tests/vectors/e3ap-1.0.0.json is what libe3's encoders write for the reference PDUs.

Usage: test_e3ap_vectors.py <e3ap_vectors_fixture> <vectors.json> <schema.json> [--write]

The fixture writes the PDUs of tests/e3ap_golden_pdus.hpp with every encoder of
the build. Each encoding that the build has must match the file: APER and
Protobuf octet for octet, JSON as the same object. An encoding that the build
does not have is not checked. Every vector has APER and Protobuf octets; the
JSON text is null when a payload is not JSON text, which the JSON encoding
cannot carry, and every message type has at least one JSON text. Every JSON text in the file must validate against
the JSON Schema; that part is skipped when the jsonschema module is missing.

--write rewrites the file from the fixture. It needs a build with all three
encoders, so that every column comes from libe3.
"""
import json
import subprocess
import sys

ENCODINGS = ("aper", "protobuf", "json")
HEADER = {
    "description": (
        "Reference E3AP vectors: the octets and the JSON text that libe3's encoders write for "
        "the same E3-PDUs. Generated from tests/e3ap_golden_pdus.hpp by "
        "tests/test_e3ap_vectors.py --write; do not edit by hand. A peer that decodes every "
        "vector to the same message, and encodes the message to the same octets, writes E3AP "
        "as libe3 does."
    ),
    "grammar": {
        "asn1": "messages/asn1/V1/e3ap-1.0.0.asn1",
        "protobuf": "messages/proto/V1/e3ap-1.0.0.proto",
        "json": "messages/json/V1/e3ap-1.0.0.schema.json",
    },
    "encodings": {
        "aper": "ASN.1 APER (ITU-T X.691), lowercase hex",
        "protobuf": "Protocol Buffers, message E3Pdu, lowercase hex",
        "json": "libe3's JSON encoding, as the object it writes",
    },
    "messageId": 42,
    "timestamp": 1756800000123456789,
}


def run_fixture(fixture):
    """The encoders of the build, and one dict per vector."""
    out = subprocess.run([fixture], check=True, capture_output=True, text=True).stdout
    lines = [json.loads(line) for line in out.splitlines() if line.strip()]
    return lines[0]["encoders"], lines[1:]


def write(path, built, produced):
    missing = [e for e in ENCODINGS if e not in built]
    if missing:
        print(f"FAIL: --write needs every encoder; this build has no {', '.join(missing)}")
        return 1
    doc = dict(HEADER)
    doc["vectors"] = produced
    with open(path, "w", encoding="utf-8") as f:
        json.dump(doc, f, indent=1, ensure_ascii=False)
        f.write("\n")
    print(f"wrote {len(produced)} vectors to {path}")
    return 0


def validate_json(doc, schema_path):
    try:
        import jsonschema
    except ImportError:
        print("SKIP (schema part): the jsonschema module is not installed")
        return 0
    with open(schema_path, encoding="utf-8") as f:
        schema = json.load(f)
    validator = jsonschema.validators.validator_for(schema)(schema)
    failures = 0
    for v in doc["vectors"]:
        if v["json"] is None:
            continue
        for e in validator.iter_errors(v["json"]):
            failures += 1
            print(f"FAIL {v['name']}: the JSON text breaks the schema: "
                  f"{'/'.join(map(str, e.path)) or '(root)'}: {e.message}")
    return failures


def main(argv):
    if len(argv) not in (4, 5) or (len(argv) == 5 and argv[4] != "--write"):
        print(__doc__)
        return 2
    fixture, path, schema_path = argv[1:4]
    built, produced = run_fixture(fixture)
    if len(argv) == 5:
        return write(path, built, produced)

    with open(path, encoding="utf-8") as f:
        doc = json.load(f)
    failures = 0

    for key in ("messageId", "timestamp"):
        if doc.get(key) != HEADER[key]:
            failures += 1
            print(f"FAIL: {key} in the file is {doc.get(key)}, expected {HEADER[key]}")

    names = [v["name"] for v in produced]
    if [v["name"] for v in doc["vectors"]] != names:
        failures += 1
        print("FAIL: the file and tests/e3ap_golden_pdus.hpp list different vectors; "
              "rerun with --write")
    pinned = {v["name"]: v for v in doc["vectors"]}

    for e in ENCODINGS:
        if e not in built:
            print(f"not checked: this build has no {e} encoder")
    for v in produced:
        ref = pinned.get(v["name"])
        if ref is None:
            continue
        if ref["type"] != v["type"]:
            failures += 1
            print(f"FAIL {v['name']}: type {v['type']}, the file says {ref['type']}")
        for e in built:
            if ref.get(e) != v[e]:
                failures += 1
                print(f"FAIL {v['name']}: {e} changed\n  file:    {json.dumps(ref.get(e))}\n"
                      f"  encoder: {json.dumps(v[e])}")

    for v in doc["vectors"]:
        for e in ("aper", "protobuf"):
            if not v.get(e):
                failures += 1
                print(f"FAIL {v['name']}: the file has no {e} form")
    types = {v["type"] for v in doc["vectors"]}
    with_json = {v["type"] for v in doc["vectors"] if v["json"] is not None}
    if types - with_json:
        failures += 1
        print(f"FAIL: no JSON form for {', '.join(sorted(types - with_json))}")
    if len(types) != 12:
        failures += 1
        print(f"FAIL: the file covers {len(types)} message types, not 12")

    failures += validate_json(doc, schema_path)

    if failures:
        print(f"{failures} failure(s). A change of the bytes on the wire needs a row in the "
              "change ledger of docs/interop.md; then regenerate the file with --write.")
        return 1
    print(f"{len(produced)} vectors match the file for {', '.join(built)}")
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv))
