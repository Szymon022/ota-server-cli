#ifndef LOG_H
#define LOG_H

#include <stdarg.h>

typedef enum {
    LOG_LEVEL_ERROR,
    LOG_LEVEL_DEBUG
} LogLevel;

void log_set_level(LogLevel level);
void log_write(LogLevel level, const char *tag, const char *fmt, ...);

#ifdef DEBUG
#   define LOG_E(fmt, ...) log_write(LOG_LEVEL_ERROR, LOG_TAG, fmt, ##__VA_ARGS__)
#   define LOG_D(fmt, ...) log_write(LOG_LEVEL_DEBUG, LOG_TAG, fmt, ##__VA_ARGS__)
#else 
#   define LOG_E(fmt, ...)
#   define LOG_D(fmt, ...)
#endif

#endif // LOG_H
