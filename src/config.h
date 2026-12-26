#ifndef CONFIG_H
#define CONFIG_H

#include <stdbool.h>
#include <pthread.h>

/*
 * Yapılandırma ve Temel Veri Yapıları Modülü
 *
 * Tamponlar, iş parçacığı yapılandırmaları, performans metrikleri ve
 * bekleme grafiği (wait-for graph) düğümlerini tanımlar.
 */

/* Sistem üst sınırları */
#define MAX_THREADS 100
#define MAX_BUFFERS 16
#define MAX_NAME_LEN 32
#define MAX_LINE_LEN 256

/* İş parçacığı türleri */
typedef enum {
    THREAD_PRODUCER,           /* Yalnızca veri üreten iş parçacığı (örn. P1>A) */
    THREAD_CONSUMER,           /* Yalnızca veri tüketen iş parçacığı (örn. A>C1) */
    THREAD_PRODUCER_CONSUMER   /* Tüketip işleyerek başka tampona üreten (örn. B>C3>A) */
} thread_type_t;

/* Sınırlı (Bounded) Paylaşılan Tampon Yapısı */
typedef struct {
    int id;                    /* Tamponun bekleme grafiğindeki benzersiz indeksi */
    char name[MAX_NAME_LEN];   /* Tampon adı (örn. "A", "B") */
    int capacity;              /* Maksimum eleman kapasitesi */
    int *data;                 /* Döngüsel dizi (circular buffer) veri alanı */
    int head;                  /* Çıkarma (okuma) indeksi */
    int tail;                  /* Ekleme (yazma) indeksi */
    int count;                 /* Anlık eleman sayısı */
    pthread_mutex_t mutex;     /* Kritik bölge koruma kilidi */
    pthread_cond_t not_full;   /* Tampon dolu değil koşul değişkeni */
    pthread_cond_t not_empty;  /* Tampon boş değil koşul değişkeni */
} buffer_t;

/* Tek bir iş parçacığının yapılandırma bilgileri */
typedef struct {
    char id[MAX_NAME_LEN];                /* İş parçacığı kimliği (örn. P1, C1, C3) */
    thread_type_t type;                   /* İş parçacığı türü */
    char produce_buffer[MAX_NAME_LEN];    /* Hedef üretim tamponu adı */
    char consume_buffer[MAX_NAME_LEN];    /* Kaynak tüketim tamponu adı */
    int interval_ms;                      /* Üretim/tüketim bekleme süresi (ms) */
    bool timing_set;                      /* Zamanlama satırı okundu mu? */
    bool active;                          /* Etkin durumu */
} thread_config_t;

/* Sistemin genel yapılandırma yapısı */
typedef struct {
    int duration_sec;                     /* Toplam çalışma süresi (saniye) */
    bool deadlock_mode;                   /* Deney 3 için zıt sıralı çift kilit modu */
    int buffer_count;                     /* Tanımlı tampon sayısı */
    buffer_t buffers[MAX_BUFFERS];        /* Tampon dizisi */
    int thread_count;                     /* Tanımlı iş parçacığı sayısı */
    thread_config_t threads[MAX_THREADS]; /* İş parçacığı yapılandırma dizisi */
    int num_producers;                    /* Saf üretici sayısı */
    int num_consumers;                    /* Saf tüketici sayısı */
    int num_producer_consumers;           /* Hem tüketici hem üretici sayısı */
} config_t;

/* Performans ve senkronizasyon metrikleri */
typedef struct {
    long long total_produced;             /* Toplam üretilen öğe sayısı */
    long long total_consumed;             /* Toplam tüketilen öğe sayısı */
    long long total_wait_time_producer;   /* Tüm üretim işlemlerinin toplam bekleme süresi (us) */
    long long total_wait_time_consumer;   /* Tüm tüketim işlemlerinin toplam bekleme süresi (us) */
    long long total_block_time_producer;  /* Yalnızca bloke olunan üretim bekleme süresi (us) */
    long long total_block_time_consumer;  /* Yalnızca bloke olunan tüketim bekleme süresi (us) */
    long long producer_ops;               /* Tamamlanan üretim erişimi sayısı */
    long long consumer_ops;               /* Tamamlanan tüketim erişimi sayısı */
    int producer_block_count;             /* Üretici bloklanma sayısı */
    int consumer_block_count;             /* Tüketici bloklanma sayısı */
    int contention_count;                 /* Kaynak çekişmesi (resource contention) olay sayısı */
    int deadlock_count;                   /* Tespit edilen kilitlenme (deadlock) sayısı */
    pthread_mutex_t metrics_mutex;        /* Metrik güncelleme kilidi */
} metrics_t;

/* Yapılandırma ayrıştırma ve yönetim fonksiyonları */
bool config_parse(const char *filename, config_t *config);
void config_print(const config_t *config);
void config_free(config_t *config);
int config_find_buffer_index(const config_t *config, const char *name);
int config_find_thread_index(const config_t *config, const char *id);

#endif /* CONFIG_H */
