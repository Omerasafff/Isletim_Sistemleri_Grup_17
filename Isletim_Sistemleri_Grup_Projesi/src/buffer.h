#ifndef BUFFER_H
#define BUFFER_H

#include "config.h"
#include <stdbool.h>
#include <time.h>

/* Tampon işlemleri */
bool buffer_init(buffer_t *buffer, const char *name, int capacity);
void buffer_destroy(buffer_t *buffer);

/* Eleman ekle (bloklayıcı) - üretici için */
bool buffer_put(buffer_t *buffer, int value, const char *thread_id, metrics_t *metrics, wait_graph_t *wg, int thread_idx);

/* Eleman çıkar (bloklayıcı) - tüketici için */
bool buffer_get(buffer_t *buffer, int *value, const char *thread_id, metrics_t *metrics, wait_graph_t *wg, int thread_idx);

/* Tampon durumları */
bool buffer_is_full(const buffer_t *buffer);
bool buffer_is_empty(const buffer_t *buffer);
int buffer_count(const buffer_t *buffer);
int buffer_capacity(const buffer_t *buffer);

/* Deadlock tespiti için bekleme grafiği işlemleri */
void wait_graph_init(wait_graph_t *wg);
void wait_graph_set_holding(wait_graph_t *wg, int thread_idx, int buffer_idx);
void wait_graph_clear_holding(wait_graph_t *wg, int thread_idx);
void wait_graph_set_waiting(wait_graph_t *wg, int thread_idx, int waiting_for_buffer);
void wait_graph_clear_waiting(wait_graph_t *wg, int thread_idx);
bool wait_graph_detect_deadlock(wait_graph_t *wg, int *deadlock_thread);
void wait_graph_print(wait_graph_t *wg);

#endif /* BUFFER_H */