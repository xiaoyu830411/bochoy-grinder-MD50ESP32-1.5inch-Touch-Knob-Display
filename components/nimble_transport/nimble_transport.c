#include "nimble_transport.h"

#include "esp_log.h"
#include "host/ble_hs.h"
#include "host/ble_hs_adv.h"
#include "nimble/nimble_port.h"
#include "nimble/nimble_port_freertos.h"
#include "os/os_mbuf.h"

#include <string.h>

static const char *tag = "bochoy_ble";

static int gap_event(struct ble_gap_event *event, void *arg);

static void post_event(nimble_transport_t *transport, const nimble_event_t *event)
{
    if (transport->events != NULL) {
        (void)xQueueSend(transport->events, event, 0);
    }
}

static void post_simple(nimble_transport_t *transport, nimble_event_type_t type,
                        int status)
{
    nimble_event_t event = {
        .type = type,
        .status = status,
        .characteristic = CRYSTAL_CHAR_COUNT,
    };
    post_event(transport, &event);
}

static crystal_characteristic_t characteristic_for_uuid(
    const nimble_transport_t *transport, const ble_uuid_t *uuid)
{
    for (uint8_t i = 0; i < CRYSTAL_CHAR_COUNT; ++i) {
        if (ble_uuid_cmp(uuid, &transport->characteristic_uuids[i].u) == 0) {
            return (crystal_characteristic_t)i;
        }
    }
    return CRYSTAL_CHAR_COUNT;
}

static crystal_characteristic_t characteristic_for_handle(
    const nimble_transport_t *transport, uint16_t handle)
{
    for (uint8_t i = 0; i < CRYSTAL_CHAR_COUNT; ++i) {
        if (transport->value_handles[i] == handle) {
            return (crystal_characteristic_t)i;
        }
    }
    return CRYSTAL_CHAR_COUNT;
}

static void finish_discovery(nimble_transport_t *transport)
{
    nimble_event_t event = {
        .type = NIMBLE_EVENT_DISCOVERY,
        .characteristic = CRYSTAL_CHAR_COUNT,
        .payload.discovery = {
            .service_found = transport->service_found,
            .characteristic_mask = transport->characteristic_mask,
            .notify_mask = transport->notify_mask,
            .ccc_mask = transport->ccc_mask,
        },
    };
    post_event(transport, &event);
}

static int descriptor_discovered(uint16_t connection_handle,
                                 const struct ble_gatt_error *error,
                                 uint16_t characteristic_value_handle,
                                 const struct ble_gatt_dsc *descriptor,
                                 void *arg);

static void discover_next_descriptor(nimble_transport_t *transport)
{
    while (transport->descriptor_index < CRYSTAL_CHAR_COUNT &&
           transport->value_handles[transport->descriptor_index] == 0) {
        ++transport->descriptor_index;
    }
    if (transport->descriptor_index >= CRYSTAL_CHAR_COUNT) {
        finish_discovery(transport);
        return;
    }

    const uint8_t index = transport->descriptor_index;
    uint16_t end = transport->service_end;
    for (uint8_t i = index + 1; i < CRYSTAL_CHAR_COUNT; ++i) {
        if (transport->definition_handles[i] != 0) {
            end = transport->definition_handles[i] - 1;
            break;
        }
    }
    const int result = ble_gattc_disc_all_dscs(
        transport->connection_handle, transport->value_handles[index] + 1, end,
        descriptor_discovered, transport);
    if (result != 0) {
        ++transport->descriptor_index;
        discover_next_descriptor(transport);
    }
}

static int descriptor_discovered(uint16_t connection_handle,
                                 const struct ble_gatt_error *error,
                                 uint16_t characteristic_value_handle,
                                 const struct ble_gatt_dsc *descriptor,
                                 void *arg)
{
    (void)connection_handle;
    (void)characteristic_value_handle;
    nimble_transport_t *transport = arg;
    if (error->status == 0 && descriptor != NULL &&
        ble_uuid_cmp(&descriptor->uuid.u, &transport->ccc_uuid.u) == 0) {
        const uint8_t index = transport->descriptor_index;
        transport->ccc_handles[index] = descriptor->handle;
        transport->ccc_mask |= 1u << index;
    }
    if (error->status == 0) {
        return 0;
    }
    ++transport->descriptor_index;
    discover_next_descriptor(transport);
    return 0;
}

static int characteristic_discovered(uint16_t connection_handle,
                                     const struct ble_gatt_error *error,
                                     const struct ble_gatt_chr *characteristic,
                                     void *arg)
{
    (void)connection_handle;
    nimble_transport_t *transport = arg;
    if (error->status == 0 && characteristic != NULL) {
        const crystal_characteristic_t index =
            characteristic_for_uuid(transport, &characteristic->uuid.u);
        if (index < CRYSTAL_CHAR_COUNT) {
            transport->characteristic_mask |= 1u << index;
            transport->value_handles[index] = characteristic->val_handle;
            transport->definition_handles[index] = characteristic->def_handle;
            if ((characteristic->properties & BLE_GATT_CHR_F_NOTIFY) != 0) {
                transport->notify_mask |= 1u << index;
            }
        }
        return 0;
    }
    transport->descriptor_index = 0;
    discover_next_descriptor(transport);
    return 0;
}

static int service_discovered(uint16_t connection_handle,
                              const struct ble_gatt_error *error,
                              const struct ble_gatt_svc *service, void *arg)
{
    nimble_transport_t *transport = arg;
    if (error->status == 0 && service != NULL) {
        transport->service_found = true;
        transport->service_start = service->start_handle;
        transport->service_end = service->end_handle;
        return 0;
    }
    if (transport->service_found) {
        const int result = ble_gattc_disc_all_chrs(
            connection_handle, transport->service_start, transport->service_end,
            characteristic_discovered, transport);
        if (result == 0) {
            return 0;
        }
    }
    finish_discovery(transport);
    return 0;
}

static int value_read(uint16_t connection_handle,
                      const struct ble_gatt_error *error,
                      struct ble_gatt_attr *attribute, void *arg)
{
    (void)connection_handle;
    nimble_transport_t *transport = arg;
    nimble_event_t event = {
        .type = NIMBLE_EVENT_READ_RESULT,
        .status = error->status,
        .characteristic = transport->pending_characteristic,
    };
    if (error->status == 0 && attribute != NULL && attribute->om != NULL) {
        event.payload.value.length = OS_MBUF_PKTLEN(attribute->om);
        const uint16_t copied = OS_MBUF_PKTLEN(attribute->om) > 2
                                    ? 2
                                    : OS_MBUF_PKTLEN(attribute->om);
        if (os_mbuf_copydata(attribute->om, 0, copied,
                             event.payload.value.data) != 0) {
            event.status = BLE_HS_EAPP;
            event.payload.value.length = 0;
        }
    }
    post_event(transport, &event);
    return 0;
}

static int subscription_written(uint16_t connection_handle,
                                const struct ble_gatt_error *error,
                                struct ble_gatt_attr *attribute, void *arg)
{
    (void)connection_handle;
    (void)attribute;
    nimble_transport_t *transport = arg;
    nimble_event_t event = {
        .type = NIMBLE_EVENT_SUBSCRIBE_RESULT,
        .status = error->status,
        .characteristic = transport->pending_characteristic,
    };
    post_event(transport, &event);
    return 0;
}

static int control_written(uint16_t connection_handle,
                           const struct ble_gatt_error *error,
                           struct ble_gatt_attr *attribute, void *arg)
{
    (void)connection_handle;
    (void)attribute;
    nimble_transport_t *transport = arg;
    nimble_event_t event = {
        .type = NIMBLE_EVENT_WRITE_RESULT,
        .status = error->status,
        .characteristic = transport->pending_characteristic,
    };
    post_event(transport, &event);
    return 0;
}

static void handle_advertisement(nimble_transport_t *transport,
                                 const struct ble_gap_disc_desc *description)
{
    struct ble_hs_adv_fields fields;
    if (ble_hs_adv_parse_fields(&fields, description->data,
                                description->length_data) != 0 ||
        fields.name == NULL || fields.name_len < 8 ||
        memcmp(fields.name, "CRYSTAL-", 8) != 0) {
        return;
    }
    nimble_event_t event = {
        .type = NIMBLE_EVENT_SCAN_RESULT,
        .characteristic = CRYSTAL_CHAR_COUNT,
    };
    memcpy(event.payload.scan.address, description->addr.val,
           GRINDER_SCAN_ADDRESS_SIZE);
    event.payload.scan.address_type = description->addr.type;
    event.payload.scan.rssi = description->rssi;
    const uint8_t name_length = fields.name_len < GRINDER_SCAN_NAME_CAPACITY - 1
                                    ? fields.name_len
                                    : GRINDER_SCAN_NAME_CAPACITY - 1;
    memcpy(event.payload.scan.name, fields.name, name_length);
    event.payload.scan.name[name_length] = '\0';
    post_event(transport, &event);
}

static int gap_event(struct ble_gap_event *event, void *arg)
{
    nimble_transport_t *transport = arg;
    switch (event->type) {
    case BLE_GAP_EVENT_DISC:
        handle_advertisement(transport, &event->disc);
        break;
    case BLE_GAP_EVENT_DISC_COMPLETE:
        transport->scanning = false;
        break;
    case BLE_GAP_EVENT_CONNECT:
        transport->connecting = false;
        transport->connect_pending = false;
        if (event->connect.status == 0) {
            transport->connection_handle = event->connect.conn_handle;
            post_simple(transport, NIMBLE_EVENT_CONNECTED, 0);
        } else {
            transport->connection_handle = BLE_HS_CONN_HANDLE_NONE;
            post_simple(transport, NIMBLE_EVENT_CONNECT_FAILED,
                        event->connect.status);
        }
        break;
    case BLE_GAP_EVENT_DISCONNECT:
        ESP_LOGW(tag, "GAP disconnect: handle=%u reason=0x%04x",
                 (unsigned)event->disconnect.conn.conn_handle,
                 (unsigned)event->disconnect.reason);
        transport->connection_handle = BLE_HS_CONN_HANDLE_NONE;
        post_simple(transport, NIMBLE_EVENT_DISCONNECTED,
                    event->disconnect.reason);
        break;
    case BLE_GAP_EVENT_NOTIFY_RX: {
        nimble_event_t notification = {
            .type = NIMBLE_EVENT_NOTIFY,
            .characteristic = characteristic_for_handle(
                transport, event->notify_rx.attr_handle),
        };
        if (notification.characteristic < CRYSTAL_CHAR_COUNT &&
            event->notify_rx.om != NULL) {
            notification.payload.value.length = OS_MBUF_PKTLEN(event->notify_rx.om);
            const uint16_t copied = notification.payload.value.length > 2
                                        ? 2
                                        : (uint16_t)notification.payload.value.length;
            if (os_mbuf_copydata(event->notify_rx.om, 0, copied,
                                 notification.payload.value.data) == 0) {
                post_event(transport, &notification);
            }
        }
        break;
    }
    default:
        break;
    }
    return 0;
}

static int start_scan_now(nimble_transport_t *transport)
{
    if (!transport->ready) {
        transport->scan_requested = true;
        return 0;
    }
    if (transport->scanning) {
        return 0;
    }
    struct ble_gap_disc_params parameters = {
        .passive = 0,
        .filter_duplicates = 0,
    };
    const int result = ble_gap_disc(transport->own_address_type, 0,
                                    &parameters, gap_event, transport);
    if (result == 0) {
        transport->scanning = true;
    }
    return result;
}

static int transport_start_scan(void *context)
{
    nimble_transport_t *transport = context;
    transport->scan_requested = true;
    return start_scan_now(transport);
}

static int transport_stop_scan(void *context)
{
    nimble_transport_t *transport = context;
    transport->scan_requested = false;
    if (!transport->scanning) {
        return 0;
    }
    const int result = ble_gap_disc_cancel();
    if (result == 0 || result == BLE_HS_EALREADY) {
        transport->scanning = false;
    }
    return result;
}

static int transport_connect(void *context, const uint8_t *address,
                             uint8_t address_type)
{
    nimble_transport_t *transport = context;
    memcpy(transport->requested_address.val, address, GRINDER_SCAN_ADDRESS_SIZE);
    transport->requested_address.type = address_type;
    if (!transport->ready) {
        transport->connect_pending = true;
        return 0;
    }
    if (transport->scanning) {
        (void)transport_stop_scan(transport);
    }
    const int result = ble_gap_connect(transport->own_address_type,
                                       &transport->requested_address, 10000,
                                       NULL, gap_event, transport);
    if (result == 0) {
        transport->connecting = true;
    } else {
        post_simple(transport, NIMBLE_EVENT_CONNECT_FAILED, result);
    }
    return result;
}

static int transport_disconnect(void *context)
{
    nimble_transport_t *transport = context;
    transport->connect_pending = false;
    if (transport->connection_handle != BLE_HS_CONN_HANDLE_NONE) {
        return ble_gap_terminate(transport->connection_handle, 0x13);
    }
    if (transport->connecting) {
        return ble_gap_conn_cancel();
    }
    return 0;
}

static int transport_discover(void *context)
{
    nimble_transport_t *transport = context;
    transport->service_found = false;
    transport->characteristic_mask = 0;
    transport->notify_mask = 0;
    transport->ccc_mask = 0;
    memset(transport->value_handles, 0, sizeof(transport->value_handles));
    memset(transport->definition_handles, 0,
           sizeof(transport->definition_handles));
    memset(transport->ccc_handles, 0, sizeof(transport->ccc_handles));
    if (transport->connection_handle == BLE_HS_CONN_HANDLE_NONE) {
        return BLE_HS_ENOTCONN;
    }
    const int result = ble_gattc_disc_svc_by_uuid(
        transport->connection_handle, &transport->service_uuid.u,
        service_discovered, transport);
    if (result != 0) {
        finish_discovery(transport);
    }
    return result;
}

static int transport_subscribe(void *context,
                               crystal_characteristic_t characteristic)
{
    nimble_transport_t *transport = context;
    static const uint8_t enable_notifications[] = {0x01, 0x00};
    if (characteristic >= CRYSTAL_CHAR_COUNT ||
        transport->ccc_handles[characteristic] == 0) {
        return BLE_HS_EINVAL;
    }
    transport->pending_characteristic = characteristic;
    const int result = ble_gattc_write_flat(
        transport->connection_handle, transport->ccc_handles[characteristic],
        enable_notifications, sizeof(enable_notifications),
        subscription_written, transport);
    if (result != 0) {
        nimble_event_t event = {
            .type = NIMBLE_EVENT_SUBSCRIBE_RESULT,
            .status = result,
            .characteristic = characteristic,
        };
        post_event(transport, &event);
    }
    return result;
}

static int transport_read(void *context, crystal_characteristic_t characteristic)
{
    nimble_transport_t *transport = context;
    if (characteristic >= CRYSTAL_CHAR_COUNT ||
        transport->value_handles[characteristic] == 0) {
        return BLE_HS_EINVAL;
    }
    transport->pending_characteristic = characteristic;
    const int result = ble_gattc_read(
        transport->connection_handle, transport->value_handles[characteristic],
        value_read, transport);
    if (result != 0) {
        nimble_event_t event = {
            .type = NIMBLE_EVENT_READ_RESULT,
            .status = result,
            .characteristic = characteristic,
        };
        post_event(transport, &event);
    }
    return result;
}

static int transport_write(void *context,
                           crystal_characteristic_t characteristic,
                           const uint8_t *data, size_t length)
{
    nimble_transport_t *transport = context;
    const bool writable = characteristic == CRYSTAL_CHAR_TF_ANGLE ||
                          characteristic == CRYSTAL_CHAR_BOOT_SIGN ||
                          characteristic == CRYSTAL_CHAR_MT_RPM ||
                          characteristic == CRYSTAL_CHAR_XD_RPM;
    if (!writable || data == NULL || length != CRYSTAL_PROTO_VALUE_SIZE ||
        transport->value_handles[characteristic] == 0) {
        return BLE_HS_EINVAL;
    }
    transport->pending_characteristic = characteristic;
    const int result = ble_gattc_write_flat(
        transport->connection_handle, transport->value_handles[characteristic],
        data, length, control_written, transport);
    if (result != 0) {
        nimble_event_t event = {
            .type = NIMBLE_EVENT_WRITE_RESULT,
            .status = result,
            .characteristic = characteristic,
        };
        post_event(transport, &event);
    }
    return result;
}

void nimble_transport_set_discovery(nimble_transport_t *transport,
                                    const char *name, const char *ip,
                                    uint32_t now_ms)
{
    uint8_t next[GATEWAY_DISCOVERY_PAYLOAD_CAPACITY];
    size_t next_length = 0;
    if (!gateway_discovery_encode(name, ip, GATEWAY_DISCOVERY_API_PORT,
                                  next, &next_length)) {
        return;
    }
    if (transport->discovery_payload_length == next_length &&
        memcmp(transport->discovery_payload, next, next_length) == 0) {
        return;
    }
    memcpy(transport->discovery_payload, next, next_length);
    transport->discovery_payload_length = next_length;
    transport->discovery_pending = true;
    transport->discovery_retry_at = now_ms;
}

static void update_discovery(nimble_transport_t *transport, uint32_t now_ms)
{
    if (!transport->ready || !transport->discovery_pending ||
        transport->discovery_payload_length == 0 ||
        (transport->discovery_retry_at != 0 &&
         (int32_t)(now_ms - transport->discovery_retry_at) < 0)) {
        return;
    }
    if (transport->discovery_active) {
        const int result = ble_gap_adv_stop();
        if (result != 0 && result != BLE_HS_EALREADY) {
            transport->discovery_retry_at = now_ms + 1000;
            ESP_LOGW(tag, "Discovery advertising stop failed: %d", result);
        } else {
            transport->discovery_active = false;
        }
        return;
    }

    int result = ble_gap_adv_set_data(
        transport->discovery_payload, (int)transport->discovery_payload_length);
    if (result != 0) {
        transport->discovery_retry_at = now_ms + 1000;
        ESP_LOGW(tag, "Discovery advertising data failed: %d", result);
        return;
    }
    const struct ble_gap_adv_params parameters = {
        .conn_mode = BLE_GAP_CONN_MODE_NON,
        .disc_mode = BLE_GAP_DISC_MODE_NON,
        .itvl_min = 1600,
        .itvl_max = 1600,
    };
    result = ble_gap_adv_start(transport->own_address_type, NULL, BLE_HS_FOREVER,
                               &parameters, NULL, NULL);
    if (result != 0) {
        transport->discovery_retry_at = now_ms + 1000;
        ESP_LOGW(tag, "Discovery advertising start failed: %d", result);
        return;
    }
    transport->discovery_active = true;
    transport->discovery_pending = false;
    transport->discovery_retry_at = 0;
}

static nimble_transport_t *sync_transport;

static void transport_sync(void)
{
    nimble_transport_t *transport = sync_transport;
    if (transport == NULL) {
        return;
    }
    if (ble_hs_id_infer_auto(0, &transport->own_address_type) != 0) {
        return;
    }
    transport->ready = true;
    transport->discovery_pending = true;
    transport->discovery_retry_at = 0;
    if (transport->connect_pending) {
        transport->connect_pending = false;
        (void)transport_connect(transport, transport->requested_address.val,
                                transport->requested_address.type);
    } else if (transport->scan_requested) {
        (void)start_scan_now(transport);
    }
}

static void transport_reset(int reason)
{
    (void)reason;
    if (sync_transport != NULL) {
        sync_transport->ready = false;
        sync_transport->discovery_active = false;
        sync_transport->discovery_pending = true;
        sync_transport->discovery_retry_at = 0;
        sync_transport->connection_handle = BLE_HS_CONN_HANDLE_NONE;
        sync_transport->connecting = false;
        sync_transport->scanning = false;
    }
}

static void host_task(void *parameter)
{
    (void)parameter;
    nimble_port_run();
}

int nimble_transport_init(nimble_transport_t *transport)
{
    memset(transport, 0, sizeof(*transport));
    transport->connection_handle = BLE_HS_CONN_HANDLE_NONE;
    transport->events = xQueueCreate(NIMBLE_TRANSPORT_EVENT_QUEUE_LENGTH,
                                     sizeof(nimble_event_t));
    if (transport->events == NULL) {
        return ESP_ERR_NO_MEM;
    }
    if (ble_uuid_from_str((ble_uuid_any_t *)&transport->service_uuid,
                          CRYSTAL_PROTO_SERVICE_UUID) != 0) {
        return ESP_ERR_INVALID_ARG;
    }
    for (uint8_t i = 0; i < CRYSTAL_CHAR_COUNT; ++i) {
        if (ble_uuid_from_str((ble_uuid_any_t *)&transport->characteristic_uuids[i],
                              crystal_proto_characteristic_uuid(i)) != 0) {
            return ESP_ERR_INVALID_ARG;
        }
    }
    transport->ccc_uuid = (ble_uuid16_t)BLE_UUID16_INIT(0x2902);
    sync_transport = transport;
    const esp_err_t result = nimble_port_init();
    if (result != ESP_OK) {
        return result;
    }
    ble_hs_cfg.sync_cb = transport_sync;
    ble_hs_cfg.reset_cb = transport_reset;
    nimble_port_freertos_init(host_task);
    return 0;
}

void nimble_transport_bind(nimble_transport_t *transport,
                           grinder_session_t *session,
                           crystal_device_t *device)
{
    transport->session = session;
    transport->device = device;
}

grinder_transport_t nimble_transport_interface(nimble_transport_t *transport)
{
    return (grinder_transport_t){
        .context = transport,
        .connect = transport_connect,
        .discover = transport_discover,
        .disconnect = transport_disconnect,
        .subscribe = transport_subscribe,
        .read = transport_read,
        .write = transport_write,
        .start_scan = transport_start_scan,
        .stop_scan = transport_stop_scan,
    };
}

void nimble_transport_process(nimble_transport_t *transport, uint32_t now_ms)
{
    nimble_event_t event;
    while (xQueueReceive(transport->events, &event, 0) == pdPASS) {
        if (event.type == NIMBLE_EVENT_SCAN_RESULT) {
            crystal_device_on_scan_result(transport->device, &event.payload.scan);
            continue;
        }
        switch (event.type) {
        case NIMBLE_EVENT_CONNECTED:
            grinder_session_on_connected(transport->session);
            break;
        case NIMBLE_EVENT_CONNECT_FAILED:
            grinder_session_on_connect_failed(transport->session, now_ms);
            break;
        case NIMBLE_EVENT_DISCONNECTED:
            grinder_session_on_disconnected(transport->session, now_ms);
            break;
        case NIMBLE_EVENT_DISCOVERY:
            grinder_session_on_discovery(
                transport->session, event.payload.discovery.service_found,
                event.payload.discovery.characteristic_mask,
                event.payload.discovery.notify_mask,
                event.payload.discovery.ccc_mask);
            break;
        case NIMBLE_EVENT_SUBSCRIBE_RESULT:
            grinder_session_on_subscribe(transport->session, event.characteristic,
                                         event.status == 0);
            break;
        case NIMBLE_EVENT_READ_RESULT:
            grinder_session_on_read(transport->session, event.characteristic,
                                    event.payload.value.data,
                                    event.payload.value.length,
                                    event.status == 0);
            break;
        case NIMBLE_EVENT_WRITE_RESULT:
            grinder_session_on_write(transport->session, event.characteristic,
                                     event.status == 0);
            break;
        case NIMBLE_EVENT_NOTIFY:
            grinder_session_on_notify(transport->session, event.characteristic,
                                      event.payload.value.data,
                                      event.payload.value.length);
            break;
        case NIMBLE_EVENT_SCAN_RESULT:
        default:
            break;
        }
    }
    update_discovery(transport, now_ms);
}
