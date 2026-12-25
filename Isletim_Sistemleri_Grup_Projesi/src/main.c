#include "config.h"
#include "buffer.h"
#include "thread.h"
#include "metrics.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <signal.h>
#include <time.h>
#include <pthread.h>

/* Global değişkenler */
static volatile bool g_running = true;
static config_t g_config;
static metrics_t g_metrics;
static wait_graph_t g_wait_graph;
static pthread_t *g_threads = NULL;
static thread_args_t *g_thread_args = NULL;
static int g_total_threads = 0;

/* Sinyal işleyici */
static void signal_handler(int sig) {
    printf("\n[SİNYAL] %d sinyali alındı, program sonlandırılıyor...\n", sig);
    g_running = false;
}

/* Kullanım bilgisi */
static void print_usage(const char *prog_name) {
    printf("Kullanım: %s <yapılandırma_dosyası>\n", prog_name);
    printf("\nÖrnek yapılandırma dosyası formatı:\n");
    printf("  A[22]          # A tamponu, kapasite 22\n");
    printf("  B[12]          # B tamponu, kapasite 12\n");
    printf("  t:60           # 60 saniye çalış\n");
    printf("  P1>A           # P1 üretici A'ya yazar\n");
    printf("  P2>A           # P2 üretici A'ya yazar\n");
    printf("  A>C1           # C1 tüketici A'dan okur\n");
    printf("  B>C2           # C2 tüketici B'den okur\n");
    printf("  B>C3>A         # C3 B'den okur, A'ya yazar\n");
    printf("  P1:2           # P1 her 2ms'de bir üretir\n");
    printf("  C1:3           # C1 her 3ms'de bir tüketir\n");
}

/* İş parçacıklarını oluştur */
static bool create_threads(void) {
    g_total_threads = g_config.thread_count + 1; /* +1 deadlock dedektörü (taslak) için */
    g_threads = malloc(g_total_threads * sizeof(pthread_t));
    g_thread_args = malloc(g_total_threads * sizeof(thread_args_t));

    if (!g_threads || !g_thread_args) {
        fprintf(stderr, "Hata: İş parçacığı dizileri için bellek ayrılamadı\n");
        return false;
    }

    /* Üretici, tüketici ve üretici-tüketici thread'lerini oluştur */
    for (int i = 0; i < g_config.thread_count; i++) {
        thread_config_t *tc = &g_config.threads[i];
        g_thread_args[i].config = &g_config;
        g_thread_args[i].metrics = &g_metrics;
        g_thread_args[i].wait_graph = &g_wait_graph;
        g_thread_args[i].thread_index = i;
        g_thread_args[i].running = &g_running;

        int ret = 0;
        switch (tc->type) {
            case THREAD_PRODUCER:
                ret = pthread_create(&g_threads[i], NULL, producer_thread, &g_thread_args[i]);
                break;
            case THREAD_CONSUMER:
                ret = pthread_create(&g_threads[i], NULL, consumer_thread, &g_thread_args[i]);
                break;
            case THREAD_PRODUCER_CONSUMER:
                ret = pthread_create(&g_threads[i], NULL, producer_consumer_thread, &g_thread_args[i]);
                break;
        }

        if (ret != 0) {
            fprintf(stderr, "Hata: %s iş parçacığı oluşturulamadı: %d\n", tc->id, ret);
            return false;
        }
    }

    /* Deadlock dedektör thread'i (şu an taslak modda çalışır, DFS final aşamasında eklenecek) */
    int detector_idx = g_config.thread_count;
    g_thread_args[detector_idx].config = &g_config;
    g_thread_args[detector_idx].metrics = &g_metrics;
    g_thread_args[detector_idx].wait_graph = &g_wait_graph;
    g_thread_args[detector_idx].thread_index = detector_idx;
    g_thread_args[detector_idx].running = &g_running;

    int ret = pthread_create(&g_threads[detector_idx], NULL, deadlock_detector_thread, &g_thread_args[detector_idx]);
    if (ret != 0) {
        fprintf(stderr, "Hata: Deadlock dedektörü oluşturulamadı: %d\n", ret);
        return false;
    }

    return true;
}

/* İş parçacıklarını bekle */
static void join_threads(void) {
    for (int i = 0; i < g_total_threads; i++) {
        pthread_join(g_threads[i], NULL);
    }
}

/* Ana program */
int main(int argc, char *argv[]) {
    if (argc != 2) {
        print_usage(argv[0]);
        return 1;
    }

    /* Sinyal işleyicileri ayarla */
    signal(SIGINT, signal_handler);
    signal(SIGTERM, signal_handler);

    /* Rastgele sayı üreticisini başlat */
    srand((unsigned int)time(NULL));

    /* Yapılandırmayı parse et */
    printf("[INFO] Yapılandırma dosyası okunuyor: %s\n", argv[1]);
    if (!config_parse(argv[1], &g_config)) {
        fprintf(stderr, "Hata: Yapılandırma parse edilemedi\n");
        return 1;
    }

    config_print(&g_config);

    if (g_config.thread_count < 3) {
        fprintf(stderr, "Uyarı: En az 3 iş parçacığı olmalıdır (mevcut: %d)\n", g_config.thread_count);
    }

    if (g_config.buffer_count == 0) {
        fprintf(stderr, "Hata: En az bir tampon tanımlanmalıdır\n");
        return 1;
    }

    /* Metrikleri başlat */
    metrics_init(&g_metrics);

    /* Bekleme grafiğini başlat */
    wait_graph_init(&g_wait_graph);

    /* İş parçacıklarını oluştur */
    printf("\n[INFO] İş parçacıkları başlatılıyor...\n");
    if (!create_threads()) {
        fprintf(stderr, "Hata: İş parçacıkları oluşturulamadı\n");
        config_free(&g_config);
        return 1;
    }

    /* Belirtilen süre kadar çalış */
    printf("[INFO] Sistem %d saniye çalışacak...\n\n", g_config.duration_sec);

    struct timespec start_ts, end_ts;
    clock_gettime(CLOCK_MONOTONIC, &start_ts);

    sleep(g_config.duration_sec);

    g_running = false;

    /* Thread'lerin bitmesini bekle (maksimum 2 saniye) */
    sleep(2);

    clock_gettime(CLOCK_MONOTONIC, &end_ts);
    double elapsed = (end_ts.tv_sec - start_ts.tv_sec) +
                     (end_ts.tv_nsec - start_ts.tv_nsec) / 1e9;

    /* Sonuçları yazdır */
    printf("\n=== ÇALIŞMA TAMAMLANDI ===\n");
    metrics_print(&g_metrics, &g_config, elapsed);

    /* TODO: Final aşamasında CSV dışa aktarma aktif edilecek */
    /*
    char csv_filename[256];
    snprintf(csv_filename, sizeof(csv_filename), "metrics_%ld.csv", (long)time(NULL));
    metrics_save_csv(&g_metrics, &g_config, elapsed, csv_filename);
    */

    /* Temizlik */
    join_threads();
    free(g_threads);
    free(g_thread_args);
    config_free(&g_config);
    pthread_mutex_destroy(&g_metrics.metrics_mutex);
    pthread_mutex_destroy(&g_wait_graph.graph_mutex);

    return 0;
}
