#ifndef DIAG_PERIODIC_H
#define DIAG_PERIODIC_H

#include <stdbool.h>
#include <stdint.h>

bool diag_periodic_due(uint32_t now_ms, uint32_t *last_run_ms,
                       uint32_t interval_ms);

#endif
