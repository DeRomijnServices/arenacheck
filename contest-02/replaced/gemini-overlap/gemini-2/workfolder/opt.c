#include <stdio.h>
#include <stdlib.h>
#include <stdint.h>
#include <string.h>
#include <math.h>
#include <pthread.h>

// Link or include sim.c directly for maximum speed and inlining!
#include "sim.c"

typedef struct {
    int n_blocks;
    const BlockSpec *blocks;
    const Siege *pool;
    int start_idx;
    int end_idx;
    long partial_sum;
} WorkerArg;

static void *eval_worker(void *arg) {
    WorkerArg *w = (WorkerArg *)arg;
    int init_cost = 0;
    for (int i = 0; i < w->n_blocks; i++) init_cost += COST[w->blocks[i].type];
    long sum = 0;
    for (int i = w->start_idx; i < w->end_idx; i++) {
        sum += run_single_siege(w->n_blocks, w->blocks, init_cost, &w->pool[i]);
    }
    w->partial_sum = sum;
    return NULL;
}

double evaluate_fort_mt(int n_blocks, const BlockSpec *blocks, const Siege *pool, int n_sieges, int n_threads) {
    int init_cost = 0;
    int err = validate_fort(n_blocks, blocks, &init_cost);
    if (err != 0) return -1.0 * err;

    if (n_threads <= 1 || n_sieges < 50) {
        return evaluate_fort(n_blocks, blocks, pool, n_sieges, NULL);
    }
    if (n_threads > 10) n_threads = 10;
    pthread_t tids[10];
    WorkerArg args[10];
    int chunk = n_sieges / n_threads;
    for (int t = 0; t < n_threads; t++) {
        args[t].n_blocks = n_blocks;
        args[t].blocks = blocks;
        args[t].pool = pool;
        args[t].start_idx = t * chunk;
        args[t].end_idx = (t == n_threads - 1) ? n_sieges : (t + 1) * chunk;
        args[t].partial_sum = 0;
        pthread_create(&tids[t], NULL, eval_worker, &args[t]);
    }
    long total = 0;
    for (int t = 0; t < n_threads; t++) {
        pthread_join(tids[t], NULL);
        total += args[t].partial_sum;
    }
    return (double)total / (double)n_sieges;
}
