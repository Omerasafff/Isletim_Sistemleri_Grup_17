#include "config.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ctype.h>

/* Satır başındaki ve sonundaki boşlukları temizle */
static void trim(char *str) {
    char *end;
    while (isspace((unsigned char)*str)) str++;
    if (*str == 0) return;
    end = str + strlen(str) - 1;
    while (end > str && isspace((unsigned char)*end)) end--;
    *(end + 1) = 0;
}

/* Yorum satırlarını ve boş satırları atla */
static bool is_valid_line(const char *line) {
    char *trimmed = strdup(line);
    trim(trimmed);
    bool valid = (strlen(trimmed) > 0 && trimmed[0] != '/' && trimmed[0] != '#');
    free(trimmed);
    return valid;
}

/* Tampon boyutu satırını parse et: A[22] */
static bool parse_buffer_line(config_t *config, const char *line) {
    char name[MAX_NAME_LEN];
    int capacity;

    if (sscanf(line, "%[^[][%d]", name, &capacity) != 2) {
        return false;
    }

    if (config->buffer_count >= MAX_BUFFERS) {
        fprintf(stderr, "Hata: Maksimum tampon sayısına ulaşıldı\n");
        return false;
    }

    buffer_t *buf = &config->buffers[config->buffer_count];
    strncpy(buf->name, name, MAX_NAME_LEN - 1);
    buf->name[MAX_NAME_LEN - 1] = '\0';
    buf->capacity = capacity;
    buf->data = malloc(capacity * sizeof(int));
    if (!buf->data) {
        fprintf(stderr, "Hata: Tampon için bellek ayrılamadı\n");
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

/* Süre satırını parse et: t:20 */
static bool parse_duration_line(config_t *config, const char *line) {
    int duration;
    if (sscanf(line, "t:%d", &duration) == 1) {
        config->duration_sec = duration;
        return true;
    }
    return false;
}

/* İş parçacığı bağlantı satırını parse et: P1>A veya B>C3>A */
static bool parse_thread_connection(config_t *config, const char *line) {
    char src[MAX_NAME_LEN], dst[MAX_NAME_LEN], dst2[MAX_NAME_LEN];
    thread_config_t *thread = &config->threads[config->thread_count];

    /* P1>A formatı (producer) */
    if (sscanf(line, "%[^>]>%s", src, dst) == 2) {
        /* Kaynak üretici mi tüketici mi? */
        if (src[0] == 'P' || src[0] == 'p') {
            thread->type = THREAD_PRODUCER;
            strncpy(thread->id, src, MAX_NAME_LEN - 1);
            strncpy(thread->produce_buffer, dst, MAX_NAME_LEN - 1);
        } else if (src[0] == 'C' || src[0] == 'c') {
            /* C1>A formatı - consumer producer */
            thread->type = THREAD_PRODUCER_CONSUMER;
            strncpy(thread->id, src, MAX_NAME_LEN - 1);
            strncpy(thread->consume_buffer, dst, MAX_NAME_LEN - 1);
            /* İkinci tampon var mı kontrol et */
        } else {
            /* A>C1 formatı (consumer) */
            thread->type = THREAD_CONSUMER;
            strncpy(thread->id, dst, MAX_NAME_LEN - 1);
            strncpy(thread->consume_buffer, src, MAX_NAME_LEN - 1);
        }

        thread->active = true;
        config->thread_count++;
        return true;
    }

    /* B>C3>A formatı (consumer-producer: B'yi tüketir, A üretir) */
    if (sscanf(line, "%[^>]>%[^>]>%s", src, dst, dst2) == 3) {
        thread->type = THREAD_PRODUCER_CONSUMER;
        strncpy(thread->id, dst, MAX_NAME_LEN - 1);
        strncpy(thread->consume_buffer, src, MAX_NAME_LEN - 1);
        strncpy(thread->produce_buffer2, dst2, MAX_NAME_LEN - 1);
        thread->active = true;
        config->thread_count++;
        return true;
    }

    return false;
}

/* İş parçacığı zamanlama satırını parse et: P1:2 */
static bool parse_thread_timing(config_t *config, const char *line) {
    char id[MAX_NAME_LEN];
    int interval;

    if (sscanf(line, "%[^:]:%d", id, &interval) != 2) {
        return false;
    }

    int idx = config_find_thread_index(config, id);
    if (idx >= 0) {
        config->threads[idx].interval_ms = interval;
        return true;
    }

    return false;
}

/* Yapılandırma dosyasını parse et */
bool config_parse(const char *filename, config_t *config) {
    FILE *fp = fopen(filename, "r");
    if (!fp) {
        fprintf(stderr, "Hata: Yapılandırma dosyası açılamadı: %s\n", filename);
        return false;
    }

    /* Config'i sıfırla */
    memset(config, 0, sizeof(config_t));
    config->duration_sec = 60; /* Varsayılan 60 saniye */

    char line[MAX_LINE_LEN];
    while (fgets(line, sizeof(line), fp)) {
        trim(line);

        if (!is_valid_line(line)) continue;

        /* Tampon tanımı: A[22] */
        if (strchr(line, '[') && strchr(line, ']')) {
            parse_buffer_line(config, line);
        }
        /* Süre: t:20 */
        else if (strncmp(line, "t:", 2) == 0) {
            parse_duration_line(config, line);
        }
        /* Bağlantı: P1>A veya B>C3>A */
        else if (strchr(line, '>')) {
            parse_thread_connection(config, line);
        }
        /* Zamanlama: P1:2 */
        else if (strchr(line, ':')) {
            parse_thread_timing(config, line);
        }
    }

    fclose(fp);

    /* İstatistikleri hesapla */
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

/* Yapılandırmayı yazdır */
void config_print(const config_t *config) {
    printf("=== Yapılandırma ===\n");
    printf("Çalışma süresi: %d saniye\n", config->duration_sec);
    printf("Tampon sayısı: %d\n", config->buffer_count);
    for (int i = 0; i < config->buffer_count; i++) {
        printf("  %s[%d]\n", config->buffers[i].name, config->buffers[i].capacity);
    }
    printf("İş parçacığı sayısı: %d\n", config->thread_count);
    printf("  Üreticiler: %d\n", config->num_producers);
    printf("  Tüketiciler: %d\n", config->num_consumers);
    printf("  Üretici-Tüketiciler: %d\n", config->num_producer_consumers);
    for (int i = 0; i < config->thread_count; i++) {
        const thread_config_t *t = &config->threads[i];
        printf("  %s: ", t->id);
        switch (t->type) {
            case THREAD_PRODUCER:
                printf("Üretici -> %s (aralık: %d ms)\n", t->produce_buffer, t->interval_ms);
                break;
            case THREAD_CONSUMER:
                printf("Tüketici <- %s (aralık: %d ms)\n", t->consume_buffer, t->interval_ms);
                break;
            case THREAD_PRODUCER_CONSUMER:
                if (strlen(t->produce_buffer2) > 0) {
                    printf("Tüketici/Üretici <- %s -> %s (aralık: %d ms)\n",
                           t->consume_buffer, t->produce_buffer2, t->interval_ms);
                } else {
                    printf("Tüketici/Üretici <- %s -> %s (aralık: %d ms)\n",
                           t->consume_buffer, t->produce_buffer, t->interval_ms);
                }
                break;
        }
    }
    printf("====================\n");
}

/* Yapılandırmayı temizle */
void config_free(config_t *config) {
    for (int i = 0; i < config->buffer_count; i++) {
        free(config->buffers[i].data);
        pthread_mutex_destroy(&config->buffers[i].mutex);
        pthread_cond_destroy(&config->buffers[i].not_full);
        pthread_cond_destroy(&config->buffers[i].not_empty);
    }
    memset(config, 0, sizeof(config_t));
}

/* Tampon indeksini bul */
int config_find_buffer_index(const config_t *config, const char *name) {
    for (int i = 0; i < config->buffer_count; i++) {
        if (strcmp(config->buffers[i].name, name) == 0) {
            return i;
        }
    }
    return -1;
}

/* İş parçacığı indeksini bul */
int config_find_thread_index(const config_t *config, const char *id) {
    for (int i = 0; i < config->thread_count; i++) {
        if (strcmp(config->threads[i].id, id) == 0) {
            return i;
        }
    }
    return -1;
}