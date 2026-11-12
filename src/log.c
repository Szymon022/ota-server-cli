#include "log.h"
#include <stdio.h>

static LogLevel current_level = LOG_LEVEL_DEBUG;

void log_set_level(LogLevel level)
{
    current_level = level;
}

void log_write(LogLevel level, const char *tag, const char *fmt, ...)
{
    va_list args;
    va_start(args, fmt);

    FILE *out = (level == LOG_LEVEL_ERROR) ? stderr : stdout;

    fprintf(out, "[%s]: ", tag);
    vfprintf(out, fmt, args);
    va_end(args);
}
