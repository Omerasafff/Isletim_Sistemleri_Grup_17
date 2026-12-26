#define _POSIX_C_SOURCE 200809L

#include "config.h"
#include "common/utils.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ctype.h>

/* Tampon tanım satırını ayrıştırır: örn. A[22] */
static bool parse_buffer_line(config_t *config, const char *line) {
    char name[MAX_NAME_LEN];
    int capacity = 0;

    if (sscanf(line, "%31[^[][%d]", name, &capacity) != 2) {
        fprintf(stderr, "Uyarı: Geçersiz tampon tanımı atlandı: '%s'\n", line);
        return false;
    }

    trim_str(name);
    if (name[0] == '\0' || capacity <= 0) {
        fprintf(stderr, "Hata: Tampon adı boş veya kapasite geçersiz (%d): '%s'\n", capacity, line);
        return false;
    }

    if (config->buffer_count >= MAX_BUFFERS) {
        fprintf(stderr, "Hata: Maksimum tampon sayısına (%d) ulaşıldı\n", MAX_BUFFERS);
        return false;
    }

    if (config_find_buffer_index(config, name) >= 0) {
        fprintf(stderr, "Uyarı: '%s' tamponu zaten tanımlı, tekrar atlandı\n", name);
        return false;
    }

    buffer_t *buf = &config->buffers[config->buffer_count];
    buf->id = config->buffer_count;
    snprintf(buf->name, sizeof(buf->name), "%s", name);
    buf->capacity = capacity;
    buf->data = (int *)malloc((size_t)capacity * sizeof(int));
    if (!buf->data) {
        fprintf(stderr, "Hata: %s tamponu için bellek ayrılamadı\n", name);
        return false;
    }
    buf->head = 0;
    buf->tail = 0;
    buf->count = 0;
    pthread_mutex_init(&buf->mutex, NULL);
    pthread_cond_init(&buf->not_full, NULL);
    pthread_cond_init(&buf->not_empty, NULL);

    config->buffer_count++;
    return true;
}

/* Çalışma süresi satırını ayrıştırır: örn. t:60 */
static bool parse_duration_line(config_t *config, const char *line) {
    int duration = 0;
    if (sscanf(line, "t:%d", &duration) == 1 && duration > 0) {
        config->duration_sec = duration;
        return true;
    }
    fprintf(stderr, "Uyarı: Geçersiz süre tanımı: '%s'\n", line);
    return false;
}

/* İsteğe bağlı deadlock modu satırını ayrıştırır: örn. deadlock:1 */
static bool parse_deadlock_mode_line(config_t *config, const char *line) {
    int mode = 0;
    if (sscanf(line, "deadlock:%d", &mode) == 1) {
        config->deadlock_mode = (mode != 0);
        return true;
    }
    return false;
}

/*
 * İş parçacığı bağlantı satırını ayrıştırır:
 *   - 3 parçalı (ÖNCE kontrol edilir!): B>C3>A (tüketici-üretici: B'yi tüketir, A'ya üretir)
 *   - 2 parçalı: P1>A (üretici) veya A>C1 (tüketici)
 */
static bool parse_thread_connection(config_t *config, const char *line) {
    if (config->thread_count >= MAX_THREADS) {
        fprintf(stderr, "Hata: Maksimum iş parçacığı sayısına (%d) ulaşıldı\n", MAX_THREADS);
        return false;
    }

    char part1[MAX_NAME_LEN] = {0};
    char part2[MAX_NAME_LEN] = {0};
    char part3[MAX_NAME_LEN] = {0};
    thread_config_t *thread = &config->threads[config->thread_count];
    memset(thread, 0, sizeof(thread_config_t));

    /* Önce 3 parçalı formatı kontrol et: <Tampon1>><TüketiciID>><Tampon2> (örn. B>C3>A) */
    if (sscanf(line, "%31[^>]>%31[^>]>%31s", part1, part2, part3) == 3) {
        trim_str(part1);
        trim_str(part2);
        trim_str(part3);

        thread->type = THREAD_PRODUCER_CONSUMER;
        snprintf(thread->id, sizeof(thread->id), "%s", part2);
        snprintf(thread->consume_buffer, sizeof(thread->consume_buffer), "%s", part1);
        snprintf(thread->produce_buffer, sizeof(thread->produce_buffer), "%s", part3);
        thread->interval_ms = 10; /* Varsayılan aralık */
        thread->active = true;
        config->thread_count++;
        return true;
    }

    /* Ardından 2 parçalı formatı kontrol et: P1>A veya A>C1 */
    if (sscanf(line, "%31[^>]>%31s", part1, part2) == 2) {
        trim_str(part1);
        trim_str(part2);

        /*
         * İlk parça tanımlı bir tamponsaydı tüketici (A>C1),
         * ikinci parça tanımlı bir tamponsaydı üreticidir (P1>A).
         * Tampon henüz tanımlanmadıysa önek (P/p) kontrolüne düşülür.
         */
        bool p1_is_buf = (config_find_buffer_index(config, part1) >= 0);
        bool p2_is_buf = (config_find_buffer_index(config, part2) >= 0);

        if (p2_is_buf && !p1_is_buf) {
            thread->type = THREAD_PRODUCER;
            snprintf(thread->id, sizeof(thread->id), "%s", part1);
            snprintf(thread->produce_buffer, sizeof(thread->produce_buffer), "%s", part2);
        } else if (p1_is_buf && !p2_is_buf) {
            thread->type = THREAD_CONSUMER;
            snprintf(thread->id, sizeof(thread->id), "%s", part2);
            snprintf(thread->consume_buffer, sizeof(thread->consume_buffer), "%s", part1);
        } else if (part1[0] == 'P' || part1[0] == 'p') {
            thread->type = THREAD_PRODUCER;
            snprintf(thread->id, sizeof(thread->id), "%s", part1);
            snprintf(thread->produce_buffer, sizeof(thread->produce_buffer), "%s", part2);
        } else {
            thread->type = THREAD_CONSUMER;
            snprintf(thread->id, sizeof(thread->id), "%s", part2);
            snprintf(thread->consume_buffer, sizeof(thread->consume_buffer), "%s", part1);
        }

        thread->interval_ms = 10; /* Varsayılan aralık */
        thread->active = true;
        config->thread_count++;
        return true;
    }

    fprintf(stderr, "Uyarı: Geçersiz bağlantı satırı atlandı: '%s'\n", line);
    return false;
}

/* İş parçacığı zamanlama satırını ayrıştırır: örn. P1:2 veya C1:10 */
static bool parse_thread_timing(config_t *config, const char *line) {
    char id[MAX_NAME_LEN] = {0};
    int interval = 0;

    if (sscanf(line, "%31[^:]:%d", id, &interval) != 2 || interval < 0) {
        fprintf(stderr, "Uyarı: Geçersiz zamanlama satırı atlandı: '%s'\n", line);
        return false;
    }

    trim_str(id);
    int idx = config_find_thread_index(config, id);
    if (idx >= 0) {
        config->threads[idx].interval_ms = interval;
        config->threads[idx].timing_set = true;
        return true;
    }

    fprintf(stderr, "Uyarı: Zamanlama için '%s' kimlikli iş parçacığı bulunamadı\n", id);
    return false;
}

bool config_parse(const char *filename, config_t *config) {
    FILE *fp = fopen(filename, "r");
    if (!fp) {
        fprintf(stderr, "Hata: Yapılandırma dosyası açılamadı: %s\n", filename);
        return false;
    }

    memset(config, 0, sizeof(config_t));
    config->duration_sec = 60; /* Ödev gereği varsayılan 60 saniye */
    config->deadlock_mode = false;

    char line[MAX_LINE_LEN];
    while (fgets(line, sizeof(line), fp)) {
        /* Satır içi '//' ve '#' yorumlarını kes, baştaki/sondaki boşlukları temizle */
        strip_inline_comment(line);
        trim_str(line);

        if (line[0] == '\0') {
            continue;
        }

        /* Tampon tanımı: A[22] */
        if (strchr(line, '[') && strchr(line, ']')) {
            parse_buffer_line(config, line);
        }
        /* Çalışma süresi: t:20 */
        else if (strncmp(line, "t:", 2) == 0) {
            parse_duration_line(config, line);
        }
        /* İsteğe bağlı deadlock modu: deadlock:1 */
        else if (strncmp(line, "deadlock:", 9) == 0) {
            parse_deadlock_mode_line(config, line);
        }
        /* Bağlantı: P1>A, A>C1 veya B>C3>A */
        else if (strchr(line, '>')) {
            parse_thread_connection(config, line);
        }
        /* Zamanlama: P1:2, C1:3 */
        else if (strchr(line, ':')) {
            parse_thread_timing(config, line);
        }
    }

    fclose(fp);

    /* İş parçacığı tür sayılarını hesapla */
    for (int i = 0; i < config->thread_count; i++) {
        switch (config->threads[i].type) {
            case THREAD_PRODUCER:
                config->num_producers++;
                break;
            case THREAD_CONSUMER:
                config->num_consumers++;
                break;
            case THREAD_PRODUCER_CONSUMER:
                config->num_producer_consumers++;
                break;
        }
    }

    return true;
}

void config_print(const config_t *config) {
    printf("=== Yapılandırma ===\n");
    printf("Çalışma süresi       : %d saniye\n", config->duration_sec);
    printf("Kilitlenme modu      : %s\n", config->deadlock_mode ? "ETKİN (Zıt sıralı çift kilit)" : "NORMAL");
    printf("Tampon sayısı        : %d\n", config->buffer_count);
    for (int i = 0; i < config->buffer_count; i++) {
        printf("  Tampon[%d] -> %s[%d]\n",
               config->buffers[i].id, config->buffers[i].name, config->buffers[i].capacity);
    }
    printf("İş parçacığı sayısı  : %d (Üretici: %d, Tüketici: %d, Tüketici-Üretici: %d)\n",
           config->thread_count, config->num_producers,
           config->num_consumers, config->num_producer_consumers);
    for (int i = 0; i < config->thread_count; i++) {
        const thread_config_t *t = &config->threads[i];
        printf("  %-6s: ", t->id);
        switch (t->type) {
            case THREAD_PRODUCER:
                printf("Üretici -> %s (aralık: %d ms)\n", t->produce_buffer, t->interval_ms);
                break;
            case THREAD_CONSUMER:
                printf("Tüketici <- %s (süre: %d ms)\n", t->consume_buffer, t->interval_ms);
                break;
            case THREAD_PRODUCER_CONSUMER:
                printf("Tüketici-Üretici <- %s -> %s (süre: %d ms)\n",
                       t->consume_buffer, t->produce_buffer, t->interval_ms);
                break;
        }
    }
    printf("====================\n");
}

void config_free(config_t *config) {
    for (int i = 0; i < config->buffer_count; i++) {
        free(config->buffers[i].data);
        config->buffers[i].data = NULL;
        pthread_mutex_destroy(&config->buffers[i].mutex);
        pthread_cond_destroy(&config->buffers[i].not_full);
        pthread_cond_destroy(&config->buffers[i].not_empty);
    }
    memset(config, 0, sizeof(config_t));
}

int config_find_buffer_index(const config_t *config, const char *name) {
    for (int i = 0; i < config->buffer_count; i++) {
        if (strcmp(config->buffers[i].name, name) == 0) {
            return i;
        }
    }
    return -1;
}

int config_find_thread_index(const config_t *config, const char *id) {
    for (int i = 0; i < config->thread_count; i++) {
        if (strcmp(config->threads[i].id, id) == 0) {
            return i;
        }
    }
    return -1;
}
