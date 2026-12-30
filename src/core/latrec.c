/**
 * @file latrec.c
 * @brief Per-thread ring storage and sequence allocator for latrec.
 *
 * latrec.h is usable on its own with an explicitly owned latrec_t. This file
 * backs the convenience API on top of it: one ring per calling thread, opened
 * on first stamp, named `<prefix>.<tid>` and closed when the thread ends, plus
 * the process-wide sequence counter. Keeping the storage in one translation unit
 * gives a single ring per thread rather than one per includer.
 *
 * SPDX-FileCopyrightText: Copyright (c) 2026 Northeastern University
 * SPDX-License-Identifier: Apache-2.0
 */

#include "libe3/latrec.h"

#include <errno.h>   /* program_invocation_short_name */
#include <pthread.h>
#include <sys/syscall.h>

/** Capacity of a per-thread ring, as a power of two. The mapping is pre-faulted
 * at open, so the ring is resident and a stamp costs the same at any size; the
 * size sets the footprint and how long a run fits before wrapping. It is
 * file-backed, so that footprint is page cache and disk, not anonymous memory.
 *
 * Every thread that stamps in a LIBE3_ENABLE_LATREC build opens a ring, with
 * no per-run opt-out, so this default is what an ordinary run of an enabled
 * build costs per thread. It is deliberately modest for that reason: a long
 * capture raises it per role (see entries_log2() below and docs/utilities/latrec.md)
 * rather than every test and example paying for a capacity only a benchmark
 * needs. A ring that wrapped says so: rec_count keeps counting past the
 * capacity. */
#ifndef LATREC_TLS_ENTRIES_LOG2
#define LATREC_TLS_ENTRIES_LOG2 18 /**< 256 K records = 8 MiB per thread */
#endif
#define LATREC_ENTRIES_LOG2_MIN 12 /**< Smallest ring capacity accepted from the environment, as a power of two */
#define LATREC_ENTRIES_LOG2_MAX 28 /**< Largest ring capacity accepted from the environment, as a power of two */
#define LATREC_MAX_RINGS 64        /**< Per-thread rings tracked for the flush at exit */

/** Threads refer here until they open a ring of their own. It stays zeroed, so
 * enabled == 0 and a stamp from a thread that never called latrec_tls_open()
 * is discarded at the same check that disables tracing globally. */
static latrec_t           disabled_ring;
/** Where a thread refers after its ring was closed at its end, or could not be
 * opened. Also zeroed, and not disabled_ring, so the thread tries no second time. */
static latrec_t           no_ring;

__thread latrec_t* latrec_tls = &disabled_ring;

static latrec_t*          open_rings[LATREC_MAX_RINGS];   /**< rings of running threads, to flush at exit */
static int                n_open_rings;                   /**< entries used in open_rings */
static pthread_mutex_t    rings_mu = PTHREAD_MUTEX_INITIALIZER; /**< guards open_rings and output_dir */
static pthread_once_t     hooks_once = PTHREAD_ONCE_INIT;       /**< installs the hooks below once */
static pthread_key_t      ring_key;                       /**< its destructor closes a thread's ring */
static int                ring_key_made;                  /**< nonzero once ring_key exists */

/** Threads that are still running at exit, the main thread among them, have not
 * closed their rings, so their rec_count and closing clock pair are refreshed
 * here. Records are valid without this (t_ns != 0); it only fills in the header
 * counts. */
static void flush_open_rings(void)
{
    pthread_mutex_lock(&rings_mu);
    for (int i = 0; i < n_open_rings; i++) latrec_heartbeat(open_rings[i]);
    pthread_mutex_unlock(&rings_mu);
}

/** Close the ending thread's ring: final header, then unmap. The file stays.
 * No msync(): it can block the thread for the whole ring on a disk, and the
 * file has the records without it.
 * @param arg the thread's ring */
static void close_ring(void* arg)
{
    latrec_t* r = (latrec_t*)arg;
    latrec_tls = &no_ring;
    pthread_mutex_lock(&rings_mu);
    for (int i = 0; i < n_open_rings; i++) {
        if (open_rings[i] == r) {
            open_rings[i] = open_rings[--n_open_rings];
            break;
        }
    }
    pthread_mutex_unlock(&rings_mu);
    if (r->enabled) {
        latrec_heartbeat(r);
        munmap(r->map, r->map_len);
    }
    free(r);
}

/** Install the flush at process exit and the close at thread end. */
static void install_hooks(void)
{
    atexit(flush_open_rings);
    ring_key_made = pthread_key_create(&ring_key, close_ring) == 0;
}

/** A thread that ends after dlclose() must not call close_ring(). */
__attribute__((destructor)) static void remove_key(void)
{
    if (ring_key_made) pthread_key_delete(ring_key);
}

/** Claim a ring name that no file in `dir` has. The kernel gives a thread ID
 * out again, and latrec_open_in() replaces a file of the same name, so a used
 * `<role>.<tid>` gets a number appended.
 * @param dir ring directory, created if missing (one level only)
 * @param role ring role, at most 40 characters are used
 * @param name receives the name
 * @return 0 on success, -1 with errno when no name could be claimed */
static int claim_name(const char* dir, const char* role, char name[64])
{
    const long tid = (long)syscall(SYS_gettid);
    snprintf(name, 64, "%.40s.%ld", role, tid);
    mkdir(dir, 0755);                /* EEXIST is the normal case; ignore */
    for (unsigned n = 1;; n++) {
        char path[512], part[520];   /* as in latrec_open_in() */
        const int len = snprintf(path, sizeof(path), "%s/%s.latrec", dir, name);
        if (len < 0 || (size_t)len >= sizeof(path)) {
            errno = ENAMETOOLONG;
            return -1;
        }
        snprintf(part, sizeof(part), "%s.part", path);
        /* The .part file claims the name, against a process in another PID
         * namespace that shares the directory. latrec_open_in() uses it next. */
        const int fd = open(part, O_CREAT | O_EXCL | O_RDWR, 0644);
        if (fd >= 0) {
            close(fd);
            const int err = access(path, F_OK) == 0 ? EEXIST : errno;
            if (err == ENOENT) return 0;
            unlink(part);
            errno = err;
        }
        if (errno != EEXIST) return -1;
        snprintf(name, 64, "%.40s.%ld.%u", role, tid, n);
    }
}

/** LATREC_ENTRIES_LOG2 overrides the compiled-in capacity; out-of-range and
 * unparseable values fall back to it.
 * @param name environment variable to read
 * @return the capacity as a power of two, 0 when the variable is unset or invalid */
static unsigned entries_log2_from(const char* name)
{
    const char* e = getenv(name);
    if (e && *e) {
        char* end = NULL;
        long v = strtol(e, &end, 10);
        if (end && !*end && v >= LATREC_ENTRIES_LOG2_MIN && v <= LATREC_ENTRIES_LOG2_MAX)
            return (unsigned)v;
        fprintf(stderr, "[latrec] ignoring %s=%s (expected %d..%d)\n",
                name, e, LATREC_ENTRIES_LOG2_MIN, LATREC_ENTRIES_LOG2_MAX);
    }
    return 0;
}

/** Ring capacity for a role: LATREC_ENTRIES_LOG2_<ROLE> if set, else
 * LATREC_ENTRIES_LOG2, else the compiled-in default. The per-role name is the
 * role uppercased with every non-alphanumeric character replaced by '_', so
 * role "oai.mac" reads LATREC_ENTRIES_LOG2_OAI_MAC. Roles differ by orders of
 * magnitude in stamp rate, so sizing them together either wastes memory or
 * wraps the busiest ring.
 * @param role ring role, NULL or empty for no per-role override
 * @return the capacity as a power of two */
static unsigned entries_log2(const char* role)
{
    if (role && *role) {
        char name[128];
        int n = snprintf(name, sizeof(name), "LATREC_ENTRIES_LOG2_%s", role);
        if (n > 0 && (size_t)n < sizeof(name)) {
            for (char* c = name + sizeof("LATREC_ENTRIES_LOG2_") - 1; *c; c++)
                *c = (*c >= 'a' && *c <= 'z') ? (char)(*c - 'a' + 'A')
                   : ((*c >= 'A' && *c <= 'Z') || (*c >= '0' && *c <= '9')) ? *c : '_';
            const unsigned v = entries_log2_from(name);
            if (v)
                return v;
        }
    }
    const unsigned v = entries_log2_from("LATREC_ENTRIES_LOG2");
    return v ? v : LATREC_TLS_ENTRIES_LOG2;
}

/** Process-wide ring directory. Written once at start-up by whoever owns the
 * process, read by every thread that opens a ring; the mutex is only there to
 * make that publication well-defined, since ring opens are not on a hot path. */
static char output_dir[512];

void latrec_set_output_dir(const char* dir)
{
    pthread_mutex_lock(&rings_mu);
    if (dir && *dir) snprintf(output_dir, sizeof(output_dir), "%s", dir);
    else             output_dir[0] = '\0';
    pthread_mutex_unlock(&rings_mu);
}

latrec_t* latrec_tls_open_as(const char* role)
{
    if (latrec_tls != &disabled_ring) return latrec_tls;   /* already opened */
    latrec_tls = &no_ring;                                 /* until it is open */

    if (!role || !*role) {
#ifdef __GLIBC__
        role = program_invocation_short_name;
#else
        role = "latrec";
#endif
    }
    char dir[sizeof(output_dir)];
    pthread_mutex_lock(&rings_mu);
    memcpy(dir, output_dir, sizeof(dir));
    pthread_mutex_unlock(&rings_mu);
    if (!dir[0]) snprintf(dir, sizeof(dir), "%s", LATREC_DEFAULT_DIR);

    /* The close at thread end is set up first: a ring that nobody closes would
     * stay mapped. Heap, not TLS: flush_open_rings() may read the ring while
     * the thread exits. */
    pthread_once(&hooks_once, install_hooks);
    latrec_t* r = (latrec_t*)calloc(1, sizeof(*r));
    int err = !r ? ENOMEM : !ring_key_made ? EAGAIN : pthread_setspecific(ring_key, r);
    if (err != 0) {
        free(r);
        fprintf(stderr, "[latrec] no ring for a %s thread: %s\n", role, strerror(err));
        return latrec_tls;
    }

    char name[64];
    if (claim_name(dir, role, name) != 0 || latrec_open_in(r, dir, name, entries_log2(role)) != 1) {
        fprintf(stderr, "[latrec] no ring for a %s thread in %s: %s\n", role, dir, strerror(errno));
        return latrec_tls;           /* close_ring() frees r */
    }
    latrec_tls = r;
    pthread_mutex_lock(&rings_mu);
    /* Beyond the cap a ring still records and is closed at its thread's end; it
     * gets no exit flush. */
    if (n_open_rings < LATREC_MAX_RINGS) open_rings[n_open_rings++] = r;
    pthread_mutex_unlock(&rings_mu);
    return latrec_tls;
}

latrec_t* latrec_tls_open(void) { return latrec_tls_open_as(NULL); }

uint64_t latrec_seq_next(void)
{
    static uint64_t counter;
    return __atomic_add_fetch(&counter, 1, __ATOMIC_RELAXED);
}
