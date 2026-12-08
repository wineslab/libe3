#!/usr/bin/env python3
# SPDX-FileCopyrightText: Copyright (c) 2026 Northeastern University
# SPDX-License-Identifier: Apache-2.0
"""Real libzmq traffic through the dissector, without root and without a network capture.

Real ZMQ sockets (REQ/REP, PUB/SUB, the three socket pairs libe3's ZMQ link uses) talk
through a TCP relay that records every byte it forwards. The recording is written as a pcap
with the E3 port numbers, so the bytes in it are libzmq's own greeting, handshake, subscription
and framing rather than ones built by gen_pcap.py.

Needs pyzmq. Run by run_tests.py when pyzmq is installed.
"""

import json
import os
import socket
import sys
import threading
import time

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.dirname(HERE))

import gen_pcap  # noqa: E402


class Relay:
    """Forward one client connection to a server and log the bytes in arrival order."""

    def __init__(self, target_port, log, tag):
        self.log, self.tag = log, tag
        self.srv = socket.socket()
        self.srv.bind(("127.0.0.1", 0))
        self.srv.listen(1)
        self.port = self.srv.getsockname()[1]
        self.target = target_port
        threading.Thread(target=self._run, daemon=True).start()

    def _run(self):
        c, _ = self.srv.accept()
        s = socket.create_connection(("127.0.0.1", self.target))

        def pipe(a, b, d):
            while True:
                try:
                    data = a.recv(65536)
                except OSError:
                    return
                if not data:
                    return
                self.log.append((self.tag, d, data))
                try:
                    b.sendall(data)
                except OSError:
                    return

        threading.Thread(target=pipe, args=(c, s, "c"), daemon=True).start()
        threading.Thread(target=pipe, args=(s, c, "s"), daemon=True).start()


def wait_subscribed(log, tag, timeout=10):
    """A PUB drops what it sends before the subscription arrives; wait until it has."""
    end = time.time() + timeout
    while time.time() < end:
        if any(t == tag and b"SUBSCRIBE" in data for t, _, data in list(log)):
            time.sleep(0.3)
            return
        time.sleep(0.05)
    raise SystemExit("no subscription seen on %d" % tag)


def record(vectors, out):
    import zmq

    by = {v["type"]: bytes.fromhex(v["hex"]) for v in vectors}
    ctx = zmq.Context()
    ctx.setsockopt(zmq.LINGER, 0)
    log = []

    def sock(kind):
        x = ctx.socket(kind)
        x.setsockopt(zmq.RCVTIMEO, 5000)
        x.setsockopt(zmq.SNDTIMEO, 5000)
        return x

    # 9990: the RAN's REP answers the dApp's REQ
    rep = sock(zmq.REP)
    p = rep.bind_to_random_port("tcp://127.0.0.1")
    rel = Relay(p, log, 9990)
    req = sock(zmq.REQ)
    req.connect("tcp://127.0.0.1:%d" % rel.port)

    def serve():
        rep.recv()
        rep.send(by["setupResponse"])

    t = threading.Thread(target=serve)
    t.start()
    req.send(by["setupRequest"])
    req.recv()
    t.join()

    # 9991: the RAN's PUB sends to the dApp's SUB
    pub = sock(zmq.PUB)
    p = pub.bind_to_random_port("tcp://127.0.0.1")
    rel = Relay(p, log, 9991)
    sub = sock(zmq.SUB)
    sub.setsockopt(zmq.SUBSCRIBE, b"")
    sub.connect("tcp://127.0.0.1:%d" % rel.port)
    wait_subscribed(log, 9991)
    pub.send(by["subscriptionResponse"])
    pub.send(by["indicationMessage"])
    pub.send(by["xAppControlAction"])
    for _ in range(3):
        sub.recv()

    # 9999: the dApp's PUB sends to the RAN's SUB
    rsub = sock(zmq.SUB)
    rsub.setsockopt(zmq.SUBSCRIBE, b"")
    p = rsub.bind_to_random_port("tcp://127.0.0.1")
    rel = Relay(p, log, 9999)
    dpub = sock(zmq.PUB)
    dpub.connect("tcp://127.0.0.1:%d" % rel.port)
    # a bound SUB attaches its pipe, and so sends its subscription, only while the application
    # is inside a socket call, as a running agent is
    got = []
    rx = threading.Thread(target=lambda: [got.append(rsub.recv()) for _ in range(3)])
    rx.start()
    wait_subscribed(log, 9999)
    dpub.send(by["subscriptionRequest"])
    dpub.send(by["dAppReport"])
    dpub.send(by["dAppControlAction"])
    rx.join()
    time.sleep(0.2)

    pc = gen_pcap.Pcap()
    conns = {}
    for port, d, data in log:
        if port not in conns:
            conns[port] = gen_pcap.Tcp(pc, 42000 + port % 100, port)
        conns[port].data(d, data)
    pc.write(out)
    for s_ in (req, rep, pub, sub, rsub, dpub):
        s_.close(0)
    ctx.term()
    return [("setupRequest", 9990), ("setupResponse", 9990), ("subscriptionResponse", 9991),
            ("indicationMessage", 9991), ("xAppControlAction", 9991), ("subscriptionRequest", 9999),
            ("dAppReport", 9999), ("dAppControlAction", 9999)]


if __name__ == "__main__":
    vectors = json.load(open(os.path.join(os.path.dirname(HERE), "vectors", "aper.json")))
    print(record(vectors, sys.argv[1]))
