#define _POSIX_C_SOURCE 200809L

#include "utils.h"
#include <stdio.h>
#include <string.h>
#include <ctype.h>
#include <time.h>
#include <pthread.h>

/* Log çıktılarının birbirine karışmasını önleyen global mutex */
static pthread_mutex_t g_log_mutex = PTHREAD_MUTEX_INITIALIZER;
static bool g_quiet_mode = false;

long long get_time_us(void) {
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (long long)ts.tv_sec * 1000000LL + ts.tv_nsec / 1000LL;
}

void sleep_ms(int ms, volatile sig_atomic_t *running) {
    if (ms <= 0) {
        return;
    }

    /*
     * Uzun uyku sürelerini 50 ms'lik parçalara bölerek çalışma bayrağını
     * kontrol eder; böylece süre dolduğunda veya SIGINT geldiğinde iş
     * parçacıkları gecikmeden sonlanır.
     */
    int remaining = ms;
    while (remaining > 0) {
        if (running && !(*running)) {
            break;
        }
        int chunk = (remaining > 50) ? 50 : remaining;
        struct timespec ts;
        ts.tv_sec = chunk / 1000;
        ts.tv_nsec = (chunk % 1000) * 1000000L;
        nanosleep(&ts, NULL);
        remaining -= chunk;
    }
}

void trim_str(char *str) {
    if (!str || *str == '\0') {
        return;
    }

    /* Baştaki boşlukları atla ve metni sola kaydır */
    char *start = str;
    while (*start && isspace((unsigned char)*start)) {
        start++;
    }

    if (start != str) {
        memmove(str, start, strlen(start) + 1);
    }

    /* Sondaki boşlukları temizle */
    size_t len = strlen(str);
    while (len > 0 && isspace((unsigned char)str[len - 1])) {
        str[--len] = '\0';
    }
}

void strip_inline_comment(char *str) {
    if (!str) {
        return;
    }

    /* '//' yorumunu bul ve kes */
    char *slash_comment = strstr(str, "//");
    if (slash_comment) {
        *slash_comment = '\0';
    }

    /* '#' yorumunu bul ve kes */
    char *hash_comment = strchr(str, '#');
    if (hash_comment) {
        *hash_comment = '\0';
    }
}

void logger_init(bool quiet_mode) {
    g_quiet_mode = quiet_mode;
}

void logger_destroy(void) {
    /* Statik olarak başlatılmış mutex için ek işlem gerekmez */
}

void log_event(const char *thread_id, const char *event, const char *resource, int value, bool has_value) {
    /* Sessiz modda yalnızca kilitlenme (deadlock) mesajlarını yazdır */
    if (g_quiet_mode && strstr(event, "DEADLOCK") == NULL && strstr(event, "Deadlock") == NULL) {
        return;
    }

    struct timespec ts;
    clock_gettime(CLOCK_REALTIME, &ts);

    /* localtime_r iş parçacığı güvenlidir (thread-safe) */
    struct tm tm_info;
    localtime_r(&ts.tv_sec, &tm_info);

    char time_str[16];
    strftime(time_str, sizeof(time_str), "%H:%M:%S", &tm_info);

    pthread_mutex_lock(&g_log_mutex);
    if (has_value && resource && resource[0] != '\0') {
        printf("[%s.%03ld] İş parçacığı %s: %s (%s, değer=%d)\n",
               time_str, ts.tv_nsec / 1000000L, thread_id, event, resource, value);
    } else if (resource && resource[0] != '\0') {
        printf("[%s.%03ld] İş parçacığı %s: %s (%s)\n",
               time_str, ts.tv_nsec / 1000000L, thread_id, event, resource);
    } else if (has_value) {
        printf("[%s.%03ld] İş parçacığı %s: %s (değer=%d)\n",
               time_str, ts.tv_nsec / 1000000L, thread_id, event, value);
    } else {
        printf("[%s.%03ld] İş parçacığı %s: %s\n",
               time_str, ts.tv_nsec / 1000000L, thread_id, event);
    }
    fflush(stdout);
    pthread_mutex_unlock(&g_log_mutex);
}
