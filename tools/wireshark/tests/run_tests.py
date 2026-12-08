#!/usr/bin/env python3
# SPDX-FileCopyrightText: Copyright (c) 2026 Northeastern University
# SPDX-License-Identifier: Apache-2.0
"""Check e3ap.lua against independent decoders, on every transport and encoding.

For each vector the capture holds one PDU. tshark decodes it with e3ap.lua; the expected
fields come from a decoder that shares no code with it:

  APER      asn1tools, compiled from the same grammar libe3 builds from
  Protobuf  the stock protobuf library reading the very bytes in the capture
  JSON      the type key of the vector (Wireshark's own JSON dissector does the rest)

The two sides are compared field by field (path and value), so a field that is decoded
wrongly, missing or extra fails the test. Negative cases check that a damaged PDU is
reported as malformed instead of raising a Lua error.

Needs: tshark (set TSHARK, or it is looked up), asn1tools, protobuf, protoc.
"""

import collections
import json
import os
import shutil
import subprocess
import sys
import tempfile

HERE = os.path.dirname(os.path.abspath(__file__))
TOOL = os.path.dirname(HERE)
ROOT = os.path.abspath(os.path.join(TOOL, "..", ".."))
sys.path.insert(0, TOOL)

import gen_pcap  # noqa: E402

LUA = os.path.join(TOOL, "e3ap.lua")
SKIP = {"e3ap.type", "e3ap.time", "e3ap.length", "e3ap.sctp_stream"}


class P(list):
    """A JSON object kept as ordered (key, value) pairs; tshark repeats keys."""


def find_tshark():
    for c in (os.environ.get("TSHARK"), shutil.which("tshark"),
              "/Applications/Wireshark.app/Contents/MacOS/tshark"):
        if c and os.path.exists(c):
            return c
    sys.exit("tshark not found; set TSHARK")


TSHARK = find_tshark()


def run_tshark(pcap, extra=()):
    cmd = [TSHARK, "-X", "lua_script:" + LUA, "-r", pcap, "-Y", "e3ap.type", "-T", "json", *extra]
    p = subprocess.run(cmd, capture_output=True, text=True)
    if p.returncode != 0:
        sys.exit("tshark failed: " + p.stderr)
    return json.loads(p.stdout, object_pairs_hook=P), p.stdout + p.stderr


def layer(pkt, name):
    """All layers of that name, merged: a packet with several ZMTP frames repeats the key."""
    merged = P()
    for k, v in pkt:
        if k == "_source":
            for k2, v2 in v:
                if k2 == "layers":
                    for k3, v3 in v2:
                        if k3 == name and isinstance(v3, P):
                            merged.extend(v3)
    return merged or None


def leaves(obj, out):
    for k, v in obj or []:
        if isinstance(v, P):
            leaves(v, out)
        elif isinstance(v, list):
            for x in v:
                out.append((k, x))
        else:
            out.append((k, v))


def tshark_leaves(pkt):
    e = layer(pkt, "e3ap")
    out = []
    leaves(e, out)
    # an empty list or message is a container without children; tshark prints it as ""
    return [(k, v) for k, v in out if k.startswith("e3ap.") and k not in SKIP
            and not k.startswith("e3ap.zmtp") and v != ""]


# ------------------------------------------------------------------ oracles

ENUMS = {}


def norm_val(v):
    if isinstance(v, bool):
        return "1" if v else "0"
    if isinstance(v, (bytes, bytearray)):
        return bytes(v)
    return str(v)


def same(expected, got):
    """expected may be bytes (shown as text or as hex by tshark)."""
    if isinstance(expected, bytes):
        return got == ":".join("%02x" % b for b in expected) or got == expected.decode("latin1")
    if got in ("True", "False"):
        got = "1" if got == "True" else "0"
    return got == expected


def aper_expected(codec, hexs):
    pdu = codec.decode("E3-PDU", bytes.fromhex(hexs))
    out = []

    def walk(path, v):
        if isinstance(v, dict):
            for k, x in v.items():
                walk(path + "." + k, x)
        elif isinstance(v, tuple):
            walk(path + "." + v[0], v[1])
        elif isinstance(v, list):
            for x in v:
                walk(path + ".item", x)
        elif isinstance(v, str):
            out.append((path, str(ENUMS[v])))
        else:
            out.append((path, norm_val(v)))

    for k, v in pdu.items():
        if k == "msg":
            walk("e3ap.msg." + v[0], v[1])  # the alternative itself carries no value
        else:
            walk("e3ap." + k, v)
    return out


def pb_expected(E3Pdu, hexs):
    m = E3Pdu()
    m.ParseFromString(bytes.fromhex(hexs))
    out = []

    def walk(msg):
        for f, v in msg.ListFields():
            vals = v if f.is_repeated else [v]
            for x in vals:
                if f.message_type is not None:
                    walk(x)
                elif isinstance(x, bool):
                    out.append(norm_val(x))
                elif isinstance(x, (bytes, bytearray)):
                    out.append(bytes(x))
                else:
                    out.append(str(x) if not isinstance(x, str) else x)

    walk(m)
    return out


# ------------------------------------------------------------------ checks

failures = []


def fail(msg):
    failures.append(msg)
    print("FAIL", msg)


def compare_multiset(label, expected, got):
    """expected: list of values; got: list of tshark values. Order is not significant."""
    rest = list(got)
    missing = []
    for e in expected:
        for i, g in enumerate(rest):
            if same(e, g):
                del rest[i]
                break
        else:
            missing.append(e)
    if missing or rest:
        fail("%s: missing %r, unexpected %r" % (label, missing, rest))
        return False
    return True


def check_aper(tmp, transport, vectors, codec):
    pcap = os.path.join(tmp, "aper_%s.pcap" % transport)
    gen_pcap.BUILDERS[transport](vectors).write(pcap)
    pkts, raw = run_tshark(pcap)
    if "Lua Error" in raw:
        fail("aper/%s: Lua error in tshark output" % transport)
        return
    if len(pkts) != len(vectors):
        fail("aper/%s: %d PDUs decoded, %d expected" % (transport, len(pkts), len(vectors)))
        return
    ok = 0
    for v, pkt in zip(vectors, pkts):
        exp = aper_expected(codec, v["hex"])
        got = tshark_leaves(pkt)
        gotmap = collections.defaultdict(list)
        for k, x in got:
            gotmap[k].append(x)
        expmap = collections.defaultdict(list)
        for k, x in exp:
            expmap[k].append(x)
        good = True
        for k in set(gotmap) | set(expmap):
            if k not in gotmap or k not in expmap or len(gotmap[k]) != len(expmap[k]) or \
                    not all(same(e, g) for e, g in zip(expmap[k], gotmap[k])):
                fail("aper/%s %s: %s expected %r got %r" % (transport, v["name"], k, expmap.get(k), gotmap.get(k)))
                good = False
        mtype = [x for k, x in tshark_leaves_all(pkt) if k == "e3ap.type"]
        if mtype != [v["type"]]:
            fail("aper/%s %s: type %r expected %r" % (transport, v["name"], mtype, v["type"]))
            good = False
        ok += good
    print("aper/%-5s %d/%d PDUs match asn1tools" % (transport, ok, len(vectors)))


def has_key(obj, prefix):
    for k, v in obj or []:
        if k.startswith(prefix) or (isinstance(v, P) and has_key(v, prefix)):
            return True
    return False


def tshark_leaves_all(pkt):
    out = []
    leaves(layer(pkt, "e3ap"), out)
    return out


def check_pb(tmp, transport, vectors, E3Pdu):
    pcap = os.path.join(tmp, "pb_%s.pcap" % transport)
    gen_pcap.BUILDERS[transport](vectors).write(pcap)
    pkts, raw = run_tshark(pcap, ("-o", "e3ap.encoding:3"))
    if "Lua Error" in raw:
        fail("pb/%s: Lua error in tshark output" % transport)
        return
    if len(pkts) != len(vectors):
        fail("pb/%s: %d PDUs decoded, %d expected" % (transport, len(pkts), len(vectors)))
        return
    ok = 0
    for v, pkt in zip(vectors, pkts):
        exp = pb_expected(E3Pdu, v["hex"])
        got = [x for k, x in tshark_leaves(pkt)]
        # the library does not report the decoded type; the dissector's own type key is checked
        if compare_multiset("pb/%s %s" % (transport, v["name"]), exp, got):
            mtype = [x for k, x in tshark_leaves_all(pkt) if k == "e3ap.type"]
            if mtype != [v["type"]]:
                fail("pb/%s %s: type %r expected %r" % (transport, v["name"], mtype, v["type"]))
            else:
                ok += 1
    print("pb/%-5s   %d/%d PDUs match the protobuf library" % (transport, ok, len(vectors)))


def check_json(tmp, transport, vectors):
    pcap = os.path.join(tmp, "json_%s.pcap" % transport)
    gen_pcap.BUILDERS[transport](vectors).write(pcap)
    pkts, raw = run_tshark(pcap)
    if "Lua Error" in raw:
        fail("json/%s: Lua error" % transport)
        return
    if len(pkts) != len(vectors):
        fail("json/%s: %d PDUs decoded, %d expected" % (transport, len(pkts), len(vectors)))
        return
    ok = 0
    for v, pkt in zip(vectors, pkts):
        mtype = [x for k, x in tshark_leaves_all(pkt) if k == "e3ap.type"]
        if mtype == [v["type"]] and has_key(layer(pkt, "e3ap"), "json."):
            ok += 1
        else:
            fail("json/%s %s: type %r, json tree %s" % (transport, v["name"], mtype, has_key(layer(pkt, "e3ap"), "json.")))
    print("json/%-5s %d/%d messages typed and handed to the JSON dissector" % (transport, ok, len(vectors)))


def flatten_aper(prefix, v, out):
    if isinstance(v, dict):
        for k, x in v.items():
            flatten_aper(prefix + "." + k, x, out)
    elif isinstance(v, tuple):
        flatten_aper(prefix + "." + v[0], v[1], out)
    elif isinstance(v, list):
        for x in v:
            flatten_aper(prefix + ".item", x, out)
    elif isinstance(v, str):
        out.append((prefix, str(ENUMS.get(v, v))))
    else:
        out.append((prefix, norm_val(v)))


def sm_pdus(codec, sm, ranfn, cases):
    """E3AP PDUs that carry encoded SM payloads. cases: (carrier field, E3 message, SM type, value)."""
    pdus = []
    for carrier, kind, tname, value in cases:
        payload = sm.encode(tname, value)
        if kind == "setupResponse":
            body = {"requestId": 42, "responseCode": "positive", "ranIdentifier": b"ran",
                    "ranFunctionList": [{"ranFunctionIdentifier": ranfn, "telemetryIdentifierList": [1],
                                         "controlIdentifierList": [1], carrier: payload}]}
        else:
            body = {"dAppIdentifier": 7, "ranFunctionIdentifier": ranfn, carrier: payload}
            if kind == "dAppControlAction":
                body["controlIdentifier"] = 1
            if kind == "dAppReport":
                body["sequenceId"] = 9
        pdu = codec.encode("E3-PDU", {"id": 42, "msg": (kind, body)})
        pdus.append({"name": kind + "/" + carrier, "type": kind, "hex": pdu.hex(),
                     "carrier": carrier, "tname": tname, "value": value})
    return pdus


def check_sm_aper(tmp, codec, smname, sm, cases, ranfn=1):
    vectors = sm_pdus(codec, sm, ranfn, cases)
    pcap = os.path.join(tmp, "sm_%s.pcap" % smname)
    gen_pcap.build_posix(vectors).write(pcap)
    pkts, raw = run_tshark(pcap, ("-o", "e3ap.sm_map:%d=%s" % (ranfn, smname)))
    if "Lua Error" in raw or len(pkts) != len(vectors):
        fail("sm/%s aper: %d of %d PDUs, lua error %s" % (smname, len(pkts), len(vectors), "Lua Error" in raw))
        return
    ok = 0
    for v, pkt in zip(vectors, pkts):
        prefix = "e3ap.sm.%s.%s" % (smname, v["carrier"])
        exp = []
        flatten_aper(prefix, v["value"], exp)
        got = [(k, x) for k, x in tshark_leaves(pkt) if k.startswith(prefix + ".")]
        expmap, gotmap = collections.defaultdict(list), collections.defaultdict(list)
        for k, x in exp:
            expmap[k].append(x)
        for k, x in got:
            gotmap[k].append(x)
        good = bool(exp)
        for k in set(expmap) | set(gotmap):
            if len(expmap[k]) != len(gotmap[k]) or not all(same(e, g) for e, g in zip(expmap[k], gotmap[k])):
                fail("sm/%s %s: %s expected %r got %r" % (smname, v["name"], k, expmap.get(k), gotmap.get(k)))
                good = False
        ok += good
    print("sm/%-8s aper %d/%d payloads decoded as %s" % (smname, ok, len(vectors), smname))


def check_sm_pb(tmp, smname, ranfn, E3Pdu, cases):
    """cases: (E3 message field, carrier field, SM message object)"""
    vectors = []
    for kind, carrier, smmsg in cases:
        m = E3Pdu()
        m.id = 42
        body = getattr(m, kind)
        body.dapp_identifier = 7
        body.ran_function_identifier = ranfn
        setattr(body, carrier, smmsg.SerializeToString())
        vectors.append({"name": kind + "/" + carrier, "type": "indicationMessage", "hex": m.SerializeToString().hex(),
                        "carrier": carrier, "msg": smmsg})
    pcap = os.path.join(tmp, "smpb_%s.pcap" % smname)
    gen_pcap.build_posix(vectors).write(pcap)
    pkts, raw = run_tshark(pcap, ("-o", "e3ap.encoding:3", "-o", "e3ap.sm_map:%d=%s" % (ranfn, smname)))
    if "Lua Error" in raw or len(pkts) != len(vectors):
        fail("sm/%s pb: %d of %d PDUs" % (smname, len(pkts), len(vectors)))
        return
    ok = 0
    for v, pkt in zip(vectors, pkts):
        exp = []

        def walk(msg):
            for f, x in msg.ListFields():
                for y in (x if f.is_repeated else [x]):
                    if f.message_type is not None:
                        walk(y)
                    else:
                        exp.append(norm_val(y) if not isinstance(y, str) else y)

        walk(v["msg"])
        got = [x for k, x in tshark_leaves(pkt) if k.startswith("e3ap.pb.sm.%s." % smname)]
        if compare_multiset("sm/%s pb %s" % (smname, v["name"]), exp, got):
            ok += 1
    print("sm/%-8s pb   %d/%d payloads decoded as %s" % (smname, ok, len(vectors), smname))


def check_zmq_live(tmp, vectors):
    """Real libzmq bytes (through a recording relay) decode to the PDUs that were sent."""
    try:
        import zmq  # noqa: F401
    except ImportError:
        print("zmq/live    skipped: pyzmq is not installed")
        return
    sys.path.insert(0, HERE)
    import zmq_live

    pcap = os.path.join(tmp, "zmq_live.pcap")
    sent = zmq_live.record(vectors, pcap)
    pkts, raw = run_tshark(pcap)
    got = []
    for pkt in pkts:
        got.extend(x for k, x in tshark_leaves_all(pkt) if k == "e3ap.type")
    if "Lua Error" in raw or "malformed" in raw.lower():
        fail("zmq/live: Lua error or malformed PDU")
    elif sorted(got) != sorted(t for t, _ in sent):
        fail("zmq/live: decoded %r, sent %r" % (sorted(got), sorted(t for t, _ in sent)))
    else:
        print("zmq/live    %d PDUs from real libzmq REQ/REP and PUB/SUB sockets decoded" % len(got))


def check_large_payloads(tmp, codec):
    """ranFunctionData is up to 256 KiB; above 16 KiB APER fragments the octets (X.691 11.9.3.8)."""
    vectors = []
    for n in (127, 128, 16383, 16384, 16385, 40000, 65000, 100000, 250000):
        data = bytes((i * 7) & 0xFF for i in range(n))
        body = {"requestId": 1, "responseCode": "positive", "ranIdentifier": b"r",
                "ranFunctionList": [{"ranFunctionIdentifier": 1, "telemetryIdentifierList": [],
                                     "controlIdentifierList": [], "ranFunctionData": data}]}
        vectors.append({"name": "n%d" % n, "type": "setupResponse", "data": data,
                        "hex": codec.encode("E3-PDU", {"id": 1, "msg": ("setupResponse", body)}).hex()})
    pcap = os.path.join(tmp, "large.pcap")
    gen_pcap.build_posix(vectors).write(pcap)
    pkts, raw = run_tshark(pcap)
    ok = 0
    for v, pkt in zip(vectors, pkts):
        got = [x for k, x in tshark_leaves(pkt) if k.endswith("ranFunctionData")]
        if got == [":".join("%02x" % b for b in v["data"])]:
            ok += 1
        else:
            fail("large/%s: payload differs" % v["name"])
    if len(pkts) != len(vectors):
        fail("large: %d of %d PDUs" % (len(pkts), len(vectors)))
    print("large       %d/%d payloads from 127 to 250000 octets are byte-exact (fragmented above 16384)" % (ok, len(vectors)))


def check_sctp_no_ppid(tmp, vectors):
    """A sender that stamps no payload protocol identifier is still served (SCTP port 9990)."""
    pcap = os.path.join(tmp, "sctp_ppid0.pcap")
    gen_pcap.build_sctp(vectors[:3], ppid=0).write(pcap)
    pkts, raw = run_tshark(pcap)
    types = [x for pkt in pkts for k, x in tshark_leaves_all(pkt) if k == "e3ap.type"]
    if "Lua Error" in raw or types != [v["type"] for v in vectors[:3]]:
        fail("sctp/ppid0: decoded %r" % types)
    else:
        print("sctp/ppid0  %d PDUs decoded without a payload protocol identifier" % len(types))


def check_negative(tmp, vectors):
    """A damaged PDU must be flagged, never raise a Lua error."""
    base = next(v for v in vectors if v["name"] == "SubscriptionRequest")
    cases = {
        "truncated": {"type": "subscriptionRequest", "name": "t", "hex": base["hex"][:-8]},
        "garbage": {"type": "subscriptionRequest", "name": "g", "hex": "ff" * 12},
        "empty-ish": {"type": "setupRequest", "name": "e", "hex": "00"},
    }
    for name, vec in cases.items():
        pcap = os.path.join(tmp, "neg_%s.pcap" % name)
        gen_pcap.build_posix([vec]).write(pcap)
        cmd = [TSHARK, "-X", "lua_script:" + LUA, "-r", pcap, "-T", "json"]
        p = subprocess.run(cmd, capture_output=True, text=True)
        out = p.stdout + p.stderr
        if "Lua Error" in out or "Traceback" in out:
            fail("negative/%s: Lua error" % name)
        elif "e3ap.malformed" not in out and "malformed" not in out.lower():
            fail("negative/%s: not reported as malformed" % name)
        else:
            print("negative/%-9s flagged as malformed, no Lua error" % name)


def main():
    import asn1tools
    from google.protobuf import descriptor_pb2, descriptor_pool, message_factory

    codec = asn1tools.compile_files(os.path.join(ROOT, "messages/asn1/V1/e3ap-1.0.0.asn1"), "per")
    for t in asn1tools.parse_files(os.path.join(ROOT, "messages/asn1/V1/e3ap-1.0.0.asn1"))["E3"]["types"].values():
        if t["type"] == "ENUMERATED":
            for pair in t["values"]:
                if pair:
                    ENUMS[pair[0]] = pair[1]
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
        E3Pdu = message_factory.GetMessageClass(
            pool.FindFileByName(fds.file[0].name).message_types_by_name["E3Pdu"])

        vec = {n: json.load(open(os.path.join(TOOL, "vectors", n + ".json"))) for n in ("aper", "json", "pb")}
        for transport in ("posix", "sctp", "zmq"):
            check_aper(tmp, transport, vec["aper"], codec)
            check_pb(tmp, transport, vec["pb"], E3Pdu)
            check_json(tmp, transport, vec["json"])
        check_negative(tmp, vec["aper"])
        check_zmq_live(tmp, vec["aper"])
        check_sctp_no_ppid(tmp, vec["aper"])
        check_large_payloads(tmp, codec)

        # service models: the one libe3 ships, and the OAI ones when a checkout is given
        simple = asn1tools.compile_files(os.path.join(ROOT, "examples/sm_simple/e3sm_simple.asn"), "per")
        check_sm_aper(tmp, codec, "simple", simple, [
            ("ranFunctionData", "setupResponse", "Simple-RanFunctionData", {"name": b"simple_sm"}),
            ("protocolData", "indicationMessage", "Simple-Indication", {"data1": 5, "timestamp": 1700000000, "payload": b"\x01\x02\x03"}),
            ("protocolData", "indicationMessage", "Simple-Indication", {"data1": 2147483647}),
            ("actionData", "dAppControlAction", "Simple-Control", {"samplingThreshold": 80}),
            ("reportData", "dAppReport", "Simple-DAppReport", {"bin1": 42}),
        ])
        ds2 = os.path.join(tmp, "s.pb")
        subprocess.check_call(["protoc", "-I", os.path.join(ROOT, "examples/sm_simple"), "--descriptor_set_out=" + ds2,
                               os.path.join(ROOT, "examples/sm_simple/e3sm_simple.proto")])
        sfds = descriptor_pb2.FileDescriptorSet()
        sfds.ParseFromString(open(ds2, "rb").read())
        spool = descriptor_pool.DescriptorPool()
        for f in sfds.file:
            spool.Add(f)
        sfile = spool.FindFileByName(sfds.file[0].name)
        SInd = message_factory.GetMessageClass(sfile.message_types_by_name["SimpleIndication"])
        SRan = message_factory.GetMessageClass(sfile.message_types_by_name["SimpleRanFunctionData"])
        ind = SInd()
        ind.data1 = 9
        ind.payload = b"\xaa\xbb"
        ran = SRan()
        ran.name = "simple_sm"
        check_sm_pb(tmp, "simple", 1, E3Pdu, [("indication_message", "protocol_data", ind)])

        oai = os.environ.get("OAI_DIR")
        if oai:
            base = os.path.join(oai, "openair2/E3AP/service_models")
            spec = asn1tools.compile_files(os.path.join(base, "spectrum_sm/MESSAGES/ASN1/V1/e3sm_spectrum.asn"), "per")
            check_sm_aper(tmp, codec, "spectrum", spec, [
                ("ranFunctionData", "setupResponse", "Spectrum-RanFunctionData",
                 {"name": b"spectrum_sm", "version": 1, "description": b"spectrum sensing"}),
                ("protocolData", "indicationMessage", "Spectrum-SensingIndication",
                 {"timestamp": 123456789012, "sfn": 100, "slot": 7, "shmName": b"/e3_l2_sensing", "shmWriteIdx": 3,
                  "nRanges": 4}),
            ])
            kpm = asn1tools.compile_files(os.path.join(base, "l1_kpm_sm/MESSAGES/ASN1/V1/e3sm_l1_kpm.asn"), "per")
            check_sm_aper(tmp, codec, "l1_kpm", kpm, [
                ("ranFunctionData", "setupResponse", "L1KPM-RanFunctionData",
                 {"name": b"l1_kpm_sm", "version": 1, "description": b"L1 KPM"}),
                ("protocolData", "indicationMessage", "L1KPM-Indication",
                 {"iqSamplesRef": {"shmName": b"/e3_ran_buffers", "fhBufferIndex": 1, "fhWriteIndex": 4000000000},
                  "timestamp": 987654321, "sfn": 12, "slot": 3, "cellId": 5}),
            ])
        else:
            print("sm/spectrum, sm/l1_kpm skipped: set OAI_DIR to an openairinterface5g checkout")

    if failures:
        print("\n%d failure(s)" % len(failures))
        return 1
    print("\nall checks passed")
    return 0


if __name__ == "__main__":
    sys.exit(main())
