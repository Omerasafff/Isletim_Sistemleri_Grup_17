#ifndef THREAD_H
#define THREAD_H

#include "config.h"

/* İş parçacığı argümanları */
typedef struct {
    config_t *config;
    metrics_t *metrics;
    wait_graph_t *wait_graph;
    int thread_index;
    volatile bool *running;
} thread_args_t;

/* İş parçacığı fonksiyonları */
void *producer_thread(void *arg);
void *consumer_thread(void *arg);
void *producer_consumer_thread(void *arg);

/* Deadlock dedektör iş parçacığı */
void *deadlock_detector_thread(void *arg);

#endif /* THREAD_H */