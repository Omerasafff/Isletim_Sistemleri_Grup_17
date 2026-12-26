#define _POSIX_C_SOURCE 200809L

#include "deadlock.h"
#include "thread.h"
#include "common/utils.h"
#include <stdio.h>
#include <string.h>

/* Bir iş parçacığının "uzun süreli bloke" sayılması için eşik (1 saniye) */
#define LONG_BLOCK_THRESHOLD_US 1000000LL

/* Bloke/çekişme durum raporunun ekrana yazılma aralığı (ms) */
#define STATUS_REPORT_INTERVAL_MS 1000

void wait_graph_init(wait_graph_t *wg, const config_t *config) {
    memset(wg, 0, sizeof(wait_graph_t));
    pthread_mutex_init(&wg->graph_mutex, NULL);
    wg->node_count = config ? config->thread_count : 0;

    for (int i = 0; i < MAX_THREADS; i++) {
        wg->nodes[i].thread_idx = i;
        wg->nodes[i].holding_buffer = -1;
        wg->nodes[i].waiting_for_buffer = -1;
        wg->nodes[i].blocked = false;
        wg->nodes[i].wait_start_us = 0;
        wg->nodes[i].block_start_us = 0;
        wg->nodes[i].block_buffer = -1;
        if (config && i < config->thread_count) {
            snprintf(wg->nodes[i].thread_name, sizeof(wg->nodes[i].thread_name),
                     "%s", config->threads[i].id);
        } else {
            snprintf(wg->nodes[i].thread_name, sizeof(wg->nodes[i].thread_name), "T%d", i);
        }
    }
}

void wait_graph_destroy(wait_graph_t *wg) {
    pthread_mutex_destroy(&wg->graph_mutex);
}

void wait_graph_set_holding(wait_graph_t *wg, int thread_idx, int buffer_idx) {
    if (!wg || thread_idx < 0 || thread_idx >= MAX_THREADS) {
        return;
    }
    pthread_mutex_lock(&wg->graph_mutex);
    wg->nodes[thread_idx].holding_buffer = buffer_idx;
    if (thread_idx >= wg->node_count) {
        wg->node_count = thread_idx + 1;
    }
    pthread_mutex_unlock(&wg->graph_mutex);
}

void wait_graph_clear_holding(wait_graph_t *wg, int thread_idx) {
    if (!wg || thread_idx < 0 || thread_idx >= MAX_THREADS) {
        return;
    }
    pthread_mutex_lock(&wg->graph_mutex);
    wg->nodes[thread_idx].holding_buffer = -1;
    pthread_mutex_unlock(&wg->graph_mutex);
}

void wait_graph_set_waiting(wait_graph_t *wg, int thread_idx, int waiting_for_buffer) {
    if (!wg || thread_idx < 0 || thread_idx >= MAX_THREADS) {
        return;
    }
    pthread_mutex_lock(&wg->graph_mutex);
    wg->nodes[thread_idx].waiting_for_buffer = waiting_for_buffer;
    wg->nodes[thread_idx].blocked = true;
    wg->nodes[thread_idx].wait_start_us = get_time_us();
    if (thread_idx >= wg->node_count) {
        wg->node_count = thread_idx + 1;
    }
    pthread_mutex_unlock(&wg->graph_mutex);
}

void wait_graph_clear_waiting(wait_graph_t *wg, int thread_idx) {
    if (!wg || thread_idx < 0 || thread_idx >= MAX_THREADS) {
        return;
    }
    pthread_mutex_lock(&wg->graph_mutex);
    wg->nodes[thread_idx].waiting_for_buffer = -1;
    wg->nodes[thread_idx].blocked = false;
    wg->nodes[thread_idx].wait_start_us = 0;
    pthread_mutex_unlock(&wg->graph_mutex);
}

void wait_graph_begin_block(wait_graph_t *wg, int thread_idx, int buffer_idx) {
    if (!wg || thread_idx < 0 || thread_idx >= MAX_THREADS) {
        return;
    }
    pthread_mutex_lock(&wg->graph_mutex);
    /* Yalnızca bloke dönemi ilk başladığında zaman damgası al */
    if (wg->nodes[thread_idx].block_start_us == 0) {
        wg->nodes[thread_idx].block_start_us = get_time_us();
        wg->nodes[thread_idx].block_buffer = buffer_idx;
    }
    pthread_mutex_unlock(&wg->graph_mutex);
}

void wait_graph_end_block(wait_graph_t *wg, int thread_idx) {
    if (!wg || thread_idx < 0 || thread_idx >= MAX_THREADS) {
        return;
    }
    pthread_mutex_lock(&wg->graph_mutex);
    wg->nodes[thread_idx].block_start_us = 0;
    wg->nodes[thread_idx].block_buffer = -1;
    pthread_mutex_unlock(&wg->graph_mutex);
}

int wait_graph_report_status(wait_graph_t *wg, const config_t *config, int elapsed_sec) {
    if (!wg) {
        return 0;
    }

    char long_list[512];   /* Uzun süreli bloke iş parçacıkları listesi */
    char cont_list[256];   /* Çekişme yaşanan tamponlar listesi */
    size_t lo = 0;
    size_t co = 0;
    long_list[0] = '\0';
    cont_list[0] = '\0';

    int waiters_per_buf[MAX_BUFFERS] = {0};
    int blocked_total = 0;
    int long_blocked = 0;
    long long now = get_time_us();

    pthread_mutex_lock(&wg->graph_mutex);
    for (int i = 0; i < wg->node_count; i++) {
        const wait_node_t *n = &wg->nodes[i];
        long long since = 0;
        int buf = -1;

        /* Koşul değişkeni bloke dönemi (tampon dolu/boş) önceliklidir */
        if (n->block_start_us > 0) {
            since = n->block_start_us;
            buf = n->block_buffer;
        } else if (n->blocked && n->wait_start_us > 0) {
            /* Mutex kilidi beklemesi */
            since = n->wait_start_us;
            buf = n->waiting_for_buffer;
        }

        if (since == 0) {
            continue;
        }

        blocked_total++;
        if (buf >= 0 && buf < MAX_BUFFERS) {
            waiters_per_buf[buf]++;
        }

        /* Eşikten uzun süredir bloke olan iş parçacığını listeye ekle */
        if (now - since >= LONG_BLOCK_THRESHOLD_US) {
            long_blocked++;
            const char *bname = (config && buf >= 0 && buf < config->buffer_count)
                                    ? config->buffers[buf].name
                                    : "?";
            if (lo < sizeof(long_list) - 1) {
                int w = snprintf(long_list + lo, sizeof(long_list) - lo, "%s%s(%.1f sn, %s)",
                                 (long_blocked > 1) ? ", " : "", n->thread_name,
                                 (double)(now - since) / 1e6, bname);
                if (w > 0) {
                    lo += (size_t)w;
                    if (lo >= sizeof(long_list)) {
                        lo = sizeof(long_list) - 1;
                    }
                }
            }
        }
    }
    pthread_mutex_unlock(&wg->graph_mutex);

    /* Aynı tamponda 2 veya daha fazla bekleyen varsa kaynak çekişmesi vardır */
    int contended = 0;
    int buf_limit = config ? config->buffer_count : 0;
    for (int b = 0; b < buf_limit && b < MAX_BUFFERS; b++) {
        if (waiters_per_buf[b] >= 2) {
            contended++;
            if (co < sizeof(cont_list) - 1) {
                int w = snprintf(cont_list + co, sizeof(cont_list) - co, "%s%s(%d bekleyen)",
                                 (contended > 1) ? ", " : "", config->buffers[b].name,
                                 waiters_per_buf[b]);
                if (w > 0) {
                    co += (size_t)w;
                    if (co >= sizeof(cont_list)) {
                        co = sizeof(cont_list) - 1;
                    }
                }
            }
        }
    }

    /* Kayda değer bir durum yoksa ekrana yazma (log kirliliğini önler) */
    if (long_blocked == 0 && contended == 0) {
        return 0;
    }

    printf("[İZLEME %3d sn] Bloke: %d iş parçacığı | Uzun süreli bloke (>1 sn): %s | Kaynak çekişmesi: %s\n",
           elapsed_sec, blocked_total,
           long_blocked > 0 ? long_list : "yok",
           contended > 0 ? cont_list : "yok");
    fflush(stdout);
    return long_blocked;
}

/*
 * DFS tabanlı döngüsel bekleme (Circular Wait) tespiti.
 * Bir iş parçacığı (u), v iş parçacığının elinde tuttuğu tamponu bekliyorsa
 * bekleme grafiğinde u -> v yönlü kenarı vardır. Bu kenarlar üzerinde
 * döngü (cycle) bulunması kilitlenme (deadlock) anlamına gelir.
 */
bool wait_graph_detect_deadlock(wait_graph_t *wg, int *cycle_nodes, int *cycle_len) {
    if (!wg) {
        return false;
    }

    pthread_mutex_lock(&wg->graph_mutex);

    /* 0: ziyaret edilmedi, 1: mevcut DFS yolunda, 2: tamamlandı */
    int state[MAX_THREADS] = {0};
    int path[MAX_THREADS];
    bool found = false;

    for (int start = 0; start < wg->node_count && !found; start++) {
        if (state[start] != 0 || !wg->nodes[start].blocked) {
            continue;
        }

        int path_len = 0;
        int curr = start;

        /* Her düğümün en fazla bir beklenen tamponu olduğundan doğrudan zincir izlenir */
        while (curr >= 0 && curr < wg->node_count && wg->nodes[curr].blocked) {
            if (state[curr] == 2) {
                break;
            }
            if (state[curr] == 1) {
                /* Döngü tespit edildi! */
                found = true;
                if (cycle_nodes && cycle_len) {
                    int idx = 0;
                    int pos = 0;
                    while (pos < path_len && path[pos] != curr) {
                        pos++;
                    }
                    for (int k = pos; k < path_len; k++) {
                        cycle_nodes[idx++] = path[k];
                    }
                    *cycle_len = idx;
                }
                break;
            }

            state[curr] = 1;
            path[path_len++] = curr;

            int wait_buf = wg->nodes[curr].waiting_for_buffer;
            int holder = -1;
            if (wait_buf >= 0) {
                for (int j = 0; j < wg->node_count; j++) {
                    if (j != curr && wg->nodes[j].holding_buffer == wait_buf) {
                        holder = j;
                        break;
                    }
                }
            }
            curr = holder;
        }

        /* Ziyaret edilen düğümleri tamamlandı olarak işaretle */
        for (int k = 0; k < path_len; k++) {
            state[path[k]] = 2;
        }
    }

    pthread_mutex_unlock(&wg->graph_mutex);
    return found;
}

int wait_graph_check_contention(wait_graph_t *wg, int *blocked_count) {
    if (!wg) {
        return 0;
    }

    pthread_mutex_lock(&wg->graph_mutex);
    int waiters_per_buf[MAX_BUFFERS] = {0};
    int total_blocked = 0;

    for (int i = 0; i < wg->node_count; i++) {
        if (wg->nodes[i].blocked) {
            total_blocked++;
            int b = wg->nodes[i].waiting_for_buffer;
            if (b >= 0 && b < MAX_BUFFERS) {
                waiters_per_buf[b]++;
            }
        }
    }

    /* Aynı tampon üzerinde 2 veya daha fazla iş parçacığı bekliyorsa kaynak çekişmesi vardır */
    int contended_buffers = 0;
    for (int b = 0; b < MAX_BUFFERS; b++) {
        if (waiters_per_buf[b] >= 2) {
            contended_buffers++;
            wg->contention_events++;
        }
    }

    if (blocked_count) {
        *blocked_count = total_blocked;
    }

    pthread_mutex_unlock(&wg->graph_mutex);
    return contended_buffers;
}

void wait_graph_print(wait_graph_t *wg, const config_t *config) {
    if (!wg) {
        return;
    }

    pthread_mutex_lock(&wg->graph_mutex);
    printf("\n=== Bekleme Grafiği (Wait-for Graph) ===\n");
    int active_rows = 0;
    for (int i = 0; i < wg->node_count; i++) {
        if (wg->nodes[i].blocked || wg->nodes[i].holding_buffer >= 0) {
            active_rows++;
            printf("  %-6s: ", wg->nodes[i].thread_name);
            if (wg->nodes[i].holding_buffer >= 0) {
                const char *hname = (config && wg->nodes[i].holding_buffer < config->buffer_count)
                                        ? config->buffers[wg->nodes[i].holding_buffer].name
                                        : "?";
                printf("tutuyor=%s ", hname);
            }
            if (wg->nodes[i].blocked) {
                const char *wname = (config && wg->nodes[i].waiting_for_buffer >= 0 &&
                                     wg->nodes[i].waiting_for_buffer < config->buffer_count)
                                        ? config->buffers[wg->nodes[i].waiting_for_buffer].name
                                        : "?";
                printf("bekliyor=%s", wname);
            }
            printf("\n");
        }
    }
    if (active_rows == 0) {
        printf("  (Aktif kilit tutan veya bekleyen iş parçacığı yok)\n");
    }
    printf("========================================\n\n");
    pthread_mutex_unlock(&wg->graph_mutex);
}

void *deadlock_detector_thread(void *arg) {
    thread_args_t *args = (thread_args_t *)arg;
    const int check_interval_ms = 50; /* 50 ms'de bir kilitlenme ve çekişme kontrolü */
    int local_deadlocks = 0;
    bool prev_in_deadlock = false;
    int ms_since_report = 0;               /* Son durum raporundan bu yana geçen süre */
    long long detector_start_us = get_time_us();

    printf("[INFO] Kilitlenme (Deadlock) dedektörü başlatıldı (kontrol aralığı: %d ms)\n",
           check_interval_ms);

    while (*args->running) {
        sleep_ms(check_interval_ms, args->running);
        if (!(*args->running)) {
            break;
        }

        /* 1. Kaynak çekişmesi ve bloke iş parçacığı kontrolü */
        int blocked_cnt = 0;
        int contended = wait_graph_check_contention(args->wait_graph, &blocked_cnt);
        if (contended > 0 && args->metrics) {
            pthread_mutex_lock(&args->metrics->metrics_mutex);
            args->metrics->contention_count += contended;
            pthread_mutex_unlock(&args->metrics->metrics_mutex);
        }

        /* 2. Döngüsel bekleme (Circular Wait) kontrolü */
        int cycle_nodes[MAX_THREADS];
        int cycle_len = 0;
        bool has_deadlock = wait_graph_detect_deadlock(args->wait_graph, cycle_nodes, &cycle_len);

        if (has_deadlock && !prev_in_deadlock) {
            local_deadlocks++;
            prev_in_deadlock = true;

            if (args->metrics) {
                pthread_mutex_lock(&args->metrics->metrics_mutex);
                args->metrics->deadlock_count++;
                pthread_mutex_unlock(&args->metrics->metrics_mutex);
            }

            /* Döngü zincirini metin olarak oluştur (örn. C1 -> C3 -> C1) */
            char chain[256] = {0};
            size_t offset = 0;
            for (int i = 0; i < cycle_len && offset < sizeof(chain) - 16; i++) {
                const char *tname = args->config->threads[cycle_nodes[i]].id;
                offset += (size_t)snprintf(chain + offset, sizeof(chain) - offset, "%s -> ", tname);
            }
            if (cycle_len > 0 && offset < sizeof(chain) - 16) {
                snprintf(chain + offset, sizeof(chain) - offset, "%s",
                         args->config->threads[cycle_nodes[0]].id);
            }

            printf("\n!!! DEADLOCK TESPİT EDİLDİ !!! (Sayaç: %d | Bloke: %d | Döngü: %s)\n",
                   local_deadlocks, blocked_cnt, chain);
            wait_graph_print(args->wait_graph, args->config);
            log_event("DEADLOCK_DETECTOR", "DEADLOCK tespit edildi (Döngüsel Bekleme)", chain, local_deadlocks, true);
        } else if (!has_deadlock) {
            prev_in_deadlock = false;
        }

        /* 3. Her saniyede bir bloke iş parçacıkları ve kaynak çekişmesini kullanıcıya raporla */
        ms_since_report += check_interval_ms;
        if (ms_since_report >= STATUS_REPORT_INTERVAL_MS) {
            ms_since_report = 0;
            int elapsed_sec = (int)((get_time_us() - detector_start_us) / 1000000LL);
            wait_graph_report_status(args->wait_graph, args->config, elapsed_sec);
        }
    }

    printf("[INFO] Kilitlenme dedektörü sonlandı (toplam tespit: %d)\n", local_deadlocks);
    return NULL;
}
