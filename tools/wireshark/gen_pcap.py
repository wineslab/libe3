#!/usr/bin/env python3
# SPDX-FileCopyrightText: Copyright (c) 2026 Northeastern University
# SPDX-License-Identifier: Apache-2.0
"""Write a .pcap that carries E3 PDUs the way each libe3 link puts them on the wire.

Standard library only. The PDU bytes come from a vectors file, so the captures hold real
libe3 encodings; only the packet headers are made up.

    gen_pcap.py --transport posix|sctp|zmq --vectors vectors/aper.json -o out.pcap

A vectors file is a JSON list of {"name", "type", "hex"} (APER, Protobuf) or
{"name", "type", "json"} (JSON). "type" is the E3AP message name (camelCase).

Transports (docs/e3ap/04-encoding.md, "Transports"):
  posix  TCP port 9990, each PDU preceded by a 4-octet big-endian length
  sctp   SCTP port 9990, one PDU per DATA chunk, PPID 0x00E3A001, indications on stream 1
  zmq    ZMTP 3.x over TCP: setup 9990 (REQ/REP), dApp to RAN 9999, RAN to dApp 9991
"""

import argparse
import json
import struct

SCTP_PPID = 0x00E3A001
CLIENT_IP, SERVER_IP = "10.0.0.2", "10.0.0.1"

# message type -> (zmq port, direction). "c" is dApp to RAN, "s" is RAN to dApp.
# The channels are those of docs/e3ap/01-identity-and-registration.md: 9990 setup (REQ/REP),
# 9999 inbound to the agent (PUB/SUB), 9991 outbound from the agent (PUB/SUB). A CONTROL
# RESPONSE travels both ways in the protocol; the vectors only use the agent's.
ROUTE = {
    "setupRequest": (9990, "c"), "setupResponse": (9990, "s"),
    "subscriptionRequest": (9999, "c"), "subscriptionDelete": (9999, "c"),
    "dAppControlAction": (9999, "c"), "dAppReport": (9999, "c"), "releaseMessage": (9999, "c"),
    "subscriptionResponse": (9991, "s"), "indicationMessage": (9991, "s"),
    "xAppControlAction": (9991, "s"), "controlResponse": (9991, "s"), "messageAck": (9991, "s"),
}


# ------------------------------------------------------------------ checksums


def ip_sum(b):
    if len(b) % 2:
        b += b"\0"
    s = sum(struct.unpack("!%dH" % (len(b) // 2), b))
    while s >> 16:
        s = (s & 0xFFFF) + (s >> 16)
    return (~s) & 0xFFFF


def _crc32c_table():
    t = []
    for i in range(256):
        c = i
        for _ in range(8):
            c = (c >> 1) ^ 0x82F63B78 if c & 1 else c >> 1
        t.append(c)
    return t


_T = _crc32c_table()


def crc32c(b):
    c = 0xFFFFFFFF
    for x in b:
        c = _T[(c ^ x) & 0xFF] ^ (c >> 8)
    return (~c) & 0xFFFFFFFF


def ip4(s):
    return bytes(int(x) for x in s.split("."))


# ------------------------------------------------------------------ packet builders


class Pcap:
    def __init__(self):
        self.pkts = []
        self.t = 1756800000.0

    def add(self, frame):
        self.t += 0.001
        sec = int(self.t)
        self.pkts.append(struct.pack("<IIII", sec, int((self.t - sec) * 1e6), len(frame), len(frame)) + frame)

    def write(self, path):
        with open(path, "wb") as f:
            f.write(struct.pack("<IHHiIII", 0xA1B2C3D4, 2, 4, 0, 0, 65535, 1))
            f.write(b"".join(self.pkts))


def eth_ip(src, dst, proto, payload, ident):
    ip = struct.pack("!BBHHHBBH4s4s", 0x45, 0, 20 + len(payload), ident, 0x4000, 64, proto, 0,
                     ip4(src), ip4(dst))
    ip = ip[:10] + struct.pack("!H", ip_sum(ip)) + ip[12:]
    return b"\x02\0\0\0\0\x01" + b"\x02\0\0\0\0\x02" + b"\x08\x00" + ip + payload


class Tcp:
    """One TCP connection; the client is the dApp, the server the RAN."""

    def __init__(self, pcap, cport, sport):
        self.p, self.cport, self.sport = pcap, cport, sport
        self.seq = {"c": 1000, "s": 5000}
        self.ident = 1
        self._send("c", b"", 0x02)  # SYN
        self.seq["c"] += 1
        self._send("s", b"", 0x12, ack=self.seq["c"])  # SYN ACK
        self.seq["s"] += 1
        self._send("c", b"", 0x10)  # ACK

    def _send(self, d, data, flags, ack=None):
        src, dst = (CLIENT_IP, SERVER_IP) if d == "c" else (SERVER_IP, CLIENT_IP)
        sp, dp = (self.cport, self.sport) if d == "c" else (self.sport, self.cport)
        o = "s" if d == "c" else "c"
        a = self.seq[o] if ack is None else ack
        hdr = struct.pack("!HHIIBBHHH", sp, dp, self.seq[d], a if flags & 0x10 else 0, 5 << 4, flags,
                          65535, 0, 0)
        pseudo = ip4(src) + ip4(dst) + struct.pack("!BBH", 0, 6, len(hdr) + len(data))
        csum = ip_sum(pseudo + hdr + data)
        hdr = hdr[:16] + struct.pack("!H", csum) + hdr[18:]
        self.p.add(eth_ip(src, dst, 6, hdr + data, self.ident))
        self.ident += 1

    def data(self, d, payload, mss=1448):
        # A PDU of up to 256 KiB does not fit one IPv4 packet: send it as MSS-sized segments.
        for i in range(0, max(len(payload), 1), mss):
            seg = payload[i:i + mss]
            self._send(d, seg, 0x18)
            self.seq[d] += len(seg)
        self._send("s" if d == "c" else "c", b"", 0x10)


def sctp_data(pcap, d, tsn, stream, ssn, payload, cport=40000, sport=9990, ppid=SCTP_PPID):
    pad = (-len(payload)) % 4
    chunk = struct.pack("!BBHIHHI", 0, 0x03, 16 + len(payload), tsn, stream, ssn, ppid) + payload + b"\0" * pad
    sp, dp = (cport, sport) if d == "c" else (sport, cport)
    hdr = struct.pack("!HHII", sp, dp, 0xDEADBEEF, 0)
    c = crc32c(hdr + chunk)
    hdr = hdr[:8] + struct.pack("<I", c)  # CRC32c is carried in little endian
    src, dst = (CLIENT_IP, SERVER_IP) if d == "c" else (SERVER_IP, CLIENT_IP)
    pcap.add(eth_ip(src, dst, 132, hdr + chunk, tsn))


# ------------------------------------------------------------------ ZMTP 3.x (NULL mechanism)


def zmtp_greeting(as_server):
    return (b"\xff" + b"\0" * 8 + b"\x7f" + b"\x03\x00" + b"NULL".ljust(20, b"\0")
            + bytes([1 if as_server else 0]) + b"\0" * 31)


def zmtp_frame(body, more=False, command=False):
    flags = (1 if more else 0) | (4 if command else 0)
    if len(body) > 255:
        return bytes([flags | 2]) + struct.pack("!Q", len(body)) + body
    return bytes([flags, len(body)]) + body


def zmtp_ready(socket_type):
    name = b"\x05READY"
    key = b"Socket-Type"
    prop = bytes([len(key)]) + key + struct.pack("!I", len(socket_type)) + socket_type
    return zmtp_frame(name + prop, command=True)


# ------------------------------------------------------------------ scenarios


def load(path):
    with open(path) as f:
        return json.load(f)


def payload_of(v):
    if "hex" in v:
        return bytes.fromhex(v["hex"])
    return json.dumps(v["json"], separators=(",", ":")).encode()


def build_posix(vectors, link_port=9990):
    pc = Pcap()
    c = Tcp(pc, 40000, link_port)
    for v in vectors:
        d = ROUTE[v["type"]][1]
        p = payload_of(v)
        c.data(d, struct.pack("!I", len(p)) + p)
    return pc


def build_sctp(vectors, ppid=SCTP_PPID):
    pc = Pcap()
    tsn = {"c": 100, "s": 200}
    for v in vectors:
        d = ROUTE[v["type"]][1]
        stream = 1 if v["type"] == "indicationMessage" else 0
        sctp_data(pc, d, tsn[d], stream, 0, payload_of(v), ppid=ppid)
        tsn[d] += 1
    return pc


def build_zmq(vectors):
    pc = Pcap()
    # (port) -> (connection, socket type of the dApp side, of the RAN side)
    socks = {9990: (b"REQ", b"REP"), 9999: (b"PUB", b"SUB"), 9991: (b"SUB", b"PUB")}
    conns = {}
    for port, (ctype, stype) in socks.items():
        if not any(ROUTE[v["type"]][0] == port for v in vectors):
            continue
        t = Tcp(pc, 41000 + port % 100, port)
        t.data("c", zmtp_greeting(False)[:10])  # libzmq sends the signature first
        t.data("s", zmtp_greeting(True)[:10])
        t.data("c", zmtp_greeting(False)[10:])
        t.data("s", zmtp_greeting(True)[10:])
        t.data("c", zmtp_ready(ctype))
        t.data("s", zmtp_ready(stype))
        if port == 9999:  # the RAN's SUB tells the dApp's PUB it wants everything
            t.data("s", zmtp_frame(b"\x09SUBSCRIBE", command=True))
        if port == 9991:
            t.data("c", zmtp_frame(b"\x09SUBSCRIBE", command=True))
        conns[port] = t
    for v in vectors:
        port, d = ROUTE[v["type"]]
        p = payload_of(v)
        if port == 9990:  # REQ/REP puts an empty delimiter frame in front
            conns[port].data(d, zmtp_frame(b"", more=True) + zmtp_frame(p))
        else:
            conns[port].data(d, zmtp_frame(p))
    return pc


BUILDERS = {"posix": build_posix, "sctp": build_sctp, "zmq": build_zmq}


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--transport", choices=BUILDERS, required=True)
    ap.add_argument("--vectors", required=True)
    ap.add_argument("-o", "--out", required=True)
    a = ap.parse_args()
    BUILDERS[a.transport](load(a.vectors)).write(a.out)


if __name__ == "__main__":
    main()
