#!/usr/bin/env python3
# SPDX-FileCopyrightText: Copyright (c) 2026 Northeastern University
# SPDX-License-Identifier: Apache-2.0
"""messages/json/V1/e3ap-1.0.0.schema.json describes what libe3's JSON encoder writes.

Usage: test_json_schema.py <json_schema_fixture> <schema.json>

The fixture writes every E3-PDU with libe3's encoder, one per line, with and
without the optional members. Every line must validate, every message type must
appear, and messages that break the grammar must not validate. Exits 77 (skipped)
when the jsonschema module is not installed.
"""
import copy
import json
import subprocess
import sys

try:
    import jsonschema
except ImportError:
    print("SKIP: the jsonschema module is not installed")
    sys.exit(77)

TYPES = {
    "setupRequest", "setupResponse", "subscriptionRequest", "subscriptionDelete",
    "subscriptionResponse", "indicationMessage", "dAppControlAction", "dAppReport",
    "xAppControlAction", "releaseMessage", "messageAck", "controlResponse",
}


def main(fixture: str, schema_path: str) -> int:
    with open(schema_path, encoding="utf-8") as f:
        schema = json.load(f)
    validator_cls = jsonschema.validators.validator_for(schema)
    validator_cls.check_schema(schema)
    validator = validator_cls(schema)

    out = subprocess.run([fixture], check=True, capture_output=True, text=True).stdout
    messages = [json.loads(line) for line in out.splitlines() if line.strip()]
    failures = 0

    for msg in messages:
        errors = sorted(validator.iter_errors(msg), key=lambda e: list(e.path))
        for e in errors:
            failures += 1
            print(f"FAIL {msg['type']}: {'/'.join(map(str, e.path)) or '(root)'}: {e.message}")

    missing = TYPES - {m["type"] for m in messages}
    if missing:
        failures += 1
        print(f"FAIL the fixture writes no {sorted(missing)}")

    if set(schema["properties"]["type"]["enum"]) != TYPES:
        failures += 1
        print("FAIL the schema's list of message types is not the grammar's twelve")

    by_type = {m["type"]: m for m in messages}

    def refused(name: str, msg: dict) -> None:
        nonlocal failures
        if validator.is_valid(msg):
            failures += 1
            print(f"FAIL accepted: {name}")

    def changed(msg_type: str, **members) -> dict:
        m = copy.deepcopy(by_type[msg_type])
        for key, value in members.items():
            if value is None:
                m.pop(key, None)
            else:
                m[key] = value
        return m

    refused("an unknown message type", changed("releaseMessage", type="helloMessage"))
    refused("no id", changed("releaseMessage", id=None))
    refused("no timestamp", changed("releaseMessage", timestamp=None))
    refused("dAppIdentifier 0", changed("releaseMessage", dAppIdentifier=0))
    refused("dAppIdentifier 65536", changed("releaseMessage", dAppIdentifier=65536))
    refused("a member the grammar does not have", changed("indicationMessage", subscriptionId=3))
    refused("a payload as a string", changed("dAppControlAction", actionData="7b7d"))
    refused("a control without actionData", changed("dAppControlAction", actionData=None))
    refused("requestAck false", changed("dAppControlAction", requestAck=False))
    refused("an unknown cause", changed("controlResponse", cause="tooBusy"))
    refused("a response code that is not positive or negative", changed("controlResponse", responseCode="ok"))
    refused("periodicity above 60 s", changed("subscriptionRequest", periodicity=60000001))
    refused("a setup response without ranIdentifier", changed("setupResponse", ranIdentifier=None))
    refused("Aerial's message member", changed("subscriptionResponse", message="refused"))

    print(f"{len(messages)} messages validated, {failures} failures")
    return 1 if failures else 0


if __name__ == "__main__":
    if len(sys.argv) != 3:
        print(__doc__)
        sys.exit(2)
    sys.exit(main(sys.argv[1], sys.argv[2]))
