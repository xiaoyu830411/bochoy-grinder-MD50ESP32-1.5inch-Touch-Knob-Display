#include "crystal_device.h"
#include "host_test.h"

#include <string.h>

typedef struct {
    unsigned connect_calls;
    unsigned start_scan_calls;
    unsigned stop_scan_calls;
    unsigned disconnect_calls;
    unsigned read_calls;
    crystal_characteristic_t reads[16];
    unsigned write_calls;
    crystal_characteristic_t writes[8];
    uint8_t write_values[8][2];
    uint8_t address[GRINDER_SCAN_ADDRESS_SIZE];
    uint8_t address_type;
} fake_transport_t;

static int fake_connect(void *context, const uint8_t *address,
                        uint8_t address_type)
{
    fake_transport_t *fake = context;
    (void)address;
    (void)address_type;
    memcpy(fake->address, address, GRINDER_SCAN_ADDRESS_SIZE);
    fake->address_type = address_type;
    ++fake->connect_calls;
    return 0;
}

static int fake_start_scan(void *context)
{
    fake_transport_t *fake = context;
    ++fake->start_scan_calls;
    return 0;
}

static int fake_stop_scan(void *context)
{
    fake_transport_t *fake = context;
    ++fake->stop_scan_calls;
    return 0;
}

static int fake_disconnect(void *context)
{
    fake_transport_t *fake = context;
    ++fake->disconnect_calls;
    return 0;
}

static int fake_read(void *context, crystal_characteristic_t characteristic)
{
    fake_transport_t *fake = context;
    fake->reads[fake->read_calls++] = characteristic;
    return 0;
}

static int fake_write(void *context, crystal_characteristic_t characteristic,
                      const uint8_t *data, size_t length)
{
    fake_transport_t *fake = context;
    fake->writes[fake->write_calls] = characteristic;
    if (length == 2) {
        memcpy(fake->write_values[fake->write_calls], data, 2);
    }
    ++fake->write_calls;
    return 0;
}

static grinder_transport_t fake_transport_interface(fake_transport_t *fake)
{
    return (grinder_transport_t){
        .context = fake,
        .connect = fake_connect,
        .disconnect = fake_disconnect,
        .read = fake_read,
        .write = fake_write,
        .start_scan = fake_start_scan,
        .stop_scan = fake_stop_scan,
    };
}

static void scan_results_expose_real_identity_and_rssi_without_auto_connect(void)
{
    fake_transport_t fake;
    grinder_session_t session;
    crystal_device_t device;
    memset(&fake, 0, sizeof(fake));
    const grinder_transport_t transport = fake_transport_interface(&fake);
    grinder_session_init(&session, &transport, NULL, NULL);
    crystal_device_init(&device, &session);

    HOST_TEST_ASSERT_EQ_INT(0, crystal_device_start_scan(&device));
    const grinder_scan_result_t advertisement = {
        .address = {0xAA, 0xBB, 0xCC, 0xDD, 0xEE, 0xFF},
        .address_type = 1,
        .name = "CRYSTAL-AB12",
        .rssi = -61,
    };
    crystal_device_on_scan_result(&device, &advertisement);

    grinder_scan_result_t result;
    HOST_TEST_ASSERT_EQ_INT(1, fake.start_scan_calls);
    HOST_TEST_ASSERT_EQ_INT(1, crystal_device_scan_count(&device));
    HOST_TEST_ASSERT_TRUE(crystal_device_scan_result(&device, 0, &result));
    HOST_TEST_ASSERT_BYTES(advertisement.address, result.address, 6);
    HOST_TEST_ASSERT_EQ_INT(advertisement.address_type, result.address_type);
    HOST_TEST_ASSERT_STREQ(advertisement.name, result.name);
    HOST_TEST_ASSERT_EQ_INT(-61, result.rssi);
    HOST_TEST_ASSERT_EQ_INT(0, fake.connect_calls);
}

static void repeated_advertisements_update_rssi_instead_of_duplicating_identity(void)
{
    fake_transport_t fake;
    grinder_session_t session;
    crystal_device_t device;
    memset(&fake, 0, sizeof(fake));
    const grinder_transport_t transport = fake_transport_interface(&fake);
    grinder_session_init(&session, &transport, NULL, NULL);
    crystal_device_init(&device, &session);
    crystal_device_start_scan(&device);
    grinder_scan_result_t advertisement = {
        .address = {0xAA, 0xBB, 0xCC, 0xDD, 0xEE, 0xFF},
        .address_type = 1,
        .name = "CRYSTAL-AB12",
        .rssi = -80,
    };
    crystal_device_on_scan_result(&device, &advertisement);

    advertisement.rssi = -52;
    crystal_device_on_scan_result(&device, &advertisement);

    grinder_scan_result_t result;
    HOST_TEST_ASSERT_EQ_INT(1, crystal_device_scan_count(&device));
    HOST_TEST_ASSERT_TRUE(crystal_device_scan_result(&device, 0, &result));
    HOST_TEST_ASSERT_EQ_INT(-52, result.rssi);
}

static void explicit_pair_uses_the_selected_identity_and_stops_scanning(void)
{
    fake_transport_t fake;
    grinder_session_t session;
    crystal_device_t device;
    memset(&fake, 0, sizeof(fake));
    const grinder_transport_t transport = fake_transport_interface(&fake);
    grinder_session_init(&session, &transport, NULL, NULL);
    crystal_device_init(&device, &session);
    crystal_device_start_scan(&device);
    const grinder_scan_result_t advertisement = {
        .address = {0xAA, 0xBB, 0xCC, 0xDD, 0xEE, 0xFF},
        .address_type = 1,
        .name = "CRYSTAL-AB12",
        .rssi = -61,
    };
    crystal_device_on_scan_result(&device, &advertisement);

    HOST_TEST_ASSERT_EQ_INT(0, crystal_device_pair(&device, 0));

    HOST_TEST_ASSERT_EQ_INT(1, fake.stop_scan_calls);
    HOST_TEST_ASSERT_EQ_INT(1, fake.connect_calls);
    HOST_TEST_ASSERT_BYTES(advertisement.address, fake.address, 6);
    HOST_TEST_ASSERT_EQ_INT(advertisement.address_type, fake.address_type);
    HOST_TEST_ASSERT_STREQ(advertisement.name, session.target.name);
}

static void scanning_is_available_through_the_protocol_neutral_device_interface(void)
{
    fake_transport_t fake;
    grinder_session_t session;
    crystal_device_t device;
    memset(&fake, 0, sizeof(fake));
    const grinder_transport_t transport = fake_transport_interface(&fake);
    grinder_session_init(&session, &transport, NULL, NULL);
    crystal_device_init(&device, &session);

    HOST_TEST_ASSERT_EQ_INT(GRINDER_DEVICE_RESULT_OK,
                            grinder_device_start_scan(&device.device));
    const grinder_scan_result_t advertisement = {
        .address = {1, 2, 3, 4, 5, 6},
        .name = "CRYSTAL-0102",
        .rssi = -47,
    };
    crystal_device_on_scan_result(&device, &advertisement);

    grinder_scan_result_t result;
    HOST_TEST_ASSERT_EQ_INT(1, grinder_device_scan_count(&device.device));
    HOST_TEST_ASSERT_TRUE(grinder_device_scan_result(&device.device, 0, &result));
    HOST_TEST_ASSERT_STREQ(advertisement.name, result.name);
    HOST_TEST_ASSERT_EQ_INT(GRINDER_DEVICE_RESULT_OK,
                            grinder_device_pair(&device.device, 0));
    grinder_device_stop_scan(&device.device);
    HOST_TEST_ASSERT_EQ_INT(1, fake.connect_calls);
}

static void device_events_are_emitted_only_when_the_session_snapshot_changes(void)
{
    fake_transport_t fake;
    grinder_session_t session;
    crystal_device_t device;
    memset(&fake, 0, sizeof(fake));
    const grinder_transport_t transport = fake_transport_interface(&fake);
    grinder_session_init(&session, &transport, NULL, NULL);
    crystal_device_init(&device, &session);
    session.snapshot.connected = true;
    session.snapshot.activity = GRINDER_ACTIVITY_IDLE;

    crystal_device_tick(&device, 0);

    grinder_snapshot_t snapshot;
    grinder_device_event_t event;
    grinder_device_get_snapshot(&device.device, &snapshot);
    HOST_TEST_ASSERT_TRUE(snapshot.connected);
    HOST_TEST_ASSERT_EQ_INT(GRINDER_ACTIVITY_IDLE, snapshot.activity);
    HOST_TEST_ASSERT_TRUE(grinder_device_poll_event(&device.device, &event));
    HOST_TEST_ASSERT_EQ_INT(GRINDER_DEVICE_EVENT_SNAPSHOT_UPDATED, event.type);
    HOST_TEST_ASSERT_TRUE(!grinder_device_poll_event(&device.device, &event));
    crystal_device_tick(&device, 1);
    HOST_TEST_ASSERT_TRUE(!grinder_device_poll_event(&device.device, &event));
}

static void intentional_disconnect_is_forwarded_through_the_device_interface(void)
{
    const settings_grinder_t paired = {
        .address = {1, 2, 3, 4, 5, 6},
        .address_type = 1,
    };
    fake_transport_t fake;
    grinder_session_t session;
    crystal_device_t device;
    memset(&fake, 0, sizeof(fake));
    const grinder_transport_t transport = fake_transport_interface(&fake);
    grinder_session_init(&session, &transport, NULL, &paired);
    crystal_device_init(&device, &session);
    session.snapshot.connected = true;
    session.snapshot.activity = GRINDER_ACTIVITY_IDLE;
    crystal_device_tick(&device, 0);

    HOST_TEST_ASSERT_EQ_INT(GRINDER_DEVICE_RESULT_OK,
                            grinder_device_disconnect(&device.device));

    HOST_TEST_ASSERT_EQ_INT(1, fake.disconnect_calls);
    HOST_TEST_ASSERT_TRUE(session.intentional_disconnect);
}

static void known_device_reconnect_is_forwarded_through_the_device_interface(void)
{
    const settings_grinder_t paired = {
        .address = {1, 2, 3, 4, 5, 6},
        .address_type = 1,
    };
    fake_transport_t fake;
    grinder_session_t session;
    crystal_device_t device;
    memset(&fake, 0, sizeof(fake));
    const grinder_transport_t transport = fake_transport_interface(&fake);
    grinder_session_init(&session, &transport, NULL, &paired);
    crystal_device_init(&device, &session);
    grinder_session_request_disconnect(&session);
    grinder_session_on_disconnected(&session, 0);

    HOST_TEST_ASSERT_EQ_INT(GRINDER_DEVICE_RESULT_OK,
                            grinder_device_request_connect(&device.device));

    HOST_TEST_ASSERT_EQ_INT(2, fake.connect_calls);
    HOST_TEST_ASSERT_BYTES(paired.address, fake.address, 6);
    HOST_TEST_ASSERT_EQ_INT(paired.address_type, fake.address_type);
}

static void capabilities_use_the_crystal_protocol_ranges(void)
{
    fake_transport_t fake;
    grinder_session_t session;
    crystal_device_t device;
    memset(&fake, 0, sizeof(fake));
    const grinder_transport_t transport = fake_transport_interface(&fake);
    grinder_session_init(&session, &transport, NULL, NULL);
    crystal_device_init(&device, &session);

    grinder_capabilities_t capabilities;
    grinder_device_get_capabilities(&device.device, &capabilities);

    HOST_TEST_ASSERT_EQ_INT(0, capabilities.grind.minimum);
    HOST_TEST_ASSERT_EQ_INT(1500, capabilities.grind.maximum);
    HOST_TEST_ASSERT_EQ_INT(0, capabilities.motor.minimum);
    HOST_TEST_ASSERT_EQ_INT(1500, capabilities.motor.maximum);
    HOST_TEST_ASSERT_EQ_INT(0, capabilities.feed.minimum);
    HOST_TEST_ASSERT_EQ_INT(150, capabilities.feed.maximum);
}

static void public_set_params_enters_the_real_session_control_queue(void)
{
    fake_transport_t fake;
    grinder_session_t session;
    crystal_device_t device;
    memset(&fake, 0, sizeof(fake));
    const grinder_transport_t transport = fake_transport_interface(&fake);
    grinder_session_init(&session, &transport, NULL, NULL);
    crystal_device_init(&device, &session);
    session.phase = GRINDER_SESSION_CONNECTED;
    session.snapshot.connected = true;
    session.snapshot.activity = GRINDER_ACTIVITY_IDLE;
    session.snapshot.current_grind_valid = true;
    session.snapshot.motor_valid = true;
    session.snapshot.feed_valid = true;
    crystal_device_tick(&device, 0);
    grinder_device_event_t event;
    while (grinder_device_poll_event(&device.device, &event)) {
    }

    const grinder_params_t params = {.grind = 830, .motor = 1200, .feed = 88};
    HOST_TEST_ASSERT_EQ_INT(GRINDER_DEVICE_RESULT_OK,
                            grinder_device_set_params(&device.device, &params));

    HOST_TEST_ASSERT_EQ_INT(1, fake.read_calls);
    HOST_TEST_ASSERT_EQ_INT(CRYSTAL_CHAR_SYS_STATE, fake.reads[0]);
    HOST_TEST_ASSERT_EQ_INT(0, fake.write_calls);
}

static void operation_completion_is_published_even_when_snapshot_is_unchanged(void)
{
    fake_transport_t fake;
    grinder_session_t session;
    crystal_device_t device;
    memset(&fake, 0, sizeof(fake));
    const grinder_transport_t transport = fake_transport_interface(&fake);
    grinder_session_init(&session, &transport, NULL, NULL);
    crystal_device_init(&device, &session);
    session.phase = GRINDER_SESSION_CONNECTED;
    session.snapshot.connected = true;
    session.snapshot.activity = GRINDER_ACTIVITY_IDLE;
    session.snapshot.sys_state_valid = true;
    session.snapshot.sys_state = 0;
    crystal_device_tick(&device, 0);
    grinder_device_event_t event;
    while (grinder_device_poll_event(&device.device, &event)) {
    }

    grinder_session_start(&session);
    const uint8_t idle[] = {0, 0};
    grinder_session_on_read(&session, CRYSTAL_CHAR_SYS_STATE, idle, 2, true);
    grinder_session_on_write(&session, CRYSTAL_CHAR_BOOT_SIGN, true);
    crystal_device_tick(&device, 1);

    HOST_TEST_ASSERT_TRUE(grinder_device_poll_event(&device.device, &event));
    HOST_TEST_ASSERT_EQ_INT(GRINDER_DEVICE_EVENT_OPERATION_COMPLETED, event.type);
    HOST_TEST_ASSERT_EQ_INT(GRINDER_DEVICE_OPERATION_START, event.operation);
    HOST_TEST_ASSERT_EQ_INT(GRINDER_DEVICE_RESULT_OK, event.result);
    HOST_TEST_ASSERT_TRUE(!grinder_device_poll_event(&device.device, &event));
}

static void snapshot_flood_cannot_drop_an_unconsumed_operation_completion(void)
{
    fake_transport_t fake;
    grinder_session_t session;
    crystal_device_t device;
    memset(&fake, 0, sizeof(fake));
    const grinder_transport_t transport = fake_transport_interface(&fake);
    grinder_session_init(&session, &transport, NULL, NULL);
    crystal_device_init(&device, &session);
    session.phase = GRINDER_SESSION_CONNECTED;
    session.snapshot.connected = true;
    session.snapshot.activity = GRINDER_ACTIVITY_IDLE;
    crystal_device_tick(&device, 0);
    grinder_device_event_t event;
    while (grinder_device_poll_event(&device.device, &event)) {
    }
    grinder_session_start(&session);
    const uint8_t idle[] = {0, 0};
    grinder_session_on_read(&session, CRYSTAL_CHAR_SYS_STATE, idle, 2, true);
    grinder_session_on_write(&session, CRYSTAL_CHAR_BOOT_SIGN, true);
    crystal_device_tick(&device, 1);

    for (uint8_t i = 0; i < CRYSTAL_DEVICE_EVENT_CAPACITY; ++i) {
        session.snapshot.current_grind_valid = true;
        session.snapshot.current_grind = (uint16_t)(100 + i);
        crystal_device_tick(&device, 2 + i);
    }

    bool completion_found = false;
    while (grinder_device_poll_event(&device.device, &event)) {
        if (event.type == GRINDER_DEVICE_EVENT_OPERATION_COMPLETED &&
            event.operation == GRINDER_DEVICE_OPERATION_START &&
            event.result == GRINDER_DEVICE_RESULT_OK) {
            completion_found = true;
        }
    }
    HOST_TEST_ASSERT_TRUE(completion_found);
}

static void public_start_is_forwarded_to_the_real_session(void)
{
    fake_transport_t fake;
    grinder_session_t session;
    crystal_device_t device;
    memset(&fake, 0, sizeof(fake));
    const grinder_transport_t transport = fake_transport_interface(&fake);
    grinder_session_init(&session, &transport, NULL, NULL);
    crystal_device_init(&device, &session);
    session.phase = GRINDER_SESSION_CONNECTED;
    session.snapshot.connected = true;
    session.snapshot.activity = GRINDER_ACTIVITY_IDLE;
    crystal_device_tick(&device, 0);

    HOST_TEST_ASSERT_EQ_INT(GRINDER_DEVICE_RESULT_OK,
                            grinder_device_start(&device.device));
    HOST_TEST_ASSERT_EQ_INT(1, fake.read_calls);
    HOST_TEST_ASSERT_EQ_INT(CRYSTAL_CHAR_SYS_STATE, fake.reads[0]);
    HOST_TEST_ASSERT_EQ_INT(0, fake.write_calls);
}

static void public_stop_is_forwarded_to_the_real_session(void)
{
    fake_transport_t fake;
    grinder_session_t session;
    crystal_device_t device;
    memset(&fake, 0, sizeof(fake));
    const grinder_transport_t transport = fake_transport_interface(&fake);
    grinder_session_init(&session, &transport, NULL, NULL);
    crystal_device_init(&device, &session);
    session.phase = GRINDER_SESSION_CONNECTED;
    session.snapshot.connected = true;
    session.snapshot.activity = GRINDER_ACTIVITY_ACTIVE;
    crystal_device_tick(&device, 0);

    HOST_TEST_ASSERT_EQ_INT(GRINDER_DEVICE_RESULT_OK,
                            grinder_device_stop(&device.device));
    HOST_TEST_ASSERT_EQ_INT(0, fake.read_calls);
    HOST_TEST_ASSERT_EQ_INT(1, fake.write_calls);
    HOST_TEST_ASSERT_EQ_INT(CRYSTAL_CHAR_BOOT_SIGN, fake.writes[0]);
    const uint8_t stop[] = {0, 4};
    HOST_TEST_ASSERT_BYTES(stop, fake.write_values[0], 2);
}

int main(void)
{
    HOST_TEST_RUN(scan_results_expose_real_identity_and_rssi_without_auto_connect);
    HOST_TEST_RUN(repeated_advertisements_update_rssi_instead_of_duplicating_identity);
    HOST_TEST_RUN(explicit_pair_uses_the_selected_identity_and_stops_scanning);
    HOST_TEST_RUN(scanning_is_available_through_the_protocol_neutral_device_interface);
    HOST_TEST_RUN(device_events_are_emitted_only_when_the_session_snapshot_changes);
    HOST_TEST_RUN(intentional_disconnect_is_forwarded_through_the_device_interface);
    HOST_TEST_RUN(known_device_reconnect_is_forwarded_through_the_device_interface);
    HOST_TEST_RUN(capabilities_use_the_crystal_protocol_ranges);
    HOST_TEST_RUN(public_set_params_enters_the_real_session_control_queue);
    HOST_TEST_RUN(operation_completion_is_published_even_when_snapshot_is_unchanged);
    HOST_TEST_RUN(snapshot_flood_cannot_drop_an_unconsumed_operation_completion);
    HOST_TEST_RUN(public_start_is_forwarded_to_the_real_session);
    HOST_TEST_RUN(public_stop_is_forwarded_to_the_real_session);
    return host_test_report("crystal_device");
}
