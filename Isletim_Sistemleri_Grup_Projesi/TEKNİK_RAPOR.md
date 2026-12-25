# İşletim Sistemleri Dersi Projesi - Ara Teknik Rapor (~%67 Tamamlandı)

**Sakarya Üniversitesi - Bilgisayar Mühendisliği Bölümü**
**2026-2027 Güz Dönemi**

---

## a. Giriş

Bu proje, çoklu iş parçacıklı (multithreaded) sistemlerde üretici-tüketici (producer-consumer) probleminin çözümünü, senkronizasyon mekanizmalarının uygulanmasını, kilitlenme (deadlock) tespitini ve performans analizini kapsamaktadır. Proje C dilinde, POSIX threads (pthread) kütüphanesi kullanılarak geliştirilmektedir.

Projenin mevcut aşamasında temel mimari, yapılandırma ayrıştırıcısı, sınırlı tampon yönetimi, senkronizasyon mekanizmaları, iş parçacığı yönetimi, zaman damgalı loglama ve temel metrik toplama modülleri tamamlanmıştır. Kilitlenme tespit algoritması (DFS), CSV dışa aktarma ve ileri deney senaryoları final aşamasında tamamlanacaktır.

---

## b. Tasarım Yaklaşımı

### Genel Mimari

Sistem modüler bir yapıda tasarlanmıştır:

```
┌─────────────────────────────────────────────────────────────┐
│                      MAIN PROGRAM                           │
├─────────────────────────────────────────────────────────────┤
│  Config Parser  │  Thread Manager  │  Metrics Collector     │
├─────────────────────────────────────────────────────────────┤
│              BUFFER MANAGEMENT LAYER                        │
│  ┌─────────────┐  ┌─────────────┐  ┌─────────────────────┐  │
│  │  Buffer A   │  │  Buffer B   │  │  Wait Graph /       │  │
│  │ (Mutex+Cond)│  │ (Mutex+Cond)│  │  Deadlock (Planlı)  │  │
│  └─────────────┘  └─────────────┘  └─────────────────────┘  │
└─────────────────────────────────────────────────────────────┘
```

### Veri Yapıları

**Tampon (Buffer) Yapısı (Tamamlandı):**
- Döngülü dizi (circular array) implementasyonu
- `head` ve `tail` indisleri ile O(1) ekleme/çıkarma
- Her tamponun kendi mutex ve condition variable'ları

**İş Parçacığı Yapılandırması (Tamamlandı):**
- Üretici (Producer): Sadece veri üretir
- Tüketici (Consumer): Sadece veri tüketir
- Üretici-Tüketici (Producer-Consumer): Veri tüketip işleyerek yeni veri üretir

**Bekleme Grafiği (Wait Graph) (Altyapı Hazır, Algoritma Yapım Aşamasında):**
- Her iş parçacığı için `holding_buffer` ve `waiting_for_buffer` veri yapıları ve güncelleme fonksiyonları oluşturuldu.
- DFS tabanlı döngü tespiti final aşamasında eklenecektir.

---

## c. Senkronizasyon Tasarımı

### Kullanılan Senkronizasyon Primitifleri

1. **Mutex (Mutual Exclusion)**: Her tampon için bir `pthread_mutex_t` - kritik bölge koruması
2. **Condition Variables**:
   - `not_full`: Tampon doluysa üreticileri bekletir
   - `not_empty`: Tampon boşsa tüketicileri bekletir

### Senkronizasyon Protokolü

**Üretici (Producer):**
```
lock(buffer.mutex)
while (buffer.count == buffer.capacity):
    cond_wait(buffer.not_full, buffer.mutex)
buffer.data[tail] = value
tail = (tail + 1) % capacity
count++
signal(buffer.not_empty)
unlock(buffer.mutex)
```

**Tüketici (Consumer):**
```
lock(buffer.mutex)
while (buffer.count == 0):
    cond_wait(buffer.not_empty, buffer.mutex)
value = buffer.data[head]
head = (head + 1) % capacity
count--
signal(buffer.not_full)
unlock(buffer.mutex)
```

---

## d. Kilitlenme (Deadlock) Tespit Yöntemi *(Geliştirme Aşamasında)*

Sistemde kaynak tahsis grafiği yerine **bekleme grafiği (Wait-for Graph)** kullanılması planlanmıştır:
- `wait_node_t` ve `wait_graph_t` veri yapıları ile düğüm güncelleme fonksiyonları (`wait_graph_set_holding`, `wait_graph_set_waiting` vb.) kodlanmıştır.
- **Kalan İşler:** `wait_graph_detect_deadlock()` içinde DFS tabanlı döngü (cycle) tespit algoritmasının yazılması, `wait_graph_print()` çıktısının tamamlanması ve `deadlock_detector_thread` içinde periyodik kontrolün aktif edilmesi.

---

## e. Deneyler ve Performans Analizi *(Kısmen Hazır)*

- **Hazır Deney Dosyaları:**
  - `configs/exp1_low_load.txt` ve `configs/exp1_low_load_short.txt` (Düşük Yük testi)
  - `configs/exp2_high_load.txt` (Yüksek Yük testi)
- **Final Aşamasında Eklenecek Deneyler:**
  - Deney 3: Kilitlenme (Deadlock) senaryosu
  - Deney 4: Darboğaz (Bottleneck) senaryosu
  - Deney 5: Döngüsel Bağımlılık senaryosu
  - Metriklerin CSV olarak kaydedilmesi (`metrics_save_csv`) ve tüm deneylerin karşılaştırmalı tablo/grafik analizi

---

## f. Proje İlerleme Durumu

| Modül / Görev | Durum |
|---------------|-------|
| Proje iskeleti ve `Makefile` | Tamamlandı |
| Yapılandırma ayrıştırıcısı (`config.c/h`) | Tamamlandı |
| Zaman damgalı loglama (`logger.c/h`) | Tamamlandı |
| Sınırlı tampon ve Mutex/Cond senkronizasyonu (`buffer.c/h`) | Tamamlandı |
| Producer, Consumer, Producer-Consumer thread'leri (`thread.c/h`) | Tamamlandı |
| Temel konsol performans metrikleri (`metrics.c/h`) | Tamamlandı |
| Wait-Graph veri yapısı ve kayıt fonksiyonları | Tamamlandı |
| DFS tabanlı Deadlock tespiti ve grafik yazdırma | Planlandı (TODO) |
| CSV metrik dışa aktarma (`metrics_save_csv`) | Planlandı (TODO) |
| Deney 3, 4, 5 yapılandırmaları ve final performans raporu | Planlandı (TODO) |

### Derleme ve Çalıştırma

```bash
make
./bin/producer_consumer configs/exp1_low_load_short.txt
```
