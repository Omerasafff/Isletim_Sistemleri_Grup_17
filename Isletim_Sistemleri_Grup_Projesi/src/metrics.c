#include "metrics.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

void metrics_init(metrics_t *metrics) {
    memset(metrics, 0, sizeof(metrics_t));
    pthread_mutex_init(&metrics->metrics_mutex, NULL);
}

void metrics_print(const metrics_t *metrics, const config_t *config, double elapsed_sec) {
    printf("\n=== PERFORMANS METRİKLERİ ===\n");
    printf("Çalışma süresi: %.2f saniye\n", elapsed_sec);
    printf("Toplam üretilen: %lld\n", metrics->total_produced);
    printf("Toplam tüketilen: %lld\n", metrics->total_consumed);

    if (elapsed_sec > 0) {
        double throughput = (double)(metrics->total_produced + metrics->total_consumed) / elapsed_sec;
        printf("Verim (Throughput): %.2f işlem/sn\n", throughput);
    }

    printf("Üretici bloklanma sayısı: %d\n", metrics->producer_block_count);
    printf("Tüketici bloklanma sayısı: %d\n", metrics->consumer_block_count);

    /* TODO: Deadlock tespit mekanizması tamamlandığında deadlock_count ve
     * detaylı ortalama bekleme süresi analizleri eklenecek.
     */

    /* Tampon doluluk oranları */
    printf("\n--- Tampon İstatistikleri ---\n");
    for (int i = 0; i < config->buffer_count; i++) {
        const buffer_t *buf = &config->buffers[i];
        double fill_ratio = (double)buf->count / buf->capacity * 100.0;
        printf("  %s: %d/%d (%%%.1f dolu)\n", buf->name, buf->count, buf->capacity, fill_ratio);
    }
    printf("==============================\n\n");
}

void metrics_save_csv(const metrics_t *metrics, const config_t *config, double elapsed_sec, const char *filename) {
    /* TODO: Final aşamasında metriklerin CSV formatında dışa aktarılması eklenecek. */
    (void)metrics;
    (void)config;
    (void)elapsed_sec;
    printf("[TODO] CSV kaydetme henüz tamamlanmadı (hedef: %s)\n", filename);
}
