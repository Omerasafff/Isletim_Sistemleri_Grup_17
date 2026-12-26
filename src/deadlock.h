#ifndef DEADLOCK_H
#define DEADLOCK_H

#include "config.h"
#include <stdbool.h>

/*
 * Kilitlenme (Deadlock) Tespit ve Kaynak İzleme Modülü
 *
 * Bekleme Grafiği (Wait-for Graph) üzerinden:
 *  1. Döngüsel bekleme (Circular Wait) tespiti (DFS ile döngü arama)
 *  2. Bloke olmuş iş parçacıklarının (Blocked Threads) izlenmesi
 *  3. Kaynak çekişmesinin (Resource Contention) tespiti
 */

typedef struct {
    int thread_idx;                       /* İş parçacığı dizin indeksi */
    char thread_name[MAX_NAME_LEN];       /* İş parçacığı kimliği (örn. C1) */
    int holding_buffer;                   /* Tutulan tampon kilidi indeksi (-1 = yok) */
    int waiting_for_buffer;               /* Beklenen tampon kilidi indeksi (-1 = yok) */
    bool blocked;                         /* İş parçacığı şu an bloke mi? */
    long long wait_start_us;              /* Beklemenin başladığı zaman (mikrosaniye) */
    long long block_start_us;             /* Dolu/boş tampon yüzünden bloke olma başlangıcı (0 = bloke değil) */
    int block_buffer;                     /* Bloke olunan tamponun indeksi (-1 = yok) */
} wait_node_t;

typedef struct {
    wait_node_t nodes[MAX_THREADS];       /* İş parçacığı düğümleri */
    int node_count;                       /* Kayıtlı iş parçacığı sayısı */
    int contention_events;                /* Tespit edilen kaynak çekişmesi sayısı */
    pthread_mutex_t graph_mutex;          /* Bekleme grafiği koruma kilidi */
} wait_graph_t;

/* Bekleme grafiğini başlatır ve yok eder */
void wait_graph_init(wait_graph_t *wg, const config_t *config);
void wait_graph_destroy(wait_graph_t *wg);

/* İş parçacığının tuttuğu ve beklediği kaynak durumlarını günceller */
void wait_graph_set_holding(wait_graph_t *wg, int thread_idx, int buffer_idx);
void wait_graph_clear_holding(wait_graph_t *wg, int thread_idx);
void wait_graph_set_waiting(wait_graph_t *wg, int thread_idx, int waiting_for_buffer);
void wait_graph_clear_waiting(wait_graph_t *wg, int thread_idx);

/*
 * Koşul değişkeni üzerindeki bloke olma dönemini (tampon dolu/boş) işaretler.
 * Koşul beklemesi 100 ms'lik dilimlerle tekrarlandığı için wait_start_us her
 * dilimde sıfırlanır; uzun süreli bloke tespiti bu ayrı alan ile yapılır.
 */
void wait_graph_begin_block(wait_graph_t *wg, int thread_idx, int buffer_idx);
void wait_graph_end_block(wait_graph_t *wg, int thread_idx);

/*
 * Bloke iş parçacıklarını ve kaynak çekişmesini kullanıcıya raporlar.
 * 1 saniyeden uzun süredir bloke olan iş parçacıklarını (bekledikleri tampon ve
 * süre ile) ve 2+ bekleyeni olan tamponları tek satırda ekrana yazar.
 * Uzun süreli bloke iş parçacığı sayısını döndürür.
 */
int wait_graph_report_status(wait_graph_t *wg, const config_t *config, int elapsed_sec);

/*
 * DFS tabanlı döngüsel bekleme (circular wait) tespiti yapar.
 * Döngü bulursa true döndürür ve döngüdeki iş parçacığı indekslerini
 * cycle_nodes dizisine yazar.
 */
bool wait_graph_detect_deadlock(wait_graph_t *wg, int *cycle_nodes, int *cycle_len);

/*
 * Bloke olmuş iş parçacığı sayısını ve aynı kaynakta birden fazla bekleyen
 * varsa kaynak çekişmesi (resource contention) durumunu raporlar.
 */
int wait_graph_check_contention(wait_graph_t *wg, int *blocked_count);

/* Mevcut bekleme grafiğini ve kaynak durumunu ekrana yazdırır */
void wait_graph_print(wait_graph_t *wg, const config_t *config);

/* Periyodik kilitlenme izleme iş parçacığı fonksiyonu */
void *deadlock_detector_thread(void *arg);

#endif /* DEADLOCK_H */
