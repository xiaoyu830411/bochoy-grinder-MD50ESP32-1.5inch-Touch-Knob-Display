#ifndef GRINDER_SESSION_H
#define GRINDER_SESSION_H

#include "crystal_proto.h"
#include "grinder_device.h"
#include "settings_store.h"

typedef struct {
    void *context;
    int (*connect)(void *context, const uint8_t *address,
                   uint8_t address_type);
    int (*discover)(void *context);
    int (*disconnect)(void *context);
    int (*subscribe)(void *context, crystal_characteristic_t characteristic);
    int (*read)(void *context, crystal_characteristic_t characteristic);
    int (*write)(void *context, crystal_characteristic_t characteristic,
                 const uint8_t *data, size_t length);
    int (*start_scan)(void *context);
    int (*stop_scan)(void *context);
} grinder_transport_t;

typedef enum {
    GRINDER_SESSION_IDLE = 0,
    GRINDER_SESSION_CONNECTING,
    GRINDER_SESSION_DISCOVERING,
    GRINDER_SESSION_SUBSCRIBING,
    GRINDER_SESSION_READING,
    GRINDER_SESSION_CONNECTED
} grinder_session_phase_t;

typedef struct {
    grinder_transport_t transport;
    settings_store_t *settings;
    grinder_session_phase_t phase;
    uint8_t subscription_index;
    uint8_t read_index;
    grinder_snapshot_t snapshot;
    settings_grinder_t target;
    bool has_target;
    bool target_paired;
    bool intentional_disconnect;
    bool reconnect_active;
    uint8_t reconnect_attempt;
    uint32_t reconnect_window_started;
    bool retry_pending;
    uint32_t retry_deadline;
    bool operation_timer_active;
    uint32_t operation_started;
    uint32_t characteristic_mask;
    uint32_t notify_mask;
    uint32_t ccc_mask;
    grinder_device_operation_t control_operation;
    grinder_params_t control_params;
    uint8_t control_step;
    bool operation_completion_pending;
    grinder_device_event_t operation_completion;
    bool verification_mismatch;
    bool verification_window_active;
    uint32_t verification_started;
} grinder_session_t;

void grinder_session_init(grinder_session_t *session,
                          const grinder_transport_t *transport,
                          settings_store_t *settings,
                          const settings_grinder_t *paired);
int grinder_session_pair(grinder_session_t *session,
                         const settings_grinder_t *grinder);
int grinder_session_reconnect(grinder_session_t *session);
void grinder_session_on_connected(grinder_session_t *session);
void grinder_session_on_discovery(grinder_session_t *session,
                                  bool service_found,
                                  uint32_t characteristic_mask,
                                  uint32_t notify_mask,
                                  uint32_t ccc_mask);
void grinder_session_on_subscribe(grinder_session_t *session,
                                  crystal_characteristic_t characteristic,
                                  bool success);
void grinder_session_on_read(grinder_session_t *session,
                             crystal_characteristic_t characteristic,
                             const uint8_t *data, size_t length,
                             bool success);
const grinder_snapshot_t *grinder_session_snapshot(
    const grinder_session_t *session);
void grinder_session_on_notify(grinder_session_t *session,
                               crystal_characteristic_t characteristic,
                               const uint8_t *data, size_t length);
void grinder_session_on_disconnected(grinder_session_t *session,
                                     uint32_t now_ms);
void grinder_session_tick(grinder_session_t *session, uint32_t now_ms);
void grinder_session_on_connect_failed(grinder_session_t *session,
                                       uint32_t now_ms);
int grinder_session_request_disconnect(grinder_session_t *session);
grinder_device_result_t grinder_session_set_params(
    grinder_session_t *session, const grinder_params_t *params);
grinder_device_result_t grinder_session_start(grinder_session_t *session);
grinder_device_result_t grinder_session_stop(grinder_session_t *session);
void grinder_session_on_write(grinder_session_t *session,
                              crystal_characteristic_t characteristic,
                              bool success);
bool grinder_session_take_operation_completion(
    grinder_session_t *session, grinder_device_event_t *event);

#endif
