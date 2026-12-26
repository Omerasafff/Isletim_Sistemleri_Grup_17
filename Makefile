# Sakarya Üniversitesi - İşletim Sistemleri Dersi Projesi (2026-2027 Güz)
# Makefile - Çoklu İş Parçacıklı Üretici-Tüketici ve Kilitlenme Tespit Sistemi

CC = gcc
# Not: -Werror bilinçli olarak kullanılmamıştır; farklı gcc sürümlerinde
# çıkabilecek yeni uyarılar derlemeyi durdurmasın diye uyarılar sadece gösterilir.
CFLAGS = -Wall -Wextra -std=c11 -D_POSIX_C_SOURCE=200809L -pthread -g -O2
LDFLAGS = -pthread

SRC_DIR = src
COMMON_DIR = $(SRC_DIR)/common
BUILD_DIR = build
BIN_DIR = bin
OUT_DIR = output

SOURCES = $(wildcard $(SRC_DIR)/*.c) $(wildcard $(COMMON_DIR)/*.c)
OBJECTS = $(patsubst $(SRC_DIR)/%.c,$(BUILD_DIR)/%.o,$(SOURCES))
TARGET = $(BIN_DIR)/producer_consumer

# Deney yapılandırma dosyaları (ödevdeki 5 deney, her biri 60 sn)
EXPERIMENTS = configs/exp1_low_load.txt configs/exp2_high_load.txt \
              configs/exp3_deadlock.txt configs/exp4_bottleneck.txt \
              configs/exp5_cyclic.txt

all: $(TARGET)

$(TARGET): $(OBJECTS) | $(BIN_DIR) $(OUT_DIR)
	$(CC) $(OBJECTS) -o $@ $(LDFLAGS)
	@echo "Derleme başarıyla tamamlandı: $@"

$(BUILD_DIR)/%.o: $(SRC_DIR)/%.c | $(BUILD_DIR)
	@mkdir -p $(dir $@)
	$(CC) $(CFLAGS) -I$(SRC_DIR) -c $< -o $@

$(BUILD_DIR):
	mkdir -p $(BUILD_DIR)

$(BIN_DIR):
	mkdir -p $(BIN_DIR)

$(OUT_DIR):
	mkdir -p $(OUT_DIR)

clean:
	rm -rf $(BUILD_DIR) $(BIN_DIR)

rebuild: clean all

# Ödevdeki örnek yapılandırma (t:20, ayrıntılı log)
run: $(TARGET)
	./$(TARGET) config.txt

# config.txt'nin 3 saniyelik kısa sürümü (ayrıntılı kilit/üretim/tüketim logu örneği)
run-sample: $(TARGET)
	./$(TARGET) configs/ornek_kisa.txt --csv $(OUT_DIR)/ornek_kisa_metrics.csv

run-config: $(TARGET)
	@if [ -n "$(CONFIG)" ]; then \
		./$(TARGET) $(CONFIG); \
	else \
		echo "Kullanım: make run-config CONFIG=configs/exp1_low_load.txt"; \
	fi

# 5 deneyi sırayla çalıştırır; her deneyin metrikleri output/<deney>_metrics.csv dosyasına yazılır
run-all: $(TARGET)
	@for cfg in $(EXPERIMENTS); do \
		name=$$(basename "$$cfg" .txt); \
		echo ""; \
		echo "==================================================================="; \
		echo "  $$cfg çalıştırılıyor (60 sn)"; \
		echo "==================================================================="; \
		./$(TARGET) "$$cfg" --quiet --csv "$(OUT_DIR)/$${name}_metrics.csv"; \
	done

# Teslim edilecek terminal çıktısını üretir (yaklaşık 5 dakika sürer):
# önce kısa örnek (ayrıntılı log), ardından 5 deneyin tamamı output/terminal_output.txt dosyasına yazılır
teslim-cikti: $(TARGET)
	@{ \
		echo "==================================================================="; \
		echo "  ÖRNEK ÇALIŞTIRMA: configs/ornek_kisa.txt (config.txt ile aynı, t:3)"; \
		echo "==================================================================="; \
		./$(TARGET) configs/ornek_kisa.txt --csv $(OUT_DIR)/ornek_kisa_metrics.csv; \
		$(MAKE) --no-print-directory run-all; \
	} 2>&1 | tee $(OUT_DIR)/terminal_output.txt

.PHONY: all clean rebuild run run-sample run-config run-all teslim-cikti
