#ifndef GRINDER_DEVICE_H
#define GRINDER_DEVICE_H

#include <stdbool.h>
#include <stdint.h>

#define GRINDER_SCAN_ADDRESS_SIZE 6
#define GRINDER_SCAN_NAME_CAPACITY 32

typedef struct {
    uint8_t address[GRINDER_SCAN_ADDRESS_SIZE];
    uint8_t address_type;
    char name[GRINDER_SCAN_NAME_CAPACITY];
    int8_t rssi;
} grinder_scan_result_t;

typedef enum {
    GRINDER_ACTIVITY_IDLE = 0,
    GRINDER_ACTIVITY_ACTIVE,
    /* Unknown and unrecognized states are never safe to start or synchronize. */
    GRINDER_ACTIVITY_UNKNOWN
} grinder_activity_t;

/* Values are valid only when their corresponding valid flag is true. */
typedef struct {
    bool connected;
    bool connecting;
    bool reconnecting;
    grinder_activity_t activity;
    bool sys_state_valid;
    uint16_t sys_state;
    bool current_grind_valid;
    uint16_t current_grind;
    bool target_grind_valid;
    uint16_t target_grind;
    bool motor_valid;
    uint16_t motor;
    bool feed_valid;
    uint16_t feed;
} grinder_snapshot_t;

typedef struct {
    int32_t minimum;
    int32_t maximum;
} grinder_range_t;

typedef struct {
    grinder_range_t grind;
    grinder_range_t motor;
    grinder_range_t feed;
} grinder_capabilities_t;

typedef struct {
    uint16_t grind;
    uint16_t motor;
    uint16_t feed;
} grinder_params_t;

typedef enum {
    GRINDER_DEVICE_EVENT_SNAPSHOT_UPDATED = 0,
    GRINDER_DEVICE_EVENT_OPERATION_COMPLETED,
    GRINDER_DEVICE_EVENT_OCCUPIED
} grinder_device_event_type_t;

typedef enum {
    GRINDER_DEVICE_OPERATION_NONE = 0,
    GRINDER_DEVICE_OPERATION_SET_PARAMS,
    GRINDER_DEVICE_OPERATION_START,
    GRINDER_DEVICE_OPERATION_STOP,
    GRINDER_DEVICE_OPERATION_CONNECT,
    GRINDER_DEVICE_OPERATION_DISCONNECT
} grinder_device_operation_t;

typedef enum {
    GRINDER_DEVICE_RESULT_OK = 0,
    GRINDER_DEVICE_RESULT_DISCONNECTED,
    GRINDER_DEVICE_RESULT_BUSY,
    GRINDER_DEVICE_RESULT_INVALID_ARGUMENT,
    GRINDER_DEVICE_RESULT_TIMEOUT,
    GRINDER_DEVICE_RESULT_FAILED,
    GRINDER_DEVICE_RESULT_OCCUPIED,
    GRINDER_DEVICE_RESULT_NOT_IDLE,
    GRINDER_DEVICE_RESULT_STATE_UNKNOWN
} grinder_device_result_t;

typedef struct {
    grinder_device_event_type_t type;
    grinder_device_operation_t operation;
    grinder_device_result_t result;
} grinder_device_event_t;

typedef struct grinder_device grinder_device_t;

typedef struct {
    void (*get_snapshot)(grinder_device_t *device, grinder_snapshot_t *snapshot);
    void (*get_capabilities)(grinder_device_t *device,
                             grinder_capabilities_t *capabilities);
    bool (*poll_event)(grinder_device_t *device, grinder_device_event_t *event);
    grinder_device_result_t (*set_params)(grinder_device_t *device,
                                          const grinder_params_t *params);
    grinder_device_result_t (*start)(grinder_device_t *device);
    grinder_device_result_t (*stop)(grinder_device_t *device);
    grinder_device_result_t (*request_connect)(grinder_device_t *device);
    grinder_device_result_t (*disconnect)(grinder_device_t *device);
    grinder_device_result_t (*start_scan)(grinder_device_t *device);
    void (*stop_scan)(grinder_device_t *device);
    uint8_t (*scan_count)(grinder_device_t *device);
    bool (*scan_result)(grinder_device_t *device, uint8_t index,
                        grinder_scan_result_t *result);
    grinder_device_result_t (*pair)(grinder_device_t *device, uint8_t index);
} grinder_device_ops_t;

struct grinder_device {
    void *context;
    const grinder_device_ops_t *ops;
};

/*
 * Operations are asynchronous: OK means accepted, not mechanically complete.
 * Completion arrives through poll_event; activity changes only through snapshots.
 */
void grinder_device_get_snapshot(grinder_device_t *device,
                                 grinder_snapshot_t *snapshot);
void grinder_device_get_capabilities(grinder_device_t *device,
                                     grinder_capabilities_t *capabilities);
bool grinder_device_poll_event(grinder_device_t *device,
                               grinder_device_event_t *event);
grinder_device_result_t grinder_device_set_params(
    grinder_device_t *device, const grinder_params_t *params);
grinder_device_result_t grinder_device_start(grinder_device_t *device);
grinder_device_result_t grinder_device_stop(grinder_device_t *device);
grinder_device_result_t grinder_device_request_connect(grinder_device_t *device);
grinder_device_result_t grinder_device_disconnect(grinder_device_t *device);
grinder_device_result_t grinder_device_start_scan(grinder_device_t *device);
void grinder_device_stop_scan(grinder_device_t *device);
uint8_t grinder_device_scan_count(grinder_device_t *device);
bool grinder_device_scan_result(grinder_device_t *device, uint8_t index,
                                grinder_scan_result_t *result);
grinder_device_result_t grinder_device_pair(grinder_device_t *device,
                                            uint8_t index);

#endif
