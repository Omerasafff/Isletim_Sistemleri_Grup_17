#ifndef LOGGER_H
#define LOGGER_H

#include <stdio.h>

/* Loglama fonksiyonu - ortak kullanım için */
void log_event(const char *thread_id, const char *event, const char *buffer_name, int value);

#endif /* LOGGER_H */