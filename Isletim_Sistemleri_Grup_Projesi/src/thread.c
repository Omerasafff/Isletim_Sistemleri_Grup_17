#include "thread.h"
#include "buffer.h"
#include "logger.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <time.h>

/* Rastgele sayı üret (1-100 arası) */
static int generate_value(void) {
    return (rand() % 100) + 1;
}

/* Milisaniye cinsinden uyku */
static void sleep_ms(int ms) {
    struct timespec ts;
    ts.tv_sec = ms / 1000;
    ts.tv_nsec = (ms % 1000) * 1000000L;
    nanosleep(&ts, NULL);
}

/* Tampon indeksini bul */
static int find_buffer_index(config_t *config, const char *name) {
    return config_find_buffer_index(config, name);
}

/* Üretici iş parçacığı */
void *producer_thread(void *arg) {
    thread_args_t *args = (thread_args_t *)arg;
    thread_config_t *tconfig = &args->config->threads[args->thread_index];
    int buffer_idx = find_buffer_index(args->config, tconfig->produce_buffer);

    if (buffer_idx < 0) {
        fprintf(stderr, "Hata: %s tamponu bulunamadı (%s)\n", tconfig->produce_buffer, tconfig->id);
        return NULL;
    }

    buffer_t *buffer = &args->config->buffers[buffer_idx];
    int produced_count = 0;

    printf("[INFO] Üretici %s başladı -> %s (aralık: %d ms)\n",
           tconfig->id, tconfig->produce_buffer, tconfig->interval_ms);

    while (*args->running) {
        int value = generate_value();

        if (!buffer_put(buffer, value, tconfig->id, args->metrics, args->wait_graph, args->thread_index)) {
            break;
        }

        produced_count++;

        /* Belirtilen aralıkta bekle */
        sleep_ms(tconfig->interval_ms);
    }

    printf("[INFO] Üretici %s sonlandı (üretilen: %d)\n", tconfig->id, produced_count);
    return NULL;
}

/* Tüketici iş parçacığı */
void *consumer_thread(void *arg) {
    thread_args_t *args = (thread_args_t *)arg;
    thread_config_t *tconfig = &args->config->threads[args->thread_index];
    int buffer_idx = find_buffer_index(args->config, tconfig->consume_buffer);

    if (buffer_idx < 0) {
        fprintf(stderr, "Hata: %s tamponu bulunamadı (%s)\n", tconfig->consume_buffer, tconfig->id);
        return NULL;
    }

    buffer_t *buffer = &args->config->buffers[buffer_idx];
    int consumed_count = 0;

    printf("[INFO] Tüketici %s başladı <- %s (aralık: %d ms)\n",
           tconfig->id, tconfig->consume_buffer, tconfig->interval_ms);

    while (*args->running) {
        int value;
        if (!buffer_get(buffer, &value, tconfig->id, args->metrics, args->wait_graph, args->thread_index)) {
            break;
        }

        consumed_count++;

        /* İşlem süresi simülasyonu */
        if (tconfig->process_time_ms > 0) {
            sleep_ms(tconfig->process_time_ms);
        } else {
            sleep_ms(tconfig->interval_ms);
        }
    }

    printf("[INFO] Tüketici %s sonlandı (tüketilen: %d)\n", tconfig->id, consumed_count);
    return NULL;
}

/* Üretici-Tüketici iş parçacığı (hem tüketir hem üretir) */
void *producer_consumer_thread(void *arg) {
    thread_args_t *args = (thread_args_t *)arg;
    thread_config_t *tconfig = &args->config->threads[args->thread_index];

    int consume_idx = find_buffer_index(args->config, tconfig->consume_buffer);
    int produce_idx = -1;

    /* Hangi tampona üreteceğini belirle */
    if (strlen(tconfig->produce_buffer2) > 0) {
        produce_idx = find_buffer_index(args->config, tconfig->produce_buffer2);
    } else if (strlen(tconfig->produce_buffer) > 0) {
        produce_idx = find_buffer_index(args->config, tconfig->produce_buffer);
    }

    if (consume_idx < 0 || produce_idx < 0) {
        fprintf(stderr, "Hata: Tamponlar bulunamadı (%s)\n", tconfig->id);
        return NULL;
    }

    buffer_t *consume_buffer = &args->config->buffers[consume_idx];
    buffer_t *produce_buffer = &args->config->buffers[produce_idx];

    int consumed_count = 0;
    int produced_count = 0;

    printf("[INFO] Üretici-Tüketici %s başladı <- %s -> %s (aralık: %d ms)\n",
           tconfig->id, tconfig->consume_buffer, produce_buffer->name, tconfig->interval_ms);

    while (*args->running) {
        /* Normal mod: önce tüket, sonra üret */
        int value;
        if (!buffer_get(consume_buffer, &value, tconfig->id, args->metrics, args->wait_graph, args->thread_index)) {
            break;
        }
        consumed_count++;

        /* İşle ve yeni değer üret */
        int new_value = value * 2; /* Basit işlem: 2 ile çarp */

        if (!buffer_put(produce_buffer, new_value, tconfig->id, args->metrics, args->wait_graph, args->thread_index)) {
            break;
        }
        produced_count++;

        /* Belirtilen aralıkta bekle */
        sleep_ms(tconfig->interval_ms);
    }

    printf("[INFO] Üretici-Tüketici %s sonlandı (tüketilen: %d, üretilen: %d)\n",
           tconfig->id, consumed_count, produced_count);
    return NULL;
}

/* Deadlock dedektör iş parçacığı */
void *deadlock_detector_thread(void *arg) {
    thread_args_t *args = (thread_args_t *)arg;
    int check_interval_ms = 100; /* 100ms'de bir kontrol et */

    printf("[INFO] Deadlock dedektörü (taslak mod) başladı\n");

    while (*args->running) {
        sleep_ms(check_interval_ms);

        /* TODO: wait_graph_detect_deadlock() implementasyonu tamamlandığında
         * burada periyodik kilitlenme kontrolü, metrik güncelleme ve
         * wait_graph_print() çıktısı aktif edilecektir.
         */
    }

    printf("[INFO] Deadlock dedektörü sonlandı\n");
    return NULL;
}
