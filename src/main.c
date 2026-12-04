#define _POSIX_C_SOURCE 200809L
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#include "../src/elloc.h"

/*
 * Usage:
 *   ./bench           timing run (elloc vs malloc, best of REPS)
 *   ./bench verify    correctness run: fills every block with a tag and checks
 *                     it on free, so overlapping chunks / bad frees abort.
 *                     Timings in this mode are meaningless.
 */

#define REPS 3
#define SEED 0xC0FFEEULL

/* ---------- allocator abstraction ---------- */

typedef struct {
    const char *name;
    void *(*alloc)(size_t);
    void (*release)(void *);
} allocator;

static void *elloc_alloc(size_t n) { return elloc(n); }
static void elloc_release(void *p) { efree(p); }
static void *std_alloc(size_t n) { return malloc(n); }
static void std_release(void *p) { free(p); }

static const allocator ALLOCATORS[] = {
    {"elloc", elloc_alloc, elloc_release},
    {"malloc", std_alloc, std_release},
};

/* ---------- helpers ---------- */

static int verify = 0;
static volatile unsigned char sink;
static uint64_t rng_state;

static void die(const char *msg) {
    fprintf(stderr, "bench: %s\n", msg);
    exit(1);
}

static void rng_seed(uint64_t s) { rng_state = s ? s : 0x9E3779B97F4A7C15ULL; }

static uint64_t rng_next(void) {
    uint64_t x = rng_state;
    x ^= x << 13;
    x ^= x >> 7;
    x ^= x << 17;
    return rng_state = x;
}

static size_t rng_range(size_t lo, size_t hi) {
    return lo + (size_t)(rng_next() % (hi - lo + 1));
}

static uint64_t now_ns(void) {
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (uint64_t)ts.tv_sec * 1000000000ULL + (uint64_t)ts.tv_nsec;
}

/* Allocate and touch the block (fully in verify mode, ends only otherwise). */
static void *take(const allocator *a, size_t size, size_t tag) {
    unsigned char *p = a->alloc(size);
    unsigned char t = (unsigned char)tag;
    if (!p) die("allocation returned NULL");
    if (verify) {
        memset(p, t, size);
    } else {
        p[0] = t;
        p[size - 1] = t;
    }
    return p;
}

static void give(const allocator *a, void *ptr, size_t size, size_t tag) {
    unsigned char *p = ptr;
    unsigned char t = (unsigned char)tag;
    if (verify) {
        for (size_t i = 0; i < size; i++)
            if (p[i] != t) die("corruption detected (overlapping chunks or bad free)");
    } else {
        sink = p[0];
    }
    a->release(p);
}

/* ---------- workloads ---------- */

typedef struct {
    size_t count; /* iterations / number of blocks */
    size_t min;   /* min block size */
    size_t max;   /* max block size */
    size_t aux;   /* workload specific (free order, slot count) */
} params;

enum { ORDER_FORWARD, ORDER_REVERSE, ORDER_SHUFFLED };

/* alloc immediately followed by free: best case, tests the hot path */
static void b_fixed(const allocator *a, const params *p) {
    for (size_t i = 0; i < p->count; i++) {
        void *x = take(a, p->min, i);
        give(a, x, p->min, i);
    }
}

static void warm_up_elloc(size_t bytes) {
    void *p = ALLOCATORS[0].alloc(bytes);
    if (!p) die("elloc warm-up failed");
    ALLOCATORS[0].release(p);
}

/* allocate N blocks of random size, then free them all in a given order */
static void b_batch(const allocator *a, const params *p) {
    size_t n = p->count;
    void **ptrs = calloc(n, sizeof *ptrs);
    size_t *sizes = calloc(n, sizeof *sizes);
    size_t *order = malloc(n * sizeof *order);
    if (!ptrs || !sizes || !order) die("bench setup out of memory");

    rng_seed(SEED);
    for (size_t i = 0; i < n; i++) {
        sizes[i] = rng_range(p->min, p->max);
        ptrs[i] = take(a, sizes[i], i);
        order[i] = i;
    }

    if (p->aux == ORDER_REVERSE) {
        for (size_t i = 0; i < n; i++) order[i] = n - 1 - i;
    } else if (p->aux == ORDER_SHUFFLED) {
        for (size_t i = n - 1; i > 0; i--) {
            size_t j = rng_next() % (i + 1);
            size_t tmp = order[i];
            order[i] = order[j];
            order[j] = tmp;
        }
    }

    for (size_t i = 0; i < n; i++) {
        size_t j = order[i];
        give(a, ptrs[j], sizes[j], j);
    }

    free(ptrs);
    free(sizes);
    free(order);
}

/* steady-state churn: random slot is freed if full, allocated if empty */
typedef struct {
    void *ptr;
    size_t size;
} slot;

static void b_churn(const allocator *a, const params *p) {
    size_t nslots = p->aux;
    slot *slots = calloc(nslots, sizeof *slots);
    if (!slots) die("bench setup out of memory");

    rng_seed(SEED);
    for (size_t op = 0; op < p->count; op++) {
        size_t i = rng_next() % nslots;
        if (slots[i].ptr) {
            give(a, slots[i].ptr, slots[i].size, i);
            slots[i].ptr = NULL;
        } else {
            slots[i].size = rng_range(p->min, p->max);
            slots[i].ptr = take(a, slots[i].size, i);
        }
    }

    for (size_t i = 0; i < nslots; i++)
        if (slots[i].ptr) give(a, slots[i].ptr, slots[i].size, i);
    free(slots);
}

/* free every other block, then refill the holes: tests best-fit reuse */
static void b_fragment(const allocator *a, const params *p) {
    size_t n = p->count, size = p->min;
    void **ptrs = calloc(n, sizeof *ptrs);
    if (!ptrs) die("bench setup out of memory");

    for (size_t i = 0; i < n; i++) ptrs[i] = take(a, size, i);
    for (size_t i = 0; i < n; i += 2) {
        give(a, ptrs[i], size, i);
        ptrs[i] = NULL;
    }
    for (size_t i = 0; i < n; i += 2) ptrs[i] = take(a, size, i);
    for (size_t i = 0; i < n; i++) give(a, ptrs[i], size, i);

    free(ptrs);
}

/* free everything, then ask for blocks twice the size: tests coalescing */
static void b_coalesce(const allocator *a, const params *p) {
    size_t n = p->count, size = p->min;
    void **ptrs = calloc(n, sizeof *ptrs);
    if (!ptrs) die("bench setup out of memory");

    for (size_t i = 0; i < n; i++) ptrs[i] = take(a, size, i);
    for (size_t i = 0; i < n; i++) give(a, ptrs[i], size, i);

    size_t half = n / 2;
    for (size_t i = 0; i < half; i++) ptrs[i] = take(a, size * 2, i);
    for (size_t i = 0; i < half; i++) give(a, ptrs[i], size * 2, i);

    free(ptrs);
}

/* ---------- runner ---------- */

typedef struct {
    const char *name;
    void (*fn)(const allocator *, const params *);
    params p;
    size_t ops; /* alloc+free pairs (churn: single operations), for ns/op */
} bench;

static const bench BENCHES[] = {
    {"fixed 16B alloc+free",        b_fixed,     {1000000, 16, 16, 0},                  1000000},
    {"fixed 1KB alloc+free",        b_fixed,     {1000000, 1024, 1024, 0},              1000000},
    {"fixed 64KB alloc+free",       b_fixed,     {200000, 65536, 65536, 0},             200000},
    {"batch 100k 16-256B, fifo",    b_batch,     {100000, 16, 256, ORDER_FORWARD},      100000},
    {"batch 100k 16-256B, lifo",    b_batch,     {100000, 16, 256, ORDER_REVERSE},      100000},
    {"batch 100k 16-256B, random",  b_batch,     {100000, 16, 256, ORDER_SHUFFLED},     100000},
    {"batch 20k 64-4KB, random",    b_batch,     {20000, 64, 4096, ORDER_SHUFFLED},     20000},
    {"churn 1k slots, 16-512B",     b_churn,     {1000000, 16, 512, 1000},              1000000},
    {"churn 10k slots, 16-4KB",     b_churn,     {1000000, 16, 4096, 10000},            1000000},
    {"fragment 100k x 64B",         b_fragment,  {100000, 64, 64, 0},                   150000},
    {"coalesce 100k x 64B -> 128B", b_coalesce,  {100000, 64, 64, 0},                   150000},
};

static double run_best(const allocator *a, const bench *b) {
    uint64_t best = UINT64_MAX;
    int reps = verify ? 1 : REPS;
    for (int r = 0; r < reps; r++) {
        uint64_t t0 = now_ns();
        b->fn(a, &b->p);
        uint64_t dt = now_ns() - t0;
        if (dt < best) best = dt;
    }
    return (double)best / (double)b->ops;
}

int main(int argc, char **argv) {
    warm_up_elloc(128u << 20);
    if (argc > 1 && strcmp(argv[1], "verify") == 0) {
        verify = 1;
        printf("verify mode: checking block integrity, timings are not meaningful\n\n");
    }

    size_t nalloc = sizeof ALLOCATORS / sizeof ALLOCATORS[0];
    size_t nbench = sizeof BENCHES / sizeof BENCHES[0];

    printf("%-30s", "benchmark (ns per op)");
    for (size_t i = 0; i < nalloc; i++) printf("%12s", ALLOCATORS[i].name);
    printf("%12s\n", "elloc/malloc");

    for (size_t b = 0; b < nbench; b++) {
        double res[sizeof ALLOCATORS / sizeof ALLOCATORS[0]];
        printf("%-30s", BENCHES[b].name);
        fflush(stdout);
        for (size_t i = 0; i < nalloc; i++) {
            res[i] = run_best(&ALLOCATORS[i], &BENCHES[b]);
            printf("%12.1f", res[i]);
            fflush(stdout);
        }
        printf("%11.2fx\n", res[0] / res[1]);
    }

    return 0;
}