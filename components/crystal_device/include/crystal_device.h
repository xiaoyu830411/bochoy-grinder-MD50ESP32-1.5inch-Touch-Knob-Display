#ifndef CRYSTAL_DEVICE_H
#define CRYSTAL_DEVICE_H

#include "grinder_device.h"
#include "grinder_session.h"

#define CRYSTAL_DEVICE_SCAN_CAPACITY 8
#define CRYSTAL_DEVICE_EVENT_CAPACITY 8

typedef struct {
    grinder_session_t *session;
    grinder_device_t device;
    grinder_scan_result_t scan_results[CRYSTAL_DEVICE_SCAN_CAPACITY];
    uint8_t scan_count;
    bool scanning;
    grinder_snapshot_t published_snapshot;
    grinder_device_event_t events[CRYSTAL_DEVICE_EVENT_CAPACITY];
    uint8_t event_head;
    uint8_t event_count;
    bool operation_event_pending;
    grinder_device_event_t operation_event;
} crystal_device_t;

void crystal_device_init(crystal_device_t *device, grinder_session_t *session);
void crystal_device_tick(crystal_device_t *device, uint32_t now_ms);
int crystal_device_start_scan(crystal_device_t *device);
void crystal_device_stop_scan(crystal_device_t *device);
uint8_t crystal_device_scan_count(const crystal_device_t *device);
bool crystal_device_scan_result(const crystal_device_t *device, uint8_t index,
                                grinder_scan_result_t *result);
int crystal_device_pair(crystal_device_t *device, uint8_t index);
void crystal_device_on_scan_result(crystal_device_t *device,
                                   const grinder_scan_result_t *result);

#endif
