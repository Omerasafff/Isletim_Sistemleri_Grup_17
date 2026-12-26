#ifndef UTILS_H
#define UTILS_H

#include <stdbool.h>
#include <signal.h>

/*
 * Ortak Yardımcı Araçlar ve İş Parçacığı Güvenli Loglama Modülü
 *
 * Bu başlık dosyası; zaman ölçümü, kesilebilir milisaniye uyku,
 * metin temizleme ve çoklu iş parçacığı güvenli (thread-safe)
 * olay loglama fonksiyonlarının prototiplerini içerir.
 */

/* Monotonik saat üzerinden mikrosaniye cinsinden zaman damgası döndürür */
long long get_time_us(void);

/*
 * Belirtilen milisaniye kadar uyur; çalışma bayrağı (running) 0 olursa
 * beklemeden erken çıkış yapar (temiz sonlandırma için).
 */
void sleep_ms(int ms, volatile sig_atomic_t *running);

/* Satır başındaki ve sonundaki boşluk/yeni satır karakterlerini temizler */
void trim_str(char *str);

/* Satır içindeki '//' veya '#' yorum işaretinden sonrasını keser */
void strip_inline_comment(char *str);

/* Loglama alt sistemini başlatır ve kapatır */
void logger_init(bool quiet_mode);
void logger_destroy(void);

/*
 * İş parçacığı güvenli (thread-safe) olay loglama fonksiyonu.
 * Ödev gereksinimleri doğrultusunda üretim, tüketim, kilit alma/bırakma
 * ve kilitlenme (deadlock) olaylarını zaman damgasıyla kaydeder.
 */
void log_event(const char *thread_id, const char *event, const char *resource, int value, bool has_value);

#endif /* UTILS_H */
