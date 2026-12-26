#define _POSIX_C_SOURCE 200809L

#include "buffer.h"
#include "common/utils.h"
#include <errno.h>
#include <stdio.h>
#include <time.h>

/* Mutlak zaman aşımı (ms ileri) hesaplar (pthread_cond_timedwait / mutex_timedlock için) */
static struct timespec make_abs_timeout_ms(int timeout_ms) {
    struct timespec ts;
    clock_gettime(CLOCK_REALTIME, &ts);
    ts.tv_sec += timeout_ms / 1000;
    ts.tv_nsec += (long)(timeout_ms % 1000) * 1000000L;
    if (ts.tv_nsec >= 1000000000L) {
        ts.tv_sec += 1;
        ts.tv_nsec -= 1000000000L;
    }
    return ts;
}

bool buffer_is_full(const buffer_t *buffer) {
    return buffer->count >= buffer->capacity;
}

bool buffer_is_empty(const buffer_t *buffer) {
    return buffer->count <= 0;
}

int buffer_count(const buffer_t *buffer) {
    return buffer->count;
}

int buffer_capacity(const buffer_t *buffer) {
    return buffer->capacity;
}

bool buffer_put(buffer_t *buffer, int value, const char *thread_id,
                metrics_t *metrics, wait_graph_t *wg, int thread_idx,
                volatile sig_atomic_t *running) {
    long long op_start = get_time_us();

    /* Kilit beklenirken bekleme grafiğini güncelle */
    wait_graph_set_waiting(wg, thread_idx, buffer->id);
    pthread_mutex_lock(&buffer->mutex);
    wait_graph_clear_waiting(wg, thread_idx);
    wait_graph_set_holding(wg, thread_idx, buffer->id);

    log_event(thread_id, "kilidini aldı", buffer->name, 0, false);

    /* Tampon doluysa yer açılana kadar koşul değişkeninde bekle */
    bool was_blocked = false;
    long long block_start = 0;

    while (buffer_is_full(buffer)) {
        if (running && !(*running)) {
            wait_graph_end_block(wg, thread_idx);
            wait_graph_clear_holding(wg, thread_idx);
            log_event(thread_id, "kilidini bıraktı", buffer->name, 0, false);
            pthread_mutex_unlock(&buffer->mutex);
            return false;
        }

        if (!was_blocked) {
            was_blocked = true;
            block_start = get_time_us();
            if (metrics) {
                pthread_mutex_lock(&metrics->metrics_mutex);
                metrics->producer_block_count++;
                pthread_mutex_unlock(&metrics->metrics_mutex);
            }
            /* Uzun süreli bloke izleme için bloke döneminin başlangıcını kaydet */
            wait_graph_begin_block(wg, thread_idx, buffer->id);
        }

        /* Bekleme sırasında mutex serbest bırakılacağından grafik güncellenir */
        wait_graph_clear_holding(wg, thread_idx);
        wait_graph_set_waiting(wg, thread_idx, buffer->id);

        struct timespec ts = make_abs_timeout_ms(100);
        pthread_cond_timedwait(&buffer->not_full, &buffer->mutex, &ts);

        wait_graph_clear_waiting(wg, thread_idx);
        wait_graph_set_holding(wg, thread_idx, buffer->id);
    }

    /* Bloke dönemi (varsa) sona erdi */
    if (was_blocked) {
        wait_graph_end_block(wg, thread_idx);
    }

    long long op_end = get_time_us();
    long long wait_us = op_end - op_start;
    long long block_us = was_blocked ? (op_end - block_start) : 0;

    /* Veriyi döngüsel tampona yaz */
    buffer->data[buffer->tail] = value;
    buffer->tail = (buffer->tail + 1) % buffer->capacity;
    buffer->count++;

    log_event(thread_id, "öğe üretti", buffer->name, value, true);

    /* Performans metriklerini güncelle */
    if (metrics) {
        pthread_mutex_lock(&metrics->metrics_mutex);
        metrics->total_produced++;
        metrics->producer_ops++;
        metrics->total_wait_time_producer += wait_us;
        metrics->total_block_time_producer += block_us;
        pthread_mutex_unlock(&metrics->metrics_mutex);
    }

    /* Bekleyen tüketicilerden birini uyandır ve kilidi bırak */
    pthread_cond_signal(&buffer->not_empty);
    wait_graph_clear_holding(wg, thread_idx);
    log_event(thread_id, "kilidini bıraktı", buffer->name, 0, false);
    pthread_mutex_unlock(&buffer->mutex);

    return true;
}

bool buffer_get(buffer_t *buffer, int *value, const char *thread_id,
                metrics_t *metrics, wait_graph_t *wg, int thread_idx,
                volatile sig_atomic_t *running) {
    long long op_start = get_time_us();

    /* Kilit beklenirken bekleme grafiğini güncelle */
    wait_graph_set_waiting(wg, thread_idx, buffer->id);
    pthread_mutex_lock(&buffer->mutex);
    wait_graph_clear_waiting(wg, thread_idx);
    wait_graph_set_holding(wg, thread_idx, buffer->id);

    log_event(thread_id, "kilidini aldı", buffer->name, 0, false);

    /* Tampon boşsa veri gelene kadar koşul değişkeninde bekle */
    bool was_blocked = false;
    long long block_start = 0;

    while (buffer_is_empty(buffer)) {
        if (running && !(*running)) {
            wait_graph_end_block(wg, thread_idx);
            wait_graph_clear_holding(wg, thread_idx);
            log_event(thread_id, "kilidini bıraktı", buffer->name, 0, false);
            pthread_mutex_unlock(&buffer->mutex);
            return false;
        }

        if (!was_blocked) {
            was_blocked = true;
            block_start = get_time_us();
            if (metrics) {
                pthread_mutex_lock(&metrics->metrics_mutex);
                metrics->consumer_block_count++;
                pthread_mutex_unlock(&metrics->metrics_mutex);
            }
            /* Uzun süreli bloke izleme için bloke döneminin başlangıcını kaydet */
            wait_graph_begin_block(wg, thread_idx, buffer->id);
        }

        wait_graph_clear_holding(wg, thread_idx);
        wait_graph_set_waiting(wg, thread_idx, buffer->id);

        struct timespec ts = make_abs_timeout_ms(100);
        pthread_cond_timedwait(&buffer->not_empty, &buffer->mutex, &ts);

        wait_graph_clear_waiting(wg, thread_idx);
        wait_graph_set_holding(wg, thread_idx, buffer->id);
    }

    /* Bloke dönemi (varsa) sona erdi */
    if (was_blocked) {
        wait_graph_end_block(wg, thread_idx);
    }

    long long op_end = get_time_us();
    long long wait_us = op_end - op_start;
    long long block_us = was_blocked ? (op_end - block_start) : 0;

    /* Veriyi döngüsel tampondan oku ve sil */
    *value = buffer->data[buffer->head];
    buffer->head = (buffer->head + 1) % buffer->capacity;
    buffer->count--;

    log_event(thread_id, "öğe tüketti", buffer->name, *value, true);

    /* Performans metriklerini güncelle */
    if (metrics) {
        pthread_mutex_lock(&metrics->metrics_mutex);
        metrics->total_consumed++;
        metrics->consumer_ops++;
        metrics->total_wait_time_consumer += wait_us;
        metrics->total_block_time_consumer += block_us;
        pthread_mutex_unlock(&metrics->metrics_mutex);
    }

    /* Bekleyen üreticilerden birini uyandır ve kilidi bırak */
    pthread_cond_signal(&buffer->not_full);
    wait_graph_clear_holding(wg, thread_idx);
    log_event(thread_id, "kilidini bıraktı", buffer->name, 0, false);
    pthread_mutex_unlock(&buffer->mutex);

    return true;
}

bool buffer_transfer_deadlock_prone(buffer_t *consume_buf, buffer_t *produce_buf,
                                    int *consumed_val, int *produced_val,
                                    const char *thread_id, metrics_t *metrics,
                                    wait_graph_t *wg, int thread_idx,
                                    volatile sig_atomic_t *running) {
    long long op_start = get_time_us();

    /* 1. Kaynak tampon kilidini al (örn. C1/C2 için A, C3/C4 için B) */
    wait_graph_set_waiting(wg, thread_idx, consume_buf->id);
    struct timespec ts1 = make_abs_timeout_ms(150);
    if (pthread_mutex_timedlock(&consume_buf->mutex, &ts1) != 0) {
        wait_graph_clear_waiting(wg, thread_idx);
        return false;
    }
    wait_graph_clear_waiting(wg, thread_idx);
    wait_graph_set_holding(wg, thread_idx, consume_buf->id);
    log_event(thread_id, "kilidini aldı", consume_buf->name, 0, false);

    /* Zıt sıradaki iş parçacığının diğer kilidi alması için kısa işlem penceresi */
    sleep_ms(8, running);
    if (running && !(*running)) {
        wait_graph_clear_holding(wg, thread_idx);
        log_event(thread_id, "kilidini bıraktı", consume_buf->name, 0, false);
        pthread_mutex_unlock(&consume_buf->mutex);
        return false;
    }

    /* 2. İlk kilidi tutarken ikinci tampon kilidini iste (Döngüsel bekleme noktası!) */
    long long block_start = get_time_us();
    wait_graph_set_waiting(wg, thread_idx, produce_buf->id);
    struct timespec ts2 = make_abs_timeout_ms(200);
    int lock_res = pthread_mutex_timedlock(&produce_buf->mutex, &ts2);
    if (lock_res != 0) {
        /* Zaman aşımı: Deadlock dedektörünün tespitinden sonra kilitlenme kurtarma */
        long long block_us = get_time_us() - block_start;
        if (metrics) {
            pthread_mutex_lock(&metrics->metrics_mutex);
            metrics->consumer_block_count++;
            metrics->total_block_time_consumer += block_us;
            pthread_mutex_unlock(&metrics->metrics_mutex);
        }
        wait_graph_clear_waiting(wg, thread_idx);
        wait_graph_clear_holding(wg, thread_idx);
        log_event(thread_id, "kilidini bıraktı (kilitlenme kurtarma)", consume_buf->name, 0, false);
        pthread_mutex_unlock(&consume_buf->mutex);
        return false;
    }

    wait_graph_clear_waiting(wg, thread_idx);
    log_event(thread_id, "kilidini aldı", produce_buf->name, 0, false);

    bool transferred = false;
    if (!buffer_is_empty(consume_buf) && !buffer_is_full(produce_buf)) {
        int val = consume_buf->data[consume_buf->head];
        consume_buf->head = (consume_buf->head + 1) % consume_buf->capacity;
        consume_buf->count--;

        int new_val = val * 2;
        produce_buf->data[produce_buf->tail] = new_val;
        produce_buf->tail = (produce_buf->tail + 1) % produce_buf->capacity;
        produce_buf->count++;

        *consumed_val = val;
        *produced_val = new_val;
        transferred = true;

        long long op_us = get_time_us() - op_start;
        log_event(thread_id, "öğe tüketti", consume_buf->name, val, true);
        log_event(thread_id, "öğe üretti", produce_buf->name, new_val, true);

        if (metrics) {
            pthread_mutex_lock(&metrics->metrics_mutex);
            metrics->total_consumed++;
            metrics->total_produced++;
            metrics->consumer_ops++;
            metrics->producer_ops++;
            metrics->total_wait_time_consumer += op_us;
            metrics->total_wait_time_producer += op_us;
            pthread_mutex_unlock(&metrics->metrics_mutex);
        }

        pthread_cond_signal(&consume_buf->not_full);
        pthread_cond_signal(&produce_buf->not_empty);
    }

    /* Her iki kilidi de ters sırada serbest bırak */
    log_event(thread_id, "kilidini bıraktı", produce_buf->name, 0, false);
    pthread_mutex_unlock(&produce_buf->mutex);

    wait_graph_clear_holding(wg, thread_idx);
    log_event(thread_id, "kilidini bıraktı", consume_buf->name, 0, false);
    pthread_mutex_unlock(&consume_buf->mutex);

    return transferred;
}

void buffer_broadcast_all(config_t *config) {
    if (!config) {
        return;
    }
    for (int i = 0; i < config->buffer_count; i++) {
        pthread_mutex_lock(&config->buffers[i].mutex);
        pthread_cond_broadcast(&config->buffers[i].not_full);
        pthread_cond_broadcast(&config->buffers[i].not_empty);
        pthread_mutex_unlock(&config->buffers[i].mutex);
    }
}
