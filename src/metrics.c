#define _POSIX_C_SOURCE 200809L

#include "metrics.h"
#include <stdio.h>
#include <string.h>

void metrics_init(metrics_t *metrics) {
    memset(metrics, 0, sizeof(metrics_t));
    pthread_mutex_init(&metrics->metrics_mutex, NULL);
}

void metrics_destroy(metrics_t *metrics) {
    pthread_mutex_destroy(&metrics->metrics_mutex);
}

void metrics_print(const metrics_t *metrics, const config_t *config,
                   double elapsed_sec, double cpu_time_sec) {
    double throughput = (elapsed_sec > 0.0)
                            ? (double)(metrics->total_produced + metrics->total_consumed) / elapsed_sec
                            : 0.0;
    double cpu_pct = (elapsed_sec > 0.0) ? (cpu_time_sec / elapsed_sec) * 100.0 : 0.0;

    double avg_wait_prod = (metrics->producer_ops > 0)
                               ? (double)metrics->total_wait_time_producer / (double)metrics->producer_ops / 1000.0
                               : 0.0;
    double avg_wait_cons = (metrics->consumer_ops > 0)
                               ? (double)metrics->total_wait_time_consumer / (double)metrics->consumer_ops / 1000.0
                               : 0.0;

    double total_block_prod_ms = (double)metrics->total_block_time_producer / 1000.0;
    double total_block_cons_ms = (double)metrics->total_block_time_consumer / 1000.0;
    double avg_block_prod_ms = (metrics->producer_block_count > 0)
                                   ? total_block_prod_ms / (double)metrics->producer_block_count
                                   : 0.0;
    double avg_block_cons_ms = (metrics->consumer_block_count > 0)
                                   ? total_block_cons_ms / (double)metrics->consumer_block_count
                                   : 0.0;

    double deadlock_freq_min = (elapsed_sec > 0.0)
                                   ? ((double)metrics->deadlock_count / elapsed_sec) * 60.0
                                   : 0.0;

    printf("\n=== PERFORMANS METRİKLERİ ===\n");
    printf("Çalışma süresi                  : %.2f saniye\n", elapsed_sec);
    printf("Toplam üretilen öğe             : %lld\n", metrics->total_produced);
    printf("Toplam tüketilen öğe            : %lld\n", metrics->total_consumed);
    printf("Verim (Throughput)              : %.2f işlem/sn\n", throughput);
    printf("CPU kullanımı                   : %.2f%% (%.3f sn CPU zamanı)\n", cpu_pct, cpu_time_sec);
    printf("Ortalama üretici bekleme süresi : %.3f ms\n", avg_wait_prod);
    printf("Ortalama tüketici bekleme süresi: %.3f ms\n", avg_wait_cons);
    printf("Üretici bloklanma               : %d kez (toplam: %.2f ms, ort: %.3f ms)\n",
           metrics->producer_block_count, total_block_prod_ms, avg_block_prod_ms);
    printf("Tüketici bloklanma              : %d kez (toplam: %.2f ms, ort: %.3f ms)\n",
           metrics->consumer_block_count, total_block_cons_ms, avg_block_cons_ms);
    printf("Kaynak çekişmesi (Contention)   : %d olay\n", metrics->contention_count);
    printf("Kilitlenme (Deadlock) tespiti   : %d kez (sıklık: %.2f kilitlenme/dk)\n",
           metrics->deadlock_count, deadlock_freq_min);

    printf("\n--- Tampon Son Durumları ---\n");
    for (int i = 0; i < config->buffer_count; i++) {
        const buffer_t *buf = &config->buffers[i];
        double fill_ratio = (buf->capacity > 0) ? ((double)buf->count / buf->capacity) * 100.0 : 0.0;
        printf("  %s: %d/%d (%%%.1f dolu)\n", buf->name, buf->count, buf->capacity, fill_ratio);
    }
    printf("==============================\n\n");
}

void metrics_save_csv(const metrics_t *metrics, const config_t *config,
                      double elapsed_sec, double cpu_time_sec,
                      const char *filename) {
    FILE *fp = fopen(filename, "w");
    if (!fp) {
        fprintf(stderr, "Hata: CSV dosyası oluşturulamadı: %s\n", filename);
        return;
    }

    double throughput = (elapsed_sec > 0.0)
                            ? (double)(metrics->total_produced + metrics->total_consumed) / elapsed_sec
                            : 0.0;
    double cpu_pct = (elapsed_sec > 0.0) ? (cpu_time_sec / elapsed_sec) * 100.0 : 0.0;
    double avg_wait_prod = (metrics->producer_ops > 0)
                               ? (double)metrics->total_wait_time_producer / (double)metrics->producer_ops / 1000.0
                               : 0.0;
    double avg_wait_cons = (metrics->consumer_ops > 0)
                               ? (double)metrics->total_wait_time_consumer / (double)metrics->consumer_ops / 1000.0
                               : 0.0;
    double total_block_prod_ms = (double)metrics->total_block_time_producer / 1000.0;
    double total_block_cons_ms = (double)metrics->total_block_time_consumer / 1000.0;
    double avg_block_prod_ms = (metrics->producer_block_count > 0)
                                   ? total_block_prod_ms / (double)metrics->producer_block_count
                                   : 0.0;
    double avg_block_cons_ms = (metrics->consumer_block_count > 0)
                                   ? total_block_cons_ms / (double)metrics->consumer_block_count
                                   : 0.0;
    double deadlock_freq_min = (elapsed_sec > 0.0)
                                   ? ((double)metrics->deadlock_count / elapsed_sec) * 60.0
                                   : 0.0;

    fprintf(fp, "Metrik,Deger\n");
    fprintf(fp, "Calisma_Suresi_sn,%.2f\n", elapsed_sec);
    fprintf(fp, "Toplam_Uretilen,%lld\n", metrics->total_produced);
    fprintf(fp, "Toplam_Tuketilen,%lld\n", metrics->total_consumed);
    fprintf(fp, "Verim_islem_sn,%.2f\n", throughput);
    fprintf(fp, "CPU_Kullanimi_Yuzde,%.2f\n", cpu_pct);
    fprintf(fp, "CPU_Zamani_sn,%.3f\n", cpu_time_sec);
    fprintf(fp, "Ort_Uretici_Bekleme_ms,%.3f\n", avg_wait_prod);
    fprintf(fp, "Ort_Tuketici_Bekleme_ms,%.3f\n", avg_wait_cons);
    fprintf(fp, "Uretici_Bloklanma_Sayisi,%d\n", metrics->producer_block_count);
    fprintf(fp, "Uretici_Toplam_Bloke_ms,%.2f\n", total_block_prod_ms);
    fprintf(fp, "Uretici_Ort_Bloke_ms,%.3f\n", avg_block_prod_ms);
    fprintf(fp, "Tuketici_Bloklanma_Sayisi,%d\n", metrics->consumer_block_count);
    fprintf(fp, "Tuketici_Toplam_Bloke_ms,%.2f\n", total_block_cons_ms);
    fprintf(fp, "Tuketici_Ort_Bloke_ms,%.3f\n", avg_block_cons_ms);
    fprintf(fp, "Kaynak_Cekismesi_Olayi,%d\n", metrics->contention_count);
    fprintf(fp, "Deadlock_Sayisi,%d\n", metrics->deadlock_count);
    fprintf(fp, "Deadlock_Sikligi_dk,%.2f\n", deadlock_freq_min);

    fprintf(fp, "\nTampon,Dolu,Kapasite,Doluluk_Yuzde\n");
    for (int i = 0; i < config->buffer_count; i++) {
        const buffer_t *buf = &config->buffers[i];
        double fill_ratio = (buf->capacity > 0) ? ((double)buf->count / buf->capacity) * 100.0 : 0.0;
        fprintf(fp, "%s,%d,%d,%.1f\n", buf->name, buf->count, buf->capacity, fill_ratio);
    }

    fclose(fp);
    printf("[INFO] Metrikler CSV olarak kaydedildi: %s\n", filename);
}
