#ifndef THREAD_H
#define THREAD_H

#include "config.h"
#include "deadlock.h"
#include <signal.h>

/*
 * İş Parçacığı Argüman ve Giriş Noktası Tanımları
 *
 * Üretici (producer.c), tüketici/üretici-tüketici (consumer.c) ve
 * kilitlenme dedektörü (deadlock.c) iş parçacıklarının ortak arayüzü.
 */

typedef struct {
    config_t *config;
    metrics_t *metrics;
    wait_graph_t *wait_graph;
    int thread_index;
    volatile sig_atomic_t *running;
} thread_args_t;

/* Üretici iş parçacığı (src/producer.c) */
void *producer_thread(void *arg);

/* Saf tüketici ve tüketici-üretici iş parçacıkları (src/consumer.c) */
void *consumer_thread(void *arg);
void *producer_consumer_thread(void *arg);

#endif /* THREAD_H */
