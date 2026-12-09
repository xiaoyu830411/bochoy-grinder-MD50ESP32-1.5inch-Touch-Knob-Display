#ifndef NIMBLE_TRANSPORT_H
#define NIMBLE_TRANSPORT_H

#include "crystal_device.h"
#include "gateway_discovery.h"
#include "grinder_session.h"

#include "freertos/FreeRTOS.h"
#include "freertos/queue.h"
#include "host/ble_gap.h"
#include "host/ble_gatt.h"
#include "host/ble_uuid.h"

#define NIMBLE_TRANSPORT_EVENT_QUEUE_LENGTH 32

typedef enum {
    NIMBLE_EVENT_SCAN_RESULT = 0,
    NIMBLE_EVENT_CONNECTED,
    NIMBLE_EVENT_CONNECT_FAILED,
    NIMBLE_EVENT_DISCONNECTED,
    NIMBLE_EVENT_DISCOVERY,
    NIMBLE_EVENT_SUBSCRIBE_RESULT,
    NIMBLE_EVENT_READ_RESULT,
    NIMBLE_EVENT_NOTIFY,
    NIMBLE_EVENT_WRITE_RESULT
} nimble_event_type_t;

typedef struct {
    nimble_event_type_t type;
    int status;
    crystal_characteristic_t characteristic;
    union {
        grinder_scan_result_t scan;
        struct {
            bool service_found;
            uint32_t characteristic_mask;
            uint32_t notify_mask;
            uint32_t ccc_mask;
        } discovery;
        struct {
            uint8_t data[2];
            size_t length;
        } value;
    } payload;
} nimble_event_t;

typedef struct {
    QueueHandle_t events;
    grinder_session_t *session;
    crystal_device_t *device;
    uint8_t own_address_type;
    bool ready;
    uint8_t discovery_payload[GATEWAY_DISCOVERY_PAYLOAD_CAPACITY];
    size_t discovery_payload_length;
    bool discovery_pending;
    bool discovery_active;
    uint32_t discovery_retry_at;
    bool scan_requested;
    bool scanning;
    bool connect_pending;
    ble_addr_t requested_address;
    uint16_t connection_handle;
    bool connecting;
    ble_uuid128_t service_uuid;
    ble_uuid128_t characteristic_uuids[CRYSTAL_CHAR_COUNT];
    ble_uuid16_t ccc_uuid;
    uint16_t service_start;
    uint16_t service_end;
    bool service_found;
    uint32_t characteristic_mask;
    uint32_t notify_mask;
    uint32_t ccc_mask;
    uint16_t value_handles[CRYSTAL_CHAR_COUNT];
    uint16_t definition_handles[CRYSTAL_CHAR_COUNT];
    uint16_t ccc_handles[CRYSTAL_CHAR_COUNT];
    uint8_t descriptor_index;
    crystal_characteristic_t pending_characteristic;
} nimble_transport_t;

int nimble_transport_init(nimble_transport_t *transport);
void nimble_transport_bind(nimble_transport_t *transport,
                           grinder_session_t *session,
                           crystal_device_t *device);
grinder_transport_t nimble_transport_interface(nimble_transport_t *transport);
void nimble_transport_set_discovery(nimble_transport_t *transport,
                                    const char *name, const char *ip,
                                    uint32_t now_ms);
void nimble_transport_process(nimble_transport_t *transport, uint32_t now_ms);

#endif
