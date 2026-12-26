#define _POSIX_C_SOURCE 200809L

#include "config.h"
#include "buffer.h"
#include "deadlock.h"
#include "thread.h"
#include "metrics.h"
#include "common/utils.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <signal.h>
#include <time.h>
#include <pthread.h>
#include <sys/resource.h>

/*
 * Ana Program Modülü
 *
 * Yapılandırma dosyasını ayrıştırır, üretici/tüketici ve kilitlenme
 * dedektörü iş parçacıklarını başlatır, belirtilen süre boyunca
 * sistemi çalıştırır ve performans metriklerini raporlar.
 */

static volatile sig_atomic_t g_running = 1;
static config_t g_config;
static metrics_t g_metrics;
static wait_graph_t g_wait_graph;
static pthread_t *g_threads = NULL;
static thread_args_t *g_thread_args = NULL;
static int g_created_threads = 0;

/* Async-signal-safe sinyal işleyici (SIGINT / SIGTERM) */
static void signal_handler(int sig) {
    (void)sig;
    g_running = 0;
}

/* Toplam CPU süresini (kullanıcı + sistem, saniye) döndürür */
static double get_process_cpu_sec(void) {
    struct rusage ru;
    if (getrusage(RUSAGE_SELF, &ru) != 0) {
        return 0.0;
    }
    double user_sec = (double)ru.ru_utime.tv_sec + (double)ru.ru_utime.tv_usec / 1e6;
    double sys_sec = (double)ru.ru_stime.tv_sec + (double)ru.ru_stime.tv_usec / 1e6;
    return user_sec + sys_sec;
}

static void print_usage(const char *prog_name) {
    printf("Kullanım: %s <yapılandırma_dosyası> [--quiet] [--deadlock] [--csv <dosya>]\n", prog_name);
    printf("Seçenekler:\n");
    printf("  --quiet       Ayrıntılı olay loglarını gizler (kilitlenme ve özet görünür)\n");
    printf("  --deadlock    Zıt sıralı çift kilit modunu zorla etkinleştirir (Deney 3)\n");
    printf("  --csv <yol>   Metrik çıktısını belirtilen CSV dosyasına kaydeder\n");
}

/* Tüm iş parçacıklarını (üretici, tüketici, tüketici-üretici ve dedektör) başlatır */
static bool create_threads(void) {
    int total = g_config.thread_count + 1; /* +1 kilitlenme dedektörü */
    g_threads = (pthread_t *)calloc((size_t)total, sizeof(pthread_t));
    g_thread_args = (thread_args_t *)calloc((size_t)total, sizeof(thread_args_t));
    g_created_threads = 0;

    if (!g_threads || !g_thread_args) {
        fprintf(stderr, "Hata: İş parçacığı dizileri için bellek ayrılamadı\n");
        return false;
    }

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
            fprintf(stderr, "Hata: %s iş parçacığı oluşturulamadı (kod: %d)\n", tc->id, ret);
            return false;
        }
        g_created_threads++;
    }

    /* Kilitlenme (deadlock) dedektörü iş parçacığını oluştur */
    int det_idx = g_config.thread_count;
    g_thread_args[det_idx].config = &g_config;
    g_thread_args[det_idx].metrics = &g_metrics;
    g_thread_args[det_idx].wait_graph = &g_wait_graph;
    g_thread_args[det_idx].thread_index = det_idx;
    g_thread_args[det_idx].running = &g_running;

    int ret = pthread_create(&g_threads[det_idx], NULL, deadlock_detector_thread, &g_thread_args[det_idx]);
    if (ret != 0) {
        fprintf(stderr, "Hata: Kilitlenme dedektörü oluşturulamadı (kod: %d)\n", ret);
        return false;
    }
    g_created_threads++;

    return true;
}

static void join_threads(void) {
    for (int i = 0; i < g_created_threads; i++) {
        pthread_join(g_threads[i], NULL);
    }
}

int main(int argc, char *argv[]) {
    if (argc < 2) {
        print_usage(argv[0]);
        return 1;
    }

    const char *config_path = argv[1];
    bool quiet_mode = false;
    bool force_deadlock = false;
    const char *csv_override = NULL;

    for (int i = 2; i < argc; i++) {
        if (strcmp(argv[i], "--quiet") == 0) {
            quiet_mode = true;
        } else if (strcmp(argv[i], "--deadlock") == 0) {
            force_deadlock = true;
        } else if (strcmp(argv[i], "--csv") == 0 && i + 1 < argc) {
            csv_override = argv[++i];
        } else {
            fprintf(stderr, "Bilinmeyen argüman: %s\n", argv[i]);
            print_usage(argv[0]);
            return 1;
        }
    }

    /* Sinyal işleyicileri kaydet */
    struct sigaction sa;
    memset(&sa, 0, sizeof(sa));
    sa.sa_handler = signal_handler;
    sigaction(SIGINT, &sa, NULL);
    sigaction(SIGTERM, &sa, NULL);

    logger_init(quiet_mode);

    /* Yapılandırma dosyasını oku ve doğrula */
    printf("[INFO] Yapılandırma dosyası okunuyor: %s\n", config_path);
    if (!config_parse(config_path, &g_config)) {
        return 1;
    }

    if (force_deadlock) {
        g_config.deadlock_mode = true;
    }

    if (g_config.buffer_count == 0) {
        fprintf(stderr, "Hata: Yapılandırmada en az bir tampon tanımlanmalıdır\n");
        config_free(&g_config);
        return 1;
    }

    if (g_config.thread_count < 3) {
        fprintf(stderr, "Uyarı: Ödev yönergesi gereği en az 3 iş parçacığı bulunmalıdır (mevcut: %d)\n",
                g_config.thread_count);
    }

    config_print(&g_config);

    /* Metrik ve bekleme grafiği yapılarını başlat */
    metrics_init(&g_metrics);
    wait_graph_init(&g_wait_graph, &g_config);

    /* İş parçacıklarını başlat */
    printf("\n[INFO] İş parçacıkları başlatılıyor...\n");
    double cpu_start = get_process_cpu_sec();
    struct timespec start_ts, end_ts;
    clock_gettime(CLOCK_MONOTONIC, &start_ts);

    if (!create_threads()) {
        g_running = 0;
        buffer_broadcast_all(&g_config);
        join_threads();
        free(g_threads);
        free(g_thread_args);
        wait_graph_destroy(&g_wait_graph);
        metrics_destroy(&g_metrics);
        config_free(&g_config);
        return 1;
    }

    printf("[INFO] Sistem %d saniye boyunca çalışacak...\n\n", g_config.duration_sec);

    /* Belirtilen çalışma süresi dolana veya sinyal gelene kadar bekle */
    sleep_ms(g_config.duration_sec * 1000, &g_running);

    /* Süre doldu: tüm iş parçacıklarını temizce durdur ve uyandır */
    g_running = 0;
    clock_gettime(CLOCK_MONOTONIC, &end_ts);
    buffer_broadcast_all(&g_config);
    join_threads();

    double cpu_end = get_process_cpu_sec();
    double elapsed = (double)(end_ts.tv_sec - start_ts.tv_sec) +
                     (double)(end_ts.tv_nsec - start_ts.tv_nsec) / 1e9;
    double cpu_used = cpu_end - cpu_start;

    /* Sonuçları yazdır ve CSV olarak kaydet */
    printf("\n=== ÇALIŞMA TAMAMLANDI ===\n");
    metrics_print(&g_metrics, &g_config, elapsed, cpu_used);

    char csv_filename[256];
    if (csv_override) {
        snprintf(csv_filename, sizeof(csv_filename), "%s", csv_override);
    } else {
        snprintf(csv_filename, sizeof(csv_filename), "output/metrics_%ld.csv", (long)time(NULL));
    }
    metrics_save_csv(&g_metrics, &g_config, elapsed, cpu_used, csv_filename);

    /* Bellek ve senkronizasyon kaynaklarını serbest bırak */
    free(g_threads);
    free(g_thread_args);
    wait_graph_destroy(&g_wait_graph);
    metrics_destroy(&g_metrics);
    config_free(&g_config);
    logger_destroy();

    return 0;
}
