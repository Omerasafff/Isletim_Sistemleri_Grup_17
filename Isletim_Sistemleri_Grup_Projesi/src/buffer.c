#include "buffer.h"
#include "logger.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>

/* Mikrosaniye cinsinden zaman al */
static long long get_time_us(void) {
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (long long)ts.tv_sec * 1000000LL + ts.tv_nsec / 1000;
}

bool buffer_init(buffer_t *buffer, const char *name, int capacity) {
    strncpy(buffer->name, name, MAX_NAME_LEN - 1);
    buffer->name[MAX_NAME_LEN - 1] = '\0';
    buffer->capacity = capacity;
    buffer->data = malloc(capacity * sizeof(int));
    if (!buffer->data) {
        return false;
    }
    buffer->head = 0;
    buffer->tail = 0;
    buffer->count = 0;
    pthread_mutex_init(&buffer->mutex, NULL);
    pthread_cond_init(&buffer->not_full, NULL);
    pthread_cond_init(&buffer->not_empty, NULL);
    return true;
}

void buffer_destroy(buffer_t *buffer) {
    free(buffer->data);
    pthread_mutex_destroy(&buffer->mutex);
    pthread_cond_destroy(&buffer->not_full);
    pthread_cond_destroy(&buffer->not_empty);
    buffer->data = NULL;
    buffer->capacity = 0;
}

bool buffer_is_full(const buffer_t *buffer) {
    return buffer->count == buffer->capacity;
}

bool buffer_is_empty(const buffer_t *buffer) {
    return buffer->count == 0;
}

int buffer_count(const buffer_t *buffer) {
    return buffer->count;
}

int buffer_capacity(const buffer_t *buffer) {
    return buffer->capacity;
}

/* Bekleme grafiği başlat */
void wait_graph_init(wait_graph_t *wg) {
    wg->node_count = 0;
    pthread_mutex_init(&wg->graph_mutex, NULL);
    for (int i = 0; i < MAX_THREADS; i++) {
        wg->nodes[i].thread_id = -1;
        wg->nodes[i].holding_buffer = -1;
        wg->nodes[i].waiting_for_buffer = -1;
        wg->nodes[i].blocked = false;
    }
}

/* Thread'in tuttuğu kilidi ayarla */
void wait_graph_set_holding(wait_graph_t *wg, int thread_idx, int buffer_idx) {
    pthread_mutex_lock(&wg->graph_mutex);
    if (thread_idx >= 0 && thread_idx < MAX_THREADS) {
        wg->nodes[thread_idx].thread_id = thread_idx;
        wg->nodes[thread_idx].holding_buffer = buffer_idx;
        if (thread_idx >= wg->node_count) {
            wg->node_count = thread_idx + 1;
        }
    }
    pthread_mutex_unlock(&wg->graph_mutex);
}

/* Thread'in tuttuğu kilidi temizle */
void wait_graph_clear_holding(wait_graph_t *wg, int thread_idx) {
    pthread_mutex_lock(&wg->graph_mutex);
    if (thread_idx >= 0 && thread_idx < MAX_THREADS) {
        wg->nodes[thread_idx].holding_buffer = -1;
    }
    pthread_mutex_unlock(&wg->graph_mutex);
}

/* Thread'in beklediği kilidi ayarla */
void wait_graph_set_waiting(wait_graph_t *wg, int thread_idx, int waiting_for_buffer) {
    pthread_mutex_lock(&wg->graph_mutex);
    if (thread_idx >= 0 && thread_idx < MAX_THREADS) {
        wg->nodes[thread_idx].thread_id = thread_idx;
        wg->nodes[thread_idx].waiting_for_buffer = waiting_for_buffer;
        wg->nodes[thread_idx].blocked = true;
        if (thread_idx >= wg->node_count) {
            wg->node_count = thread_idx + 1;
        }
    }
    pthread_mutex_unlock(&wg->graph_mutex);
}

/* Thread'in bekleme durumunu temizle */
void wait_graph_clear_waiting(wait_graph_t *wg, int thread_idx) {
    pthread_mutex_lock(&wg->graph_mutex);
    if (thread_idx >= 0 && thread_idx < MAX_THREADS) {
        wg->nodes[thread_idx].waiting_for_buffer = -1;
        wg->nodes[thread_idx].blocked = false;
    }
    pthread_mutex_unlock(&wg->graph_mutex);
}

/* Deadlock tespiti - DFS tabanlı döngüsel bekleme tespiti */
bool wait_graph_detect_deadlock(wait_graph_t *wg, int *deadlock_thread) {
    /* TODO: Final aşamasında DFS tabanlı döngü (cycle) tespit algoritması eklenecek.
     * - Tüm bloke düğümler için visited[] ve rec_stack[] ile DFS çalıştırılacak.
     * - waiting_for_buffer -> holding_buffer eşleşmesi üzerinden döngü bulunursa
     *   *deadlock_thread atanıp true döndürülecek.
     */
    (void)wg;
    (void)deadlock_thread;
    return false;
}

void wait_graph_print(wait_graph_t *wg) {
    /* TODO: Final aşamasında bekleme grafiğinin detaylı çıktısı eklenecek. */
    (void)wg;
}

/* Eleman ekle - üretici */
bool buffer_put(buffer_t *buffer, int value, const char *thread_id, metrics_t *metrics, wait_graph_t *wg, int thread_idx) {
    long long wait_start = get_time_us();

    pthread_mutex_lock(&buffer->mutex);
    log_event(thread_id, "Mutex alindi", buffer->name, 0);

    /* Tampon doluysa bekle */
    while (buffer->count == buffer->capacity) {
        wait_graph_set_waiting(wg, thread_idx, 0);

        /* Metrik güncelle */
        if (metrics) {
            pthread_mutex_lock(&metrics->metrics_mutex);
            metrics->producer_block_count++;
            pthread_mutex_unlock(&metrics->metrics_mutex);
        }

        pthread_cond_wait(&buffer->not_full, &buffer->mutex);

        wait_graph_clear_waiting(wg, thread_idx);
    }

    long long wait_end = get_time_us();
    if (metrics) {
        pthread_mutex_lock(&metrics->metrics_mutex);
        metrics->total_wait_time_producer += (wait_end - wait_start);
        pthread_mutex_unlock(&metrics->metrics_mutex);
    }

    /* Elemanı ekle */
    buffer->data[buffer->tail] = value;
    buffer->tail = (buffer->tail + 1) % buffer->capacity;
    buffer->count++;

    log_event(thread_id, "Üretti", buffer->name, value);

    /* Metrik güncelle */
    if (metrics) {
        pthread_mutex_lock(&metrics->metrics_mutex);
        metrics->total_produced++;
        pthread_mutex_unlock(&metrics->metrics_mutex);
    }

    /* Tüketicileri uyandır */
    pthread_cond_signal(&buffer->not_empty);
    log_event(thread_id, "Mutex birakildi", buffer->name, 0);
    pthread_mutex_unlock(&buffer->mutex);

    return true;
}

/* Eleman çıkar - tüketici */
bool buffer_get(buffer_t *buffer, int *value, const char *thread_id, metrics_t *metrics, wait_graph_t *wg, int thread_idx) {
    long long wait_start = get_time_us();

    pthread_mutex_lock(&buffer->mutex);
    log_event(thread_id, "Mutex alindi", buffer->name, 0);

    /* Tampon boşsa bekle */
    while (buffer->count == 0) {
        wait_graph_set_waiting(wg, thread_idx, 0);

        /* Metrik güncelle */
        if (metrics) {
            pthread_mutex_lock(&metrics->metrics_mutex);
            metrics->consumer_block_count++;
            pthread_mutex_unlock(&metrics->metrics_mutex);
        }

        pthread_cond_wait(&buffer->not_empty, &buffer->mutex);

        wait_graph_clear_waiting(wg, thread_idx);
    }

    long long wait_end = get_time_us();
    if (metrics) {
        pthread_mutex_lock(&metrics->metrics_mutex);
        metrics->total_wait_time_consumer += (wait_end - wait_start);
        pthread_mutex_unlock(&metrics->metrics_mutex);
    }

    /* Elemanı al */
    *value = buffer->data[buffer->head];
    buffer->head = (buffer->head + 1) % buffer->capacity;
    buffer->count--;

    log_event(thread_id, "Tüketti", buffer->name, *value);

    /* Metrik güncelle */
    if (metrics) {
        pthread_mutex_lock(&metrics->metrics_mutex);
        metrics->total_consumed++;
        pthread_mutex_unlock(&metrics->metrics_mutex);
    }

    /* Üreticileri uyandır */
    pthread_cond_signal(&buffer->not_full);
    log_event(thread_id, "Mutex birakildi", buffer->name, 0);
    pthread_mutex_unlock(&buffer->mutex);

    return true;
}
