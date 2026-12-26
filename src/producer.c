#define _POSIX_C_SOURCE 200809L

#include "thread.h"
#include "buffer.h"
#include "common/utils.h"
#include <stdio.h>
#include <stdlib.h>
#include <time.h>

/*
 * Üretici İş Parçacığı Modülü
 *
 * Belirli aralıklarla (interval_ms) tamsayılar üretir ve bunları
 * yapılandırmada tanımlı paylaşılan sınırlı tampona ekler.
 */

void *producer_thread(void *arg) {
    thread_args_t *args = (thread_args_t *)arg;
    thread_config_t *tconfig = &args->config->threads[args->thread_index];
    int buffer_idx = config_find_buffer_index(args->config, tconfig->produce_buffer);

    if (buffer_idx < 0) {
        fprintf(stderr, "Hata: Üretici %s için '%s' tamponu bulunamadı\n",
                tconfig->id, tconfig->produce_buffer);
        return NULL;
    }

    buffer_t *buffer = &args->config->buffers[buffer_idx];
    unsigned int rand_seed = (unsigned int)time(NULL) ^ (unsigned int)(args->thread_index * 2654435761U);
    int produced_count = 0;

    printf("[INFO] Üretici %s başlatıldı -> %s (aralık: %d ms)\n",
           tconfig->id, tconfig->produce_buffer, tconfig->interval_ms);

    while (*args->running) {
        /* İş parçacığı güvenli (thread-safe) rastgele tamsayı üretimi (1-100) */
        int value = (int)(rand_r(&rand_seed) % 100) + 1;

        if (!buffer_put(buffer, value, tconfig->id, args->metrics,
                        args->wait_graph, args->thread_index, args->running)) {
            break;
        }

        produced_count++;

        /* Üretim aralığı kadar bekle */
        sleep_ms(tconfig->interval_ms, args->running);
    }

    printf("[INFO] Üretici %s sonlandı (toplam üretilen: %d)\n", tconfig->id, produced_count);
    return NULL;
}
