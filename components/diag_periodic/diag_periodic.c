#include "diag_periodic.h"

bool diag_periodic_due(uint32_t now_ms, uint32_t *last_run_ms,
                       uint32_t interval_ms)
{
    if ((uint32_t)(now_ms - *last_run_ms) < interval_ms) {
        return false;
    }
    *last_run_ms = now_ms;
    return true;
}
