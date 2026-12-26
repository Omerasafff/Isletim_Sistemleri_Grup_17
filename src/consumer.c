#define _POSIX_C_SOURCE 200809L

#include "thread.h"
#include "buffer.h"
#include "common/utils.h"
#include <stdio.h>
#include <stdlib.h>
#include <time.h>

/*
 * Tüketici ve Tüketici-Üretici İş Parçacığı Modülü
 *
 * - consumer_thread: Paylaşılan tampondan veri alır ve hesaplama süresini
 *   simüle etmek için belirtilen süre (interval_ms) boyunca uyur.
 * - producer_consumer_thread: Kaynak tampondan veri alır, işler ve hedef
 *   tampona yazar. deadlock_mode etkinken zıt sıralı çift kilit kullanarak
 *   Deney 3 kilitlenme senaryosunu gerçekleştirir.
 */

void *consumer_thread(void *arg) {
    thread_args_t *args = (thread_args_t *)arg;
    thread_config_t *tconfig = &args->config->threads[args->thread_index];
    int buffer_idx = config_find_buffer_index(args->config, tconfig->consume_buffer);

    if (buffer_idx < 0) {
        fprintf(stderr, "Hata: Tüketici %s için '%s' tamponu bulunamadı\n",
                tconfig->id, tconfig->consume_buffer);
        return NULL;
    }

    buffer_t *buffer = &args->config->buffers[buffer_idx];
    int consumed_count = 0;

    printf("[INFO] Tüketici %s başlatıldı <- %s (süre: %d ms)\n",
           tconfig->id, tconfig->consume_buffer, tconfig->interval_ms);

    while (*args->running) {
        int value = 0;
        if (!buffer_get(buffer, &value, tconfig->id, args->metrics,
                        args->wait_graph, args->thread_index, args->running)) {
            break;
        }

        consumed_count++;

        /* Hesaplama süresini simüle et */
        sleep_ms(tconfig->interval_ms, args->running);
    }

    printf("[INFO] Tüketici %s sonlandı (toplam tüketilen: %d)\n", tconfig->id, consumed_count);
    return NULL;
}

void *producer_consumer_thread(void *arg) {
    thread_args_t *args = (thread_args_t *)arg;
    thread_config_t *tconfig = &args->config->threads[args->thread_index];

    int consume_idx = config_find_buffer_index(args->config, tconfig->consume_buffer);
    int produce_idx = config_find_buffer_index(args->config, tconfig->produce_buffer);

    if (consume_idx < 0 || produce_idx < 0) {
        fprintf(stderr, "Hata: Tüketici-Üretici %s için tamponlar bulunamadı (%s -> %s)\n",
                tconfig->id, tconfig->consume_buffer, tconfig->produce_buffer);
        return NULL;
    }

    buffer_t *consume_buf = &args->config->buffers[consume_idx];
    buffer_t *produce_buf = &args->config->buffers[produce_idx];
    unsigned int rand_seed = (unsigned int)time(NULL) ^ (unsigned int)(args->thread_index * 1103515245U);

    int consumed_count = 0;
    int produced_count = 0;

    printf("[INFO] Tüketici-Üretici %s başlatıldı <- %s -> %s (süre: %d ms)\n",
           tconfig->id, consume_buf->name, produce_buf->name, tconfig->interval_ms);

    while (*args->running) {
        if (args->config->deadlock_mode) {
            /* Deney 3: Zıt sıralı çift kilit ile yapay kilitlenme senaryosu */
            int cval = 0, pval = 0;
            if (buffer_transfer_deadlock_prone(consume_buf, produce_buf, &cval, &pval,
                                               tconfig->id, args->metrics,
                                               args->wait_graph, args->thread_index,
                                               args->running)) {
                consumed_count++;
                produced_count++;
                sleep_ms(tconfig->interval_ms, args->running);
            } else {
                /* Kurtarma sonrası kısa rastgele bekleme */
                int backoff = (int)(rand_r(&rand_seed) % 20) + 5;
                sleep_ms(backoff, args->running);
            }
        } else {
            /* Normal mod: Önce kaynak tampondan tüket, işle, sonra hedef tampona üret */
            int value = 0;
            if (!buffer_get(consume_buf, &value, tconfig->id, args->metrics,
                            args->wait_graph, args->thread_index, args->running)) {
                break;
            }
            consumed_count++;

            /* Tüketilen veriyi işleme simülasyonu */
            int new_value = value * 2;
            sleep_ms(tconfig->interval_ms, args->running);

            if (!(*args->running)) {
                break;
            }

            if (!buffer_put(produce_buf, new_value, tconfig->id, args->metrics,
                            args->wait_graph, args->thread_index, args->running)) {
                break;
            }
            produced_count++;
        }
    }

    printf("[INFO] Tüketici-Üretici %s sonlandı (tüketilen: %d, üretilen: %d)\n",
           tconfig->id, consumed_count, produced_count);
    return NULL;
}
