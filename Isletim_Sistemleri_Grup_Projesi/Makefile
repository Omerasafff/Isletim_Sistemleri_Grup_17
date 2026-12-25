# İşletim Sistemleri Projesi - Makefile
# Derleyici ve bayraklar
CC = gcc
CFLAGS = -Wall -Wextra -std=c11 -D_POSIX_C_SOURCE=200809L -pthread -g -O2
LDFLAGS = -pthread

# Dizinler
SRC_DIR = src
BUILD_DIR = build
BIN_DIR = bin

# Kaynak ve hedef dosyalar
SOURCES = $(wildcard $(SRC_DIR)/*.c)
OBJECTS = $(patsubst $(SRC_DIR)/%.c,$(BUILD_DIR)/%.o,$(SOURCES))
TARGET = $(BIN_DIR)/producer_consumer

# Varsayılan hedef
all: $(TARGET)

# Bağlama
$(TARGET): $(OBJECTS) | $(BIN_DIR)
	$(CC) $(OBJECTS) -o $@ $(LDFLAGS)
	@echo "Derleme tamamlandı: $@"

# Nesne dosyalarını derle
$(BUILD_DIR)/%.o: $(SRC_DIR)/%.c | $(BUILD_DIR)
	$(CC) $(CFLAGS) -I$(SRC_DIR) -c $< -o $@

# Dizinleri oluştur
$(BUILD_DIR):
	mkdir -p $(BUILD_DIR)

$(BIN_DIR):
	mkdir -p $(BIN_DIR)

# Temizle
clean:
	rm -rf $(BUILD_DIR) $(BIN_DIR)

# Yeniden derle
rebuild: clean all

# Çalıştır (varsayılan config ile)
run: $(TARGET)
	@if [ -f config.txt ]; then \
		./$(TARGET) config.txt; \
	else \
		echo "config.txt bulunamadı. Örnek: make run CONFIG=config_exp1.txt"; \
	fi

# Belirli config ile çalıştır
run-config: $(TARGET)
	@if [ -n "$(CONFIG)" ]; then \
		./$(TARGET) $(CONFIG); \
	else \
		echo "Kullanım: make run-config CONFIG=config_dosyasi.txt"; \
	fi

# Tüm deneyleri çalıştır
run-all: $(TARGET)
	@for config in configs/exp*.txt; do \
		if [ -f "$$config" ]; then \
			echo "\n===== $$config çalıştırılıyor ====="; \
			./$(TARGET) "$$config"; \
		fi; \
	done

# Statik analiz
analyze:
	cppcheck --enable=all --std=c11 $(SRC_DIR)/

# Format
format:
	clang-format -i $(SRC_DIR)/*.c $(SRC_DIR)/*.h

# Phony targets
.PHONY: all clean rebuild run run-config run-all analyze format