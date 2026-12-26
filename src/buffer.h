#ifndef BUFFER_H
#define BUFFER_H

#include "config.h"
#include "deadlock.h"
#include <stdbool.h>
#include <signal.h>

/*
 * Sınırlı (Bounded) Paylaşılan Tampon İşlemleri Modülü
 *
 * Mutex ve Koşul Değişkenleri (Condition Variables) ile karşılıklı
 * dışlama (mutual exclusion) ve güvenli üretici-tüketici veri aktarımı sağlar.
 */

/* Tampon durum sorgulama yardımcıları (kilit altındayken çağrılmalıdır) */
bool buffer_is_full(const buffer_t *buffer);
bool buffer_is_empty(const buffer_t *buffer);
int buffer_count(const buffer_t *buffer);
int buffer_capacity(const buffer_t *buffer);

/*
 * Tampona eleman ekler (üreticiler için).
 * Tampon doluysa yer açılana veya *running == 0 olana kadar bloke olur.
 */
bool buffer_put(buffer_t *buffer, int value, const char *thread_id,
                metrics_t *metrics, wait_graph_t *wg, int thread_idx,
                volatile sig_atomic_t *running);

/*
 * Tampondan eleman çıkarır (tüketiciler için).
 * Tampon boşsa veri gelene veya *running == 0 olana kadar bloke olur.
 */
bool buffer_get(buffer_t *buffer, int *value, const char *thread_id,
                metrics_t *metrics, wait_graph_t *wg, int thread_idx,
                volatile sig_atomic_t *running);

/*
 * Deney 3 (Kilitlenme) için zıt sırada iki tampon kilidi alan transfer fonksiyonu.
 * Kaynak tampon kilidini tutarken hedef tampon kilidini bekler; döngüsel
 * bekleme (circular wait) oluştuğunda deadlock dedektörü bunu tespit eder,
 * ardından zaman aşımı ile kurtarma (recovery) yaparak deneye devam eder.
 */
bool buffer_transfer_deadlock_prone(buffer_t *consume_buf, buffer_t *produce_buf,
                                    int *consumed_val, int *produced_val,
                                    const char *thread_id, metrics_t *metrics,
                                    wait_graph_t *wg, int thread_idx,
                                    volatile sig_atomic_t *running);

/* Kapanışta bekleyen tüm iş parçacıklarını uyandırır */
void buffer_broadcast_all(config_t *config);

#endif /* BUFFER_H */
