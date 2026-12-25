#ifndef CONFIG_H
#define CONFIG_H

#include <stdbool.h>
#include <pthread.h>

/* Maksimum sınırlar */
#define MAX_THREADS 100
#define MAX_BUFFERS 10
#define MAX_NAME_LEN 32
#define MAX_LINE_LEN 256

/* İş parçacığı tipleri */
typedef enum {
    THREAD_PRODUCER,
    THREAD_CONSUMER,
    THREAD_PRODUCER_CONSUMER  /* Hem tüketir hem üretir */
} thread_type_t;

/* Tampon yapısı */
typedef struct {
    char name[MAX_NAME_LEN];
    int capacity;
    int *data;
    int head;
    int tail;
    int count;
    pthread_mutex_t mutex;
    pthread_cond_t not_full;
    pthread_cond_t not_empty;
} buffer_t;

/* İş parçacığı yapılandırması */
typedef struct {
    char id[MAX_NAME_LEN];
    thread_type_t type;
    char produce_buffer[MAX_NAME_LEN];    /* Üretilen tampon (producer) */
    char consume_buffer[MAX_NAME_LEN];    /* Tüketilen tampon (consumer) */
    char produce_buffer2[MAX_NAME_LEN];   /* İkinci üretilen tampon (producer-consumer) */
    int interval_ms;                      /* Üretim/tüketim aralığı (ms) */
    int process_time_ms;                  /* İşlem süresi (ms) - consumer için */
    bool active;
} thread_config_t;

/* Global yapılandırma */
typedef struct {
    int duration_sec;                     /* Çalışma süresi (saniye) */
    int buffer_count;
    buffer_t buffers[MAX_BUFFERS];
    int thread_count;
    thread_config_t threads[MAX_THREADS];
    int num_producers;
    int num_consumers;
    int num_producer_consumers;
} config_t;

/* Performans metrikleri */
typedef struct {
    long long total_produced;
    long long total_consumed;
    long long total_wait_time_producer;   /* Mikrosaniye cinsinden */
    long long total_wait_time_consumer;
    int producer_block_count;
    int consumer_block_count;
    int deadlock_count;
    pthread_mutex_t metrics_mutex;
} metrics_t;

/* Deadlock tespiti için bekleme grafiği */
typedef struct {
    int thread_id;
    int holding_buffer;                   /* Hangi tamponun kilidini tutuyor (-1 = yok) */
    int waiting_for_buffer;               /* Hangi tamponun kilidini bekliyor (-1 = yok) */
    bool blocked;
} wait_node_t;

typedef struct {
    wait_node_t nodes[MAX_THREADS];
    int node_count;
    pthread_mutex_t graph_mutex;
} wait_graph_t;

/* Fonksiyon prototipleri */
bool config_parse(const char *filename, config_t *config);
void config_print(const config_t *config);
void config_free(config_t *config);
int config_find_buffer_index(const config_t *config, const char *name);
int config_find_thread_index(const config_t *config, const char *id);

#endif /* CONFIG_H */