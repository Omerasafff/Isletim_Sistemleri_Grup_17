# Çoklu İş Parçacıklı Üretici–Tüketici ve Kilitlenme Tespit Sistemi

**Sakarya Üniversitesi – Bilgisayar Mühendisliği Bölümü**  
**2026–2027 Güz Dönemi İşletim Sistemleri Dersi Projesi**

## Grup Bilgileri

- **Grup Adı:** `Isletim_Sistemleri_Grup_Projesi`
- **Grup Üyesi 1 (Temsilci):** Ömer Asaf Aşkın – B241210096
- **Grup Üyesi 2:** Koray Çoruh – B241210080
- **Grup Üyesi 3:** Ömer Hamza Elmas – B241210048

## Proje Özeti

Bu proje, C dili (`C11`) ve POSIX Threads (`pthread`) kütüphanesi kullanılarak geliştirilmiş çoklu iş parçacıklı (multithreaded) sınırlı tampon (bounded buffer) üretici–tüketici, senkronizasyon, Bekleme Grafiği (Wait-for Graph) tabanlı kilitlenme (deadlock) / bloke iş parçacığı / kaynak çekişmesi tespiti ve performans analizi uygulamasıdır.

## Dizin Yapısı

```text
os-project-final/
├── Makefile
├── README.md
├── config.txt                  # Ödev yönergesindeki örnek yapılandırma (t:20)
├── configs/
│   ├── ornek_kisa.txt          # config.txt'nin 3 sn'lik ayrıntılı log örneği (t:3)
│   ├── exp1_low_load.txt       # Deney 1: Düşük yük (60 sn)
│   ├── exp2_high_load.txt      # Deney 2: Yüksek yük (60 sn)
│   ├── exp3_deadlock.txt       # Deney 3: Kilitlenme / zıt kilit sırası (60 sn)
│   ├── exp4_bottleneck.txt     # Deney 4: Darboğaz (60 sn)
│   └── exp5_cyclic.txt         # Deney 5: Döngüsel bağımlılık (60 sn)
├── src/
│   ├── main.c                  # Ana program ve yaşam döngüsü yönetimi
│   ├── producer.c              # Üretici iş parçacığı uygulaması
│   ├── consumer.c              # Tüketici ve tüketici-üretici iş parçacıkları
│   ├── buffer.c / buffer.h     # Sınırlı tampon ve mutex/cond senkronizasyonu
│   ├── deadlock.c / deadlock.h # Bekleme grafiği, döngüsel bekleme, bloke ve çekişme izleme
│   ├── config.c / config.h     # Yapılandırma dosyası ayrıştırıcısı
│   ├── metrics.c / metrics.h   # Verim, bekleme, bloke, CPU ve kilitlenme metrikleri
│   ├── thread.h                # İş parçacığı ortak arayüzü
│   └── common/
│       └── utils.c / utils.h   # Zamanlayıcı, metin yardımcıları ve thread-safe logger
├── output/
│   ├── terminal_output.txt     # Çalışan uygulamanın terminal çıktıları (örnek + 5 deney)
│   └── exp*_metrics.csv        # 5 deneyin 60 sn'lik performans metrik CSV dosyaları
└── docs/
    └── REPORT.pdf              # 6–10 sayfalık teknik rapor (kaynak kodsuz)
```

## Derleme ve Çalıştırma

```bash
# Projeyi derle (bin/producer_consumer oluşturur)
make

# Ödevdeki örnek yapılandırma (config.txt, 20 sn, ayrıntılı log) ile çalıştır
make run

# Kısa örnek (configs/ornek_kisa.txt, 3 sn, ayrıntılı log) ile çalıştır
make run-sample

# Belirli bir deney dosyası ile çalıştır
./bin/producer_consumer configs/exp1_low_load.txt

# Satır içi kilit/öğe loglarını gizleyip yalnızca izleme, kilitlenme ve özet çıktısıyla çalıştır
./bin/producer_consumer configs/exp3_deadlock.txt --quiet

# Tüm 5 deneyi sırayla çalıştır (her biri 60 saniye) ve CSV üret
make run-all

# Kısa örnek + 5 deneyin tamamını çalıştırıp output/terminal_output.txt dosyasını üret
make teslim-cikti

# Derleme çıktılarını temizle
make clean
```

## Yapılandırma Dosyası Formatı

Yapılandırma ayrıştırıcısı ödev yönergesindeki tüm sözdizimini ve satır içi `//` yorumlarını destekler:

```text
A[22]       // A tamponu boyutu
B[12]       // B tamponu boyutu
t:60        // Çalışma süresi (saniye)
deadlock:1  // (İsteğe bağlı uzantı) Deney 3 için zıt sıralı çift kilit modunu açar
P1>A        // P1 üreticisi A tamponuna üretir
A>C1        // C1 tüketicisi A tamponundan tüketir
B>C3>A      // C3 tüketicisi B'den tüketir ve işleyerek A'ya üretir
P1:2        // P1 her 2 ms'de bir üretir
C1:2        // C1 her 2 ms'de bir tüketir
C3:2        // C3 her 2 ms'de bir işler
```

> **Not (`deadlock:1` / `--deadlock`):** Normal modda `B>C3>A` gibi aracı iş parçacıkları kilitlenmeyi önlemek için kaynak tampon kilidini bırakıp hedef tampon kilidini ayrı alır. Deney 3'te ödev yönergesinin istediği *"A ve B tamponlarının kilitlerini zıt sırada alma"* senaryosunu tetiklemek için yapılandırma dosyasına `deadlock:1` satırı eklenebilir veya komut satırından `--deadlock` parametresi verilebilir.

## Kilitlenme, Bloke İş Parçacığı ve Kaynak Çekişmesi İzleme

Arka planda çalışan `deadlock_detector_thread` her **50 ms**'de bir Bekleme Grafiğini tarar:
- **Döngüsel Bekleme (Circular Wait):** Kilit tutma ve bekleme kenarları üzerinde döngü saptandığında döngü zincirini (`C1 -> C3 -> C1`), bloke iş parçacığı sayısını ve anlık Bekleme Grafiği tablosunu ekrana basar.
- **Bloke İş Parçacıkları ve Kaynak Çekişmesi:** Her **1 saniyede** bir, 1 saniyeden uzun süredir bloke olan iş parçacıklarını (bekledikleri tampon ve süreyle birlikte) ve aynı anda 2 veya daha fazla bekleyeni olan tamponları `[İZLEME ...]` satırıyla kullanıcıya bildirir.
