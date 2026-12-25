#include "logger.h"
#include <time.h>
#include <stdio.h>

void log_event(const char *thread_id, const char *event, const char *buffer_name, int value) {
    struct timespec ts;
    clock_gettime(CLOCK_REALTIME, &ts);
    struct tm *tm_info = localtime(&ts.tv_sec);
    char time_str[32];
    strftime(time_str, sizeof(time_str), "%H:%M:%S", tm_info);
    printf("[%s.%03ld] %s: %s %s%s%d\n",
           time_str, ts.tv_nsec / 1000000,
           thread_id, event,
           buffer_name ? buffer_name : "",
           buffer_name ? " " : "",
           value);
}