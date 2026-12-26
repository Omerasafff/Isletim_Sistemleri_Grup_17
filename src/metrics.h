#ifndef METRICS_H
#define METRICS_H

#include "config.h"

/*
 * Performans Metrikleri ve Raporlama Modülü
 *
 * Ölçülen ödev metrikleri:
 *  - Verim (Throughput)
 *  - Ortalama bekleme süreleri
 *  - CPU kullanımı (getrusage ile)
 *  - İş parçacığı bloke olma süreleri ve sayıları
 *  - Kilitlenme sıklığı ve kaynak çekişmesi sayısı
 */

void metrics_init(metrics_t *metrics);
void metrics_destroy(metrics_t *metrics);

void metrics_print(const metrics_t *metrics, const config_t *config,
                   double elapsed_sec, double cpu_time_sec);

void metrics_save_csv(const metrics_t *metrics, const config_t *config,
                      double elapsed_sec, double cpu_time_sec,
                      const char *filename);

#endif /* METRICS_H */
