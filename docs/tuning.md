# Tuning for latency: the suggested configuration

Which settings give the shortest round trip between a RAN and a dApp, measured, and what to
use when you cannot spare the cores.

## Suggested configuration

**The fastest: give the I/O threads cores of their own, and busy-poll.**

| Setting | Value |
|---|---|
| `io_thread_affinity` | **unset (-1)**, so the scheduler places the threads |
| Link | `E3LinkLayer::URING` |
| `LIBE3_URING_SQPOLL` | `1` |
| `LIBE3_URING_BUSY_POLL_US` | above the gap between PDUs (500 for an indication per 30 kHz slot) |

It needs spare cores: one spinning kernel thread per connector and one busy-polling receiving
thread, on top of libe3's own threads. On a machine without them it is the slowest setting, see
[docs/connectors/uring.md](connectors/uring.md). Isolate the cores it uses
(`isolcpus`, `nohz_full`, `rcu_nocbs`) and pin the kernel thread with `LIBE3_URING_SQPOLL_CPU`.

**If you must pin the I/O threads** (`io_thread_affinity` set), all of an agent's I/O threads then
take turns on one core, and libe3 skips the yield step of its queue waits for that reason (below).
Pinned, io_uring with busy polling reaches 19.9 µs on IPC at 65 µs of CPU per round trip; adding
`LIBE3_URING_SQPOLL=1` takes another 1 µs off for twice the CPU. That is 2 to 3 µs behind the suggested
configuration.

**If cores are scarce**, plain POSIX with `io_thread_affinity` gives 20.5 µs on IPC at 64 µs of CPU,
and nothing spins.

## What was measured

One container with 6 exclusive cores on an Intel Xeon Platinum 8462Y+ server, kernel 5.14,
`test_bench_full_loop_latency` with a RAN and a dApp in one process, ASN.1, 2000 round trips after
100 of warm-up, 5 interleaved rounds per cell. Microseconds, **round trip p50 / p99**, median of the
rounds. "One core": `--ran-cpu` and `--dapp-cpu` set, each agent's I/O threads on one core of its own.
"Own cores": no affinity, the threads float over the six cores. "Before" is libe3 0.7.0, which
yields in every queue wait; "now" skips the yield when `io_thread_affinity` is set.

**IPC**

| Link | One core, before | One core, now | Own cores, before | Own cores, now |
|---|---|---|---|---|
| ZeroMQ | 52.5 / 62 | 51.3 / 60 | 54.6 / 62 | 54.4 / 61 |
| POSIX | 39.2 / 101 | **20.5 / 28** | 18.1 / 20 | 18.0 / 20 |
| io_uring | 26.9 / 32 | 26.6 / 31 | 23.2 / 35 | 22.2 / 34 |
| io_uring, busy polling | 38.4 / 1043 | **19.9 / 23** | 17.5 / 19 | 17.3 / 19 |
| io_uring, SQPOLL + busy polling | 38.2 / 1041 | **18.9 / 23** | 16.7 / 19 | **16.8 / 19** |

**TCP**

| Link | One core, before | One core, now | Own cores, before | Own cores, now |
|---|---|---|---|---|
| ZeroMQ | 55.5 / 66 | 54.3 / 66 | 57.5 / 66 | 57.3 / 78 |
| POSIX | 39.2 / 104 | **20.6 / 29** | 19.1 / 21 | 19.0 / 21 |
| io_uring | 28.3 / 34 | 27.4 / 33 | 24.3 / 28 | 24.6 / 33 |
| io_uring, busy polling | 40.0 / 1045 | **22.6 / 27** | 20.2 / 22 | 20.2 / 22 |
| io_uring, SQPOLL + busy polling | 40.4 / 1045 | **21.9 / 26** | 19.5 / 22 | **19.8 / 22** |

CPU per round trip, both ends, one core, before then now (µs): ZeroMQ 113 then 64; POSIX 125 then
64; io_uring 64 then 36; io_uring with busy polling 138 then 65; SQPOLL with busy polling 290 then 133.
The "own cores" rows did not change (within the spread of the rounds): the change touches only what
runs when the threads are pinned.

## Why pinning used to cost a round trip, and what changed

libe3's queue between the threads that emit a PDU and the thread that sends it waits in three steps: a
short spin, a hundred `sched_yield()` calls, then a condition variable that `push()` signals. The
yield step keeps the outbound thread runnable for about 35 µs after each send. On cores of their own
that is a gain: a PDU that arrives in the window is taken without a wake-up (the queuing hop is 0.4 µs
instead of 3 to 4). With `io_thread_affinity` the inbound and outbound threads share a core, and the
yielding thread keeps it from the inbound thread, which waits for the yields to end before it reads
what arrived: the dApp-to-RAN hop took 17 µs where it takes 2 on a core of its own.

Since libe3 0.7.1 the queues are built without the yield step when `io_thread_affinity` is set, and with
it when it is not. Nothing to configure. A machine where the pin fails ("thread left unpinned" in the
log) keeps the no-yield behavior for that run.

## Not covered

- ZeroMQ shows no change in latency: its own I/O thread adds a hop of about 16 µs in every
  configuration, which hides what pinning used to cost. It gains the CPU only.
- SCTP and the encodings other than ASN.1 were not run for this page.
- One machine, a pod on a shared node, not bare metal with isolated cores. Read the direction, not the
  absolute microseconds; the Arm numbers in [docs/connectors/uring.md](connectors/uring.md) differ.
