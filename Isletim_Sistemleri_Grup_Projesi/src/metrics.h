#ifndef METRICS_H
#define METRICS_H

#include "config.h"

/* Metrikleri başlat */
void metrics_init(metrics_t *metrics);

/* Metrikleri yazdır */
void metrics_print(const metrics_t *metrics, const config_t *config, double elapsed_sec);

/* Metrikleri dosyaya kaydet */
void metrics_save_csv(const metrics_t *metrics, const config_t *config, double elapsed_sec, const char *filename);

#endif /* METRICS_H */