
#ifndef SYSTEM_INFO_H
#define SYSTEM_INFO_H

#include <stddef.h>
#include <stdint.h>

typedef struct
{
    uint8_t cpu_cores;
    uint8_t chip_revision;

    size_t flash_total_bytes;

    size_t psram_total_bytes;
    size_t psram_free_bytes;

    size_t heap_total_bytes;
    size_t heap_free_bytes;
    size_t heap_minimum_free_bytes;

    int64_t uptime_seconds;

} system_info_data_t;

void system_info_init(void);
void system_info_log(void);

/* Consulta os dados atuais do sistema */
void system_info_get(system_info_data_t *info);

#endif
