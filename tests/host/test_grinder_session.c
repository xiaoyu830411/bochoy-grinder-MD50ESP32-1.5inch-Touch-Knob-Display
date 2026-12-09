#include "grinder_session.h"
#include "host_test.h"

#include <string.h>

typedef struct {
    bool grinder_present;
    uint8_t grinder_data[128];
    size_t grinder_size;
    char grinder_key[24];
    unsigned grinder_writes;
    bool fail_writes;
} paired_storage_t;

static recipe_storage_result_t paired_storage_read(
    void *context, const char *key, void *output, size_t capacity,
    size_t *actual_size)
{
    paired_storage_t *storage = context;
    if (!storage->grinder_present ||
        strcmp(key, storage->grinder_key) != 0) {
        return RECIPE_STORAGE_NOT_FOUND;
    }
    if (storage->grinder_size > capacity) {
        return RECIPE_STORAGE_ERROR;
    }
    memcpy(output, storage->grinder_data, storage->grinder_size);
    *actual_size = storage->grinder_size;
    return RECIPE_STORAGE_OK;
}

static recipe_storage_result_t paired_storage_write(
    void *context, const char *key, const void *data, size_t size)
{
    paired_storage_t *storage = context;
    if (storage->fail_writes || size > sizeof(storage->grinder_data) ||
        strlen(key) >= sizeof(storage->grinder_key)) {
        return RECIPE_STORAGE_ERROR;
    }
    ++storage->grinder_writes;
    storage->grinder_present = true;
    storage->grinder_size = size;
    memcpy(storage->grinder_data, data, size);
    strcpy(storage->grinder_key, key);
    return RECIPE_STORAGE_OK;
}

typedef struct {
    unsigned connect_calls;
    unsigned discover_calls;
    unsigned disconnect_calls;
    unsigned subscribe_calls;
    crystal_characteristic_t subscriptions[5];
    unsigned read_calls;
    crystal_characteristic_t reads[32];
    unsigned write_calls;
    crystal_characteristic_t writes[16];
    uint8_t write_values[16][2];
    uint8_t address[SETTINGS_GRINDER_ADDRESS_SIZE];
    uint8_t address_type;
} fake_transport_t;

static int fake_connect(void *context, const uint8_t *address,
                        uint8_t address_type)
{
    fake_transport_t *fake = context;
    ++fake->connect_calls;
    memcpy(fake->address, address, SETTINGS_GRINDER_ADDRESS_SIZE);
    fake->address_type = address_type;
    return 0;
}

static int fake_discover(void *context)
{
    fake_transport_t *fake = context;
    ++fake->discover_calls;
    return 0;
}

static int fake_disconnect(void *context)
{
    fake_transport_t *fake = context;
    ++fake->disconnect_calls;
    return 0;
}

static int fake_subscribe(void *context,
                          crystal_characteristic_t characteristic)
{
    fake_transport_t *fake = context;
    fake->subscriptions[fake->subscribe_calls++] = characteristic;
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
        .discover = fake_discover,
        .disconnect = fake_disconnect,
        .subscribe = fake_subscribe,
        .read = fake_read,
        .write = fake_write,
    };
}

static void paired_device_automatically_connects_to_its_saved_address(void)
{
    fake_transport_t fake;
    grinder_session_t session;
    const settings_grinder_t paired = {
        .address = {0x12, 0x34, 0x56, 0x78, 0x9A, 0xBC},
        .address_type = 1,
        .name = "CRYSTAL-E57C",
    };
    const grinder_transport_t transport = fake_transport_interface(&fake);

    memset(&fake, 0, sizeof(fake));
    grinder_session_init(&session, &transport, NULL, &paired);

    HOST_TEST_ASSERT_EQ_INT(1, fake.connect_calls);
    HOST_TEST_ASSERT_BYTES(paired.address, fake.address,
                           SETTINGS_GRINDER_ADDRESS_SIZE);
    HOST_TEST_ASSERT_EQ_INT(paired.address_type, fake.address_type);
}

static void new_device_connects_only_after_explicit_pair_request(void)
{
    fake_transport_t fake;
    grinder_session_t session;
    const settings_grinder_t candidate = {
        .address = {0xAA, 0xBB, 0xCC, 0xDD, 0xEE, 0xFF},
        .address_type = 0,
        .name = "CRYSTAL-AB12",
    };
    const grinder_transport_t transport = fake_transport_interface(&fake);

    memset(&fake, 0, sizeof(fake));
    grinder_session_init(&session, &transport, NULL, NULL);
    HOST_TEST_ASSERT_EQ_INT(0, fake.connect_calls);

    HOST_TEST_ASSERT_EQ_INT(0, grinder_session_pair(&session, &candidate));
    HOST_TEST_ASSERT_EQ_INT(1, fake.connect_calls);
    HOST_TEST_ASSERT_BYTES(candidate.address, fake.address,
                           SETTINGS_GRINDER_ADDRESS_SIZE);
    HOST_TEST_ASSERT_EQ_INT(candidate.address_type, fake.address_type);
    HOST_TEST_ASSERT_TRUE(grinder_session_snapshot(&session)->connecting);
    HOST_TEST_ASSERT_TRUE(!grinder_session_snapshot(&session)->connected);
}

static void connected_link_starts_crystal_service_discovery(void)
{
    fake_transport_t fake;
    grinder_session_t session;
    const settings_grinder_t paired = {
        .address = {0x12, 0x34, 0x56, 0x78, 0x9A, 0xBC},
        .address_type = 1,
    };
    const grinder_transport_t transport = fake_transport_interface(&fake);

    memset(&fake, 0, sizeof(fake));
    grinder_session_init(&session, &transport, NULL, &paired);
    grinder_session_on_connected(&session);

    HOST_TEST_ASSERT_EQ_INT(1, fake.discover_calls);
}

static void subscriptions_follow_the_ios_validated_order_one_at_a_time(void)
{
    static const crystal_characteristic_t expected[] = {
        CRYSTAL_CHAR_SYS_STATE,
        CRYSTAL_CHAR_SERVO_ANGLE,
        CRYSTAL_CHAR_MT_RPM,
        CRYSTAL_CHAR_TF_ANGLE,
        CRYSTAL_CHAR_XD_RPM,
    };
    fake_transport_t fake;
    grinder_session_t session;
    const settings_grinder_t paired = {
        .address = {0x12, 0x34, 0x56, 0x78, 0x9A, 0xBC},
        .address_type = 1,
    };
    const grinder_transport_t transport = fake_transport_interface(&fake);
    const uint32_t all = (1u << CRYSTAL_CHAR_COUNT) - 1u;

    memset(&fake, 0, sizeof(fake));
    grinder_session_init(&session, &transport, NULL, &paired);
    grinder_session_on_connected(&session);
    grinder_session_on_discovery(&session, true, all, all, all);

    for (size_t i = 0; i < 5; ++i) {
        HOST_TEST_ASSERT_EQ_INT(i + 1, fake.subscribe_calls);
        if (i < fake.subscribe_calls) {
            HOST_TEST_ASSERT_EQ_INT(expected[i], fake.subscriptions[i]);
        }
        grinder_session_on_subscribe(&session, expected[i], true);
    }
}

static void initial_reads_follow_the_ios_validated_order_one_at_a_time(void)
{
    static const crystal_characteristic_t subscriptions[] = {
        CRYSTAL_CHAR_SYS_STATE,
        CRYSTAL_CHAR_SERVO_ANGLE,
        CRYSTAL_CHAR_MT_RPM,
        CRYSTAL_CHAR_TF_ANGLE,
        CRYSTAL_CHAR_XD_RPM,
    };
    static const crystal_characteristic_t expected_reads[] = {
        CRYSTAL_CHAR_SYS_STATE,
        CRYSTAL_CHAR_SERVO_ANGLE,
        CRYSTAL_CHAR_TF_ANGLE,
        CRYSTAL_CHAR_MT_RPM,
        CRYSTAL_CHAR_XD_RPM,
    };
    const uint8_t idle[] = {0, 0};
    fake_transport_t fake;
    grinder_session_t session;
    const settings_grinder_t paired = {
        .address = {0x12, 0x34, 0x56, 0x78, 0x9A, 0xBC},
        .address_type = 1,
    };
    const grinder_transport_t transport = fake_transport_interface(&fake);
    const uint32_t all = (1u << CRYSTAL_CHAR_COUNT) - 1u;

    memset(&fake, 0, sizeof(fake));
    grinder_session_init(&session, &transport, NULL, &paired);
    grinder_session_on_connected(&session);
    grinder_session_on_discovery(&session, true, all, all, all);
    for (size_t i = 0; i < 5; ++i) {
        grinder_session_on_subscribe(&session, subscriptions[i], true);
    }

    for (size_t i = 0; i < 5; ++i) {
        HOST_TEST_ASSERT_EQ_INT(i + 1, fake.read_calls);
        if (i < fake.read_calls) {
            HOST_TEST_ASSERT_EQ_INT(expected_reads[i], fake.reads[i]);
        }
        grinder_session_on_read(&session, expected_reads[i], idle,
                                sizeof(idle), true);
    }
}

static void successful_initial_reads_publish_the_connected_snapshot(void)
{
    static const crystal_characteristic_t subscriptions[] = {
        CRYSTAL_CHAR_SYS_STATE, CRYSTAL_CHAR_SERVO_ANGLE,
        CRYSTAL_CHAR_MT_RPM, CRYSTAL_CHAR_TF_ANGLE, CRYSTAL_CHAR_XD_RPM,
    };
    static const crystal_characteristic_t reads[] = {
        CRYSTAL_CHAR_SYS_STATE, CRYSTAL_CHAR_SERVO_ANGLE,
        CRYSTAL_CHAR_TF_ANGLE, CRYSTAL_CHAR_MT_RPM, CRYSTAL_CHAR_XD_RPM,
    };
    static const uint8_t values[][2] = {
        {0x00, 0x00}, {0x03, 0x3E}, {0x02, 0xA8}, {0x03, 0x20}, {0x00, 0x14},
    };
    fake_transport_t fake;
    grinder_session_t session;
    const settings_grinder_t paired = {
        .address = {0x12, 0x34, 0x56, 0x78, 0x9A, 0xBC},
        .address_type = 1,
    };
    const grinder_transport_t transport = fake_transport_interface(&fake);
    const uint32_t all = (1u << CRYSTAL_CHAR_COUNT) - 1u;

    memset(&fake, 0, sizeof(fake));
    grinder_session_init(&session, &transport, NULL, &paired);
    grinder_session_on_connected(&session);
    grinder_session_on_discovery(&session, true, all, all, all);
    for (size_t i = 0; i < 5; ++i) {
        grinder_session_on_subscribe(&session, subscriptions[i], true);
    }
    for (size_t i = 0; i < 5; ++i) {
        grinder_session_on_read(&session, reads[i], values[i], 2, true);
    }

    const grinder_snapshot_t *snapshot = grinder_session_snapshot(&session);
    HOST_TEST_ASSERT_TRUE(snapshot->connected);
    HOST_TEST_ASSERT_EQ_INT(GRINDER_ACTIVITY_IDLE, snapshot->activity);
    HOST_TEST_ASSERT_TRUE(snapshot->current_grind_valid);
    HOST_TEST_ASSERT_EQ_INT(830, snapshot->current_grind);
    HOST_TEST_ASSERT_TRUE(snapshot->target_grind_valid);
    HOST_TEST_ASSERT_EQ_INT(680, snapshot->target_grind);
    HOST_TEST_ASSERT_TRUE(snapshot->motor_valid);
    HOST_TEST_ASSERT_EQ_INT(800, snapshot->motor);
    HOST_TEST_ASSERT_TRUE(snapshot->feed_valid);
    HOST_TEST_ASSERT_EQ_INT(20, snapshot->feed);
}

static void undefined_system_state_is_unknown_but_does_not_block_pairing(void)
{
    static const crystal_characteristic_t subscriptions[] = {
        CRYSTAL_CHAR_SYS_STATE, CRYSTAL_CHAR_SERVO_ANGLE,
        CRYSTAL_CHAR_MT_RPM, CRYSTAL_CHAR_TF_ANGLE, CRYSTAL_CHAR_XD_RPM,
    };
    static const crystal_characteristic_t reads[] = {
        CRYSTAL_CHAR_SYS_STATE, CRYSTAL_CHAR_SERVO_ANGLE,
        CRYSTAL_CHAR_TF_ANGLE, CRYSTAL_CHAR_MT_RPM, CRYSTAL_CHAR_XD_RPM,
    };
    static const uint8_t values[][2] = {
        {0x00, 0x02}, {0x03, 0x3E}, {0x02, 0xA8}, {0x03, 0x20}, {0x00, 0x14},
    };
    fake_transport_t fake;
    grinder_session_t session;
    const settings_grinder_t paired = {
        .address = {0x12, 0x34, 0x56, 0x78, 0x9A, 0xBC},
        .address_type = 1,
    };
    const grinder_transport_t transport = fake_transport_interface(&fake);
    const uint32_t all = (1u << CRYSTAL_CHAR_COUNT) - 1u;

    memset(&fake, 0, sizeof(fake));
    grinder_session_init(&session, &transport, NULL, &paired);
    grinder_session_on_connected(&session);
    grinder_session_on_discovery(&session, true, all, all, all);
    for (size_t i = 0; i < 5; ++i) {
        grinder_session_on_subscribe(&session, subscriptions[i], true);
    }
    for (size_t i = 0; i < 5; ++i) {
        grinder_session_on_read(&session, reads[i], values[i], 2, true);
    }

    const grinder_snapshot_t *snapshot = grinder_session_snapshot(&session);
    HOST_TEST_ASSERT_TRUE(snapshot->connected);
    HOST_TEST_ASSERT_EQ_INT(GRINDER_ACTIVITY_UNKNOWN, snapshot->activity);
    HOST_TEST_ASSERT_TRUE(snapshot->sys_state_valid);
    HOST_TEST_ASSERT_EQ_INT(2, snapshot->sys_state);
}

static void begin_initial_reads(fake_transport_t *fake,
                                grinder_session_t *session,
                                const grinder_transport_t *transport)
{
    static const crystal_characteristic_t subscriptions[] = {
        CRYSTAL_CHAR_SYS_STATE, CRYSTAL_CHAR_SERVO_ANGLE,
        CRYSTAL_CHAR_MT_RPM, CRYSTAL_CHAR_TF_ANGLE, CRYSTAL_CHAR_XD_RPM,
    };
    const settings_grinder_t paired = {
        .address = {0x12, 0x34, 0x56, 0x78, 0x9A, 0xBC},
        .address_type = 1,
    };
    const uint32_t all = (1u << CRYSTAL_CHAR_COUNT) - 1u;

    (void)fake;
    grinder_session_init(session, transport, NULL, &paired);
    grinder_session_on_connected(session);
    grinder_session_on_discovery(session, true, all, all, all);
    for (size_t i = 0; i < 5; ++i) {
        grinder_session_on_subscribe(session, subscriptions[i], true);
    }
}

static void unavailable_system_state_aborts_initialization(void)
{
    static const uint8_t malformed[] = {0};
    static const uint8_t idle[] = {0, 0};

    for (size_t test_index = 0; test_index < 2; ++test_index) {
        fake_transport_t fake;
        grinder_session_t session;
        memset(&fake, 0, sizeof(fake));
        const grinder_transport_t transport = fake_transport_interface(&fake);
        begin_initial_reads(&fake, &session, &transport);

        if (test_index == 0) {
            grinder_session_on_read(&session, CRYSTAL_CHAR_SYS_STATE,
                                    idle, sizeof(idle), false);
        } else {
            grinder_session_on_read(&session, CRYSTAL_CHAR_SYS_STATE,
                                    malformed, sizeof(malformed), true);
        }

        HOST_TEST_ASSERT_EQ_INT(1, fake.disconnect_calls);
        HOST_TEST_ASSERT_EQ_INT(1, fake.read_calls);
        HOST_TEST_ASSERT_TRUE(!grinder_session_snapshot(&session)->connected);
    }
}

static void optional_initial_read_failures_keep_the_connection_but_invalidate_fields(void)
{
    static const crystal_characteristic_t reads[] = {
        CRYSTAL_CHAR_SYS_STATE, CRYSTAL_CHAR_SERVO_ANGLE,
        CRYSTAL_CHAR_TF_ANGLE, CRYSTAL_CHAR_MT_RPM, CRYSTAL_CHAR_XD_RPM,
    };
    static const uint8_t idle[] = {0, 0};
    fake_transport_t fake;
    grinder_session_t session;
    memset(&fake, 0, sizeof(fake));
    const grinder_transport_t transport = fake_transport_interface(&fake);
    begin_initial_reads(&fake, &session, &transport);

    for (size_t i = 0; i < 5; ++i) {
        grinder_session_on_read(&session, reads[i], idle, sizeof(idle), i == 0);
    }

    const grinder_snapshot_t *snapshot = grinder_session_snapshot(&session);
    HOST_TEST_ASSERT_TRUE(snapshot->connected);
    HOST_TEST_ASSERT_EQ_INT(GRINDER_ACTIVITY_IDLE, snapshot->activity);
    HOST_TEST_ASSERT_TRUE(!snapshot->current_grind_valid);
    HOST_TEST_ASSERT_TRUE(!snapshot->target_grind_valid);
    HOST_TEST_ASSERT_TRUE(!snapshot->motor_valid);
    HOST_TEST_ASSERT_TRUE(!snapshot->feed_valid);
    HOST_TEST_ASSERT_EQ_INT(0, fake.disconnect_calls);
}

static void required_system_state_subscription_failure_aborts_initialization(void)
{
    fake_transport_t fake;
    grinder_session_t session;
    const settings_grinder_t paired = {
        .address = {0x12, 0x34, 0x56, 0x78, 0x9A, 0xBC},
        .address_type = 1,
    };
    const grinder_transport_t transport = fake_transport_interface(&fake);
    const uint32_t all = (1u << CRYSTAL_CHAR_COUNT) - 1u;

    memset(&fake, 0, sizeof(fake));
    grinder_session_init(&session, &transport, NULL, &paired);
    grinder_session_on_connected(&session);
    grinder_session_on_discovery(&session, true, all, all, all);
    grinder_session_on_subscribe(&session, CRYSTAL_CHAR_SYS_STATE, false);

    HOST_TEST_ASSERT_EQ_INT(1, fake.disconnect_calls);
    HOST_TEST_ASSERT_EQ_INT(1, fake.subscribe_calls);
    HOST_TEST_ASSERT_EQ_INT(0, fake.read_calls);
    HOST_TEST_ASSERT_TRUE(!grinder_session_snapshot(&session)->connected);
}

static void notifications_update_the_connected_snapshot(void)
{
    static const crystal_characteristic_t reads[] = {
        CRYSTAL_CHAR_SYS_STATE, CRYSTAL_CHAR_SERVO_ANGLE,
        CRYSTAL_CHAR_TF_ANGLE, CRYSTAL_CHAR_MT_RPM, CRYSTAL_CHAR_XD_RPM,
    };
    static const uint8_t idle[] = {0, 0};
    static const uint8_t active[] = {0, 1};
    static const uint8_t grind[] = {0x01, 0x90};
    fake_transport_t fake;
    grinder_session_t session;
    memset(&fake, 0, sizeof(fake));
    const grinder_transport_t transport = fake_transport_interface(&fake);
    begin_initial_reads(&fake, &session, &transport);
    for (size_t i = 0; i < 5; ++i) {
        grinder_session_on_read(&session, reads[i], idle, sizeof(idle), true);
    }

    grinder_session_on_notify(&session, CRYSTAL_CHAR_SYS_STATE,
                              active, sizeof(active));
    grinder_session_on_notify(&session, CRYSTAL_CHAR_SERVO_ANGLE,
                              grind, sizeof(grind));

    const grinder_snapshot_t *snapshot = grinder_session_snapshot(&session);
    HOST_TEST_ASSERT_TRUE(snapshot->connected);
    HOST_TEST_ASSERT_EQ_INT(GRINDER_ACTIVITY_ACTIVE, snapshot->activity);
    HOST_TEST_ASSERT_EQ_INT(400, snapshot->current_grind);
    HOST_TEST_ASSERT_TRUE(snapshot->current_grind_valid);
}

static void late_notifications_after_disconnect_are_ignored(void)
{
    static const crystal_characteristic_t reads[] = {
        CRYSTAL_CHAR_SYS_STATE, CRYSTAL_CHAR_SERVO_ANGLE,
        CRYSTAL_CHAR_TF_ANGLE, CRYSTAL_CHAR_MT_RPM, CRYSTAL_CHAR_XD_RPM,
    };
    static const uint8_t idle[] = {0, 0};
    static const uint8_t active[] = {0, 1};
    fake_transport_t fake;
    grinder_session_t session;
    memset(&fake, 0, sizeof(fake));
    const grinder_transport_t transport = fake_transport_interface(&fake);
    begin_initial_reads(&fake, &session, &transport);
    for (size_t i = 0; i < 5; ++i) {
        grinder_session_on_read(&session, reads[i], idle, sizeof(idle), true);
    }

    grinder_session_on_disconnected(&session, 0);
    grinder_session_on_notify(&session, CRYSTAL_CHAR_SYS_STATE,
                              active, sizeof(active));

    const grinder_snapshot_t *snapshot = grinder_session_snapshot(&session);
    HOST_TEST_ASSERT_TRUE(!snapshot->connected);
    HOST_TEST_ASSERT_EQ_INT(GRINDER_ACTIVITY_UNKNOWN, snapshot->activity);
}

static void unexpected_disconnect_reconnects_after_one_second_and_reinitializes(void)
{
    static const crystal_characteristic_t reads[] = {
        CRYSTAL_CHAR_SYS_STATE, CRYSTAL_CHAR_SERVO_ANGLE,
        CRYSTAL_CHAR_TF_ANGLE, CRYSTAL_CHAR_MT_RPM, CRYSTAL_CHAR_XD_RPM,
    };
    static const uint8_t idle[] = {0, 0};
    fake_transport_t fake;
    grinder_session_t session;
    memset(&fake, 0, sizeof(fake));
    const grinder_transport_t transport = fake_transport_interface(&fake);
    begin_initial_reads(&fake, &session, &transport);
    for (size_t i = 0; i < 5; ++i) {
        grinder_session_on_read(&session, reads[i], idle, sizeof(idle), true);
    }

    grinder_session_on_disconnected(&session, 0);
    grinder_session_tick(&session, 999);
    HOST_TEST_ASSERT_EQ_INT(1, fake.connect_calls);
    grinder_session_tick(&session, 1000);
    HOST_TEST_ASSERT_EQ_INT(2, fake.connect_calls);

    grinder_session_on_connected(&session);
    HOST_TEST_ASSERT_EQ_INT(2, fake.discover_calls);
    HOST_TEST_ASSERT_TRUE(!grinder_session_snapshot(&session)->reconnecting);
}

static void automatic_reconnect_backoff_is_exposed_while_waiting(void)
{
    static const crystal_characteristic_t reads[] = {
        CRYSTAL_CHAR_SYS_STATE, CRYSTAL_CHAR_SERVO_ANGLE,
        CRYSTAL_CHAR_TF_ANGLE, CRYSTAL_CHAR_MT_RPM, CRYSTAL_CHAR_XD_RPM,
    };
    static const uint8_t idle[] = {0, 0};
    fake_transport_t fake;
    grinder_session_t session;
    memset(&fake, 0, sizeof(fake));
    const grinder_transport_t transport = fake_transport_interface(&fake);
    begin_initial_reads(&fake, &session, &transport);
    for (size_t i = 0; i < 5; ++i) {
        grinder_session_on_read(&session, reads[i], idle, sizeof(idle), true);
    }

    grinder_session_on_disconnected(&session, 0);

    const grinder_snapshot_t *snapshot = grinder_session_snapshot(&session);
    HOST_TEST_ASSERT_TRUE(!snapshot->connected);
    HOST_TEST_ASSERT_TRUE(!snapshot->connecting);
    HOST_TEST_ASSERT_TRUE(snapshot->reconnecting);
}

static void reconnect_backoff_stops_after_the_thirty_second_window(void)
{
    static const crystal_characteristic_t reads[] = {
        CRYSTAL_CHAR_SYS_STATE, CRYSTAL_CHAR_SERVO_ANGLE,
        CRYSTAL_CHAR_TF_ANGLE, CRYSTAL_CHAR_MT_RPM, CRYSTAL_CHAR_XD_RPM,
    };
    static const uint8_t idle[] = {0, 0};
    static const uint32_t expected_times[] = {1000, 3000, 7000, 15000};
    fake_transport_t fake;
    grinder_session_t session;
    memset(&fake, 0, sizeof(fake));
    const grinder_transport_t transport = fake_transport_interface(&fake);
    begin_initial_reads(&fake, &session, &transport);
    for (size_t i = 0; i < 5; ++i) {
        grinder_session_on_read(&session, reads[i], idle, sizeof(idle), true);
    }

    grinder_session_on_disconnected(&session, 0);
    uint32_t previous = 0;
    for (size_t i = 0; i < 4; ++i) {
        grinder_session_tick(&session, expected_times[i] - 1);
        HOST_TEST_ASSERT_EQ_INT(i + 1, fake.connect_calls);
        grinder_session_tick(&session, expected_times[i]);
        HOST_TEST_ASSERT_EQ_INT(i + 2, fake.connect_calls);
        grinder_session_on_connect_failed(&session, expected_times[i]);
        previous = expected_times[i];
    }

    grinder_session_tick(&session, 30999);
    HOST_TEST_ASSERT_EQ_INT(5, fake.connect_calls);
    grinder_session_tick(&session, 31000);
    grinder_session_tick(&session, 60000);
    HOST_TEST_ASSERT_EQ_INT(5, fake.connect_calls);
    (void)previous;
}

static void failed_connect_attempt_does_not_shorten_the_next_attempt_timeout(void)
{
    const settings_grinder_t paired = {
        .address = {0x12, 0x34, 0x56, 0x78, 0x9A, 0xBC},
        .address_type = 1,
    };
    fake_transport_t fake;
    grinder_session_t session;
    memset(&fake, 0, sizeof(fake));
    const grinder_transport_t transport = fake_transport_interface(&fake);
    grinder_session_init(&session, &transport, NULL, &paired);
    grinder_session_tick(&session, 0);
    grinder_session_on_connect_failed(&session, 9000);
    grinder_session_tick(&session, 10000);
    HOST_TEST_ASSERT_EQ_INT(2, fake.connect_calls);

    grinder_session_tick(&session, 10001);

    HOST_TEST_ASSERT_EQ_INT(0, fake.disconnect_calls);
    HOST_TEST_ASSERT_TRUE(grinder_session_snapshot(&session)->connecting);
}

static void connect_timeout_and_callback_share_one_backoff_interval(void)
{
    static const crystal_characteristic_t reads[] = {
        CRYSTAL_CHAR_SYS_STATE, CRYSTAL_CHAR_SERVO_ANGLE,
        CRYSTAL_CHAR_TF_ANGLE, CRYSTAL_CHAR_MT_RPM, CRYSTAL_CHAR_XD_RPM,
    };
    static const uint8_t idle[] = {0, 0};
    fake_transport_t fake;
    grinder_session_t session;
    memset(&fake, 0, sizeof(fake));
    const grinder_transport_t transport = fake_transport_interface(&fake);
    begin_initial_reads(&fake, &session, &transport);
    for (size_t i = 0; i < 5; ++i) {
        grinder_session_on_read(&session, reads[i], idle, sizeof(idle), true);
    }
    grinder_session_on_disconnected(&session, 0);
    grinder_session_tick(&session, 1000);
    grinder_session_tick(&session, 1001);
    grinder_session_tick(&session, 11001);
    HOST_TEST_ASSERT_EQ_INT(1, fake.disconnect_calls);

    grinder_session_on_connect_failed(&session, 11001);
    grinder_session_tick(&session, 13000);
    HOST_TEST_ASSERT_EQ_INT(2, fake.connect_calls);
    grinder_session_tick(&session, 13001);
    HOST_TEST_ASSERT_EQ_INT(3, fake.connect_calls);
}

static void intentional_disconnect_waits_until_the_next_cold_start(void)
{
    static const crystal_characteristic_t reads[] = {
        CRYSTAL_CHAR_SYS_STATE, CRYSTAL_CHAR_SERVO_ANGLE,
        CRYSTAL_CHAR_TF_ANGLE, CRYSTAL_CHAR_MT_RPM, CRYSTAL_CHAR_XD_RPM,
    };
    static const uint8_t idle[] = {0, 0};
    const settings_grinder_t paired = {
        .address = {0x12, 0x34, 0x56, 0x78, 0x9A, 0xBC},
        .address_type = 1,
    };
    fake_transport_t fake;
    grinder_session_t session;
    memset(&fake, 0, sizeof(fake));
    const grinder_transport_t transport = fake_transport_interface(&fake);
    begin_initial_reads(&fake, &session, &transport);
    for (size_t i = 0; i < 5; ++i) {
        grinder_session_on_read(&session, reads[i], idle, sizeof(idle), true);
    }

    HOST_TEST_ASSERT_EQ_INT(0, grinder_session_request_disconnect(&session));
    grinder_session_on_disconnected(&session, 0);
    grinder_session_tick(&session, 60000);
    HOST_TEST_ASSERT_EQ_INT(1, fake.connect_calls);
    HOST_TEST_ASSERT_EQ_INT(1, fake.disconnect_calls);

    grinder_session_init(&session, &transport, NULL, &paired);
    HOST_TEST_ASSERT_EQ_INT(2, fake.connect_calls);
}

static void incomplete_required_discovery_is_rejected_before_subscription(void)
{
    const uint32_t all = (1u << CRYSTAL_CHAR_COUNT) - 1u;
    const uint32_t without_sys = all & ~(1u << CRYSTAL_CHAR_SYS_STATE);

    for (size_t test_index = 0; test_index < 4; ++test_index) {
        fake_transport_t fake;
        grinder_session_t session;
        memset(&fake, 0, sizeof(fake));
        const grinder_transport_t transport = fake_transport_interface(&fake);
        grinder_session_init(&session, &transport, NULL, NULL);
        grinder_session_pair(&session, &(settings_grinder_t){
            .address = {0x12, 0x34, 0x56, 0x78, 0x9A, 0xBC},
        });
        grinder_session_on_connected(&session);

        grinder_session_on_discovery(
            &session, test_index != 0,
            test_index == 1 ? without_sys : all,
            test_index == 2 ? without_sys : all,
            test_index == 3 ? without_sys : all);

        HOST_TEST_ASSERT_EQ_INT(1, fake.disconnect_calls);
        HOST_TEST_ASSERT_EQ_INT(0, fake.subscribe_calls);
        HOST_TEST_ASSERT_EQ_INT(0, fake.read_calls);
    }
}

static void unsubscribable_optional_characteristics_are_skipped(void)
{
    static const crystal_characteristic_t expected[] = {
        CRYSTAL_CHAR_SYS_STATE,
        CRYSTAL_CHAR_SERVO_ANGLE,
        CRYSTAL_CHAR_MT_RPM,
    };
    const uint32_t all = (1u << CRYSTAL_CHAR_COUNT) - 1u;
    const uint32_t notify = all & ~(1u << CRYSTAL_CHAR_TF_ANGLE);
    const uint32_t ccc = all & ~(1u << CRYSTAL_CHAR_XD_RPM);
    fake_transport_t fake;
    grinder_session_t session;
    memset(&fake, 0, sizeof(fake));
    const grinder_transport_t transport = fake_transport_interface(&fake);
    grinder_session_init(&session, &transport, NULL, NULL);
    grinder_session_pair(&session, &(settings_grinder_t){
        .address = {0x12, 0x34, 0x56, 0x78, 0x9A, 0xBC},
    });
    grinder_session_on_connected(&session);
    grinder_session_on_discovery(&session, true, all, notify, ccc);

    for (size_t i = 0; i < 3; ++i) {
        HOST_TEST_ASSERT_EQ_INT(i + 1, fake.subscribe_calls);
        if (i < fake.subscribe_calls) {
            HOST_TEST_ASSERT_EQ_INT(expected[i], fake.subscriptions[i]);
        }
        grinder_session_on_subscribe(&session, expected[i], true);
    }
    HOST_TEST_ASSERT_EQ_INT(1, fake.read_calls);
    HOST_TEST_ASSERT_EQ_INT(CRYSTAL_CHAR_SYS_STATE, fake.reads[0]);
}

static void pairing_is_persisted_only_after_complete_initialization(void)
{
    static const crystal_characteristic_t reads[] = {
        CRYSTAL_CHAR_SYS_STATE, CRYSTAL_CHAR_SERVO_ANGLE,
        CRYSTAL_CHAR_TF_ANGLE, CRYSTAL_CHAR_MT_RPM, CRYSTAL_CHAR_XD_RPM,
    };
    static const uint8_t idle[] = {0, 0};
    paired_storage_t storage;
    settings_store_t settings;
    fake_transport_t fake;
    grinder_session_t session;
    const settings_grinder_t candidate = {
        .address = {0xAA, 0xBB, 0xCC, 0xDD, 0xEE, 0xFF},
        .address_type = 1,
        .name = "CRYSTAL-AB12",
    };
    memset(&storage, 0, sizeof(storage));
    memset(&fake, 0, sizeof(fake));
    const recipe_storage_t recipe_storage = {
        .context = &storage,
        .read = paired_storage_read,
        .write = paired_storage_write,
    };
    HOST_TEST_ASSERT_EQ_INT(SETTINGS_STORE_OK,
                            settings_store_init(&settings, &recipe_storage));
    const grinder_transport_t transport = fake_transport_interface(&fake);
    grinder_session_init(&session, &transport, &settings, NULL);
    HOST_TEST_ASSERT_EQ_INT(0, grinder_session_pair(&session, &candidate));
    grinder_session_on_connected(&session);
    const uint32_t all = (1u << CRYSTAL_CHAR_COUNT) - 1u;
    grinder_session_on_discovery(&session, true, all, all, all);
    static const crystal_characteristic_t subscriptions[] = {
        CRYSTAL_CHAR_SYS_STATE, CRYSTAL_CHAR_SERVO_ANGLE,
        CRYSTAL_CHAR_MT_RPM, CRYSTAL_CHAR_TF_ANGLE, CRYSTAL_CHAR_XD_RPM,
    };
    for (size_t i = 0; i < 5; ++i) {
        grinder_session_on_subscribe(&session, subscriptions[i], true);
    }
    HOST_TEST_ASSERT_EQ_INT(0, storage.grinder_writes);
    HOST_TEST_ASSERT_TRUE(!settings_store_has_paired_grinder(&settings));

    for (size_t i = 0; i < 5; ++i) {
        grinder_session_on_read(&session, reads[i], idle, sizeof(idle), true);
    }

    const settings_grinder_t *saved = settings_store_paired_grinder(&settings);
    HOST_TEST_ASSERT_EQ_INT(1, storage.grinder_writes);
    HOST_TEST_ASSERT_TRUE(saved != NULL);
    if (saved != NULL) {
        HOST_TEST_ASSERT_BYTES(candidate.address, saved->address, 6);
        HOST_TEST_ASSERT_EQ_INT(candidate.address_type, saved->address_type);
        HOST_TEST_ASSERT_STREQ(candidate.name, saved->name);
    }
    HOST_TEST_ASSERT_TRUE(grinder_session_snapshot(&session)->connected);
}

static void pairing_storage_failure_rejects_candidate_and_preserves_old_pairing(void)
{
    static const crystal_characteristic_t subscriptions[] = {
        CRYSTAL_CHAR_SYS_STATE, CRYSTAL_CHAR_SERVO_ANGLE,
        CRYSTAL_CHAR_MT_RPM, CRYSTAL_CHAR_TF_ANGLE, CRYSTAL_CHAR_XD_RPM,
    };
    static const crystal_characteristic_t reads[] = {
        CRYSTAL_CHAR_SYS_STATE, CRYSTAL_CHAR_SERVO_ANGLE,
        CRYSTAL_CHAR_TF_ANGLE, CRYSTAL_CHAR_MT_RPM, CRYSTAL_CHAR_XD_RPM,
    };
    static const uint8_t idle[] = {0, 0};
    paired_storage_t storage;
    settings_store_t settings;
    fake_transport_t fake;
    grinder_session_t session;
    const settings_grinder_t previous = {
        .address = {1, 2, 3, 4, 5, 6},
        .address_type = 0,
        .name = "CRYSTAL-OLD",
    };
    const settings_grinder_t candidate = {
        .address = {0xAA, 0xBB, 0xCC, 0xDD, 0xEE, 0xFF},
        .address_type = 1,
        .name = "CRYSTAL-NEW",
    };
    memset(&storage, 0, sizeof(storage));
    memset(&fake, 0, sizeof(fake));
    const recipe_storage_t recipe_storage = {
        .context = &storage,
        .read = paired_storage_read,
        .write = paired_storage_write,
    };
    HOST_TEST_ASSERT_EQ_INT(SETTINGS_STORE_OK,
                            settings_store_init(&settings, &recipe_storage));
    HOST_TEST_ASSERT_EQ_INT(SETTINGS_STORE_OK,
                            settings_store_set_paired_grinder(&settings,
                                                              &previous));
    storage.fail_writes = true;
    const grinder_transport_t transport = fake_transport_interface(&fake);
    grinder_session_init(&session, &transport, &settings, NULL);
    grinder_session_pair(&session, &candidate);
    grinder_session_on_connected(&session);
    const uint32_t all = (1u << CRYSTAL_CHAR_COUNT) - 1u;
    grinder_session_on_discovery(&session, true, all, all, all);
    for (size_t i = 0; i < 5; ++i) {
        grinder_session_on_subscribe(&session, subscriptions[i], true);
    }
    for (size_t i = 0; i < 5; ++i) {
        grinder_session_on_read(&session, reads[i], idle, sizeof(idle), true);
    }

    const settings_grinder_t *saved = settings_store_paired_grinder(&settings);
    HOST_TEST_ASSERT_TRUE(!grinder_session_snapshot(&session)->connected);
    HOST_TEST_ASSERT_EQ_INT(1, fake.disconnect_calls);
    HOST_TEST_ASSERT_TRUE(saved != NULL);
    if (saved != NULL) {
        HOST_TEST_ASSERT_BYTES(previous.address, saved->address, 6);
        HOST_TEST_ASSERT_EQ_INT(previous.address_type, saved->address_type);
        HOST_TEST_ASSERT_STREQ(previous.name, saved->name);
    }
}

static void late_discovery_after_disconnect_does_not_restart_initialization(void)
{
    fake_transport_t fake;
    grinder_session_t session;
    memset(&fake, 0, sizeof(fake));
    const grinder_transport_t transport = fake_transport_interface(&fake);
    grinder_session_init(&session, &transport, NULL, NULL);
    grinder_session_pair(&session, &(settings_grinder_t){
        .address = {0x12, 0x34, 0x56, 0x78, 0x9A, 0xBC},
    });
    grinder_session_on_connected(&session);
    grinder_session_on_disconnected(&session, 0);

    const uint32_t all = (1u << CRYSTAL_CHAR_COUNT) - 1u;
    grinder_session_on_discovery(&session, true, all, all, all);

    HOST_TEST_ASSERT_EQ_INT(0, fake.subscribe_calls);
    HOST_TEST_ASSERT_EQ_INT(0, fake.read_calls);
}

static void out_of_order_subscription_result_does_not_advance_the_session(void)
{
    fake_transport_t fake;
    grinder_session_t session;
    memset(&fake, 0, sizeof(fake));
    const grinder_transport_t transport = fake_transport_interface(&fake);
    grinder_session_init(&session, &transport, NULL, NULL);
    grinder_session_pair(&session, &(settings_grinder_t){
        .address = {0x12, 0x34, 0x56, 0x78, 0x9A, 0xBC},
    });
    grinder_session_on_connected(&session);
    const uint32_t all = (1u << CRYSTAL_CHAR_COUNT) - 1u;
    grinder_session_on_discovery(&session, true, all, all, all);

    grinder_session_on_subscribe(&session, CRYSTAL_CHAR_SERVO_ANGLE, true);

    HOST_TEST_ASSERT_EQ_INT(1, fake.subscribe_calls);
    HOST_TEST_ASSERT_EQ_INT(CRYSTAL_CHAR_SYS_STATE, fake.subscriptions[0]);
    HOST_TEST_ASSERT_EQ_INT(0, fake.read_calls);
}

static void out_of_order_read_result_does_not_change_the_snapshot(void)
{
    static const uint8_t idle[] = {0, 0};
    fake_transport_t fake;
    grinder_session_t session;
    memset(&fake, 0, sizeof(fake));
    const grinder_transport_t transport = fake_transport_interface(&fake);
    begin_initial_reads(&fake, &session, &transport);

    grinder_session_on_read(&session, CRYSTAL_CHAR_TF_ANGLE,
                            idle, sizeof(idle), true);

    HOST_TEST_ASSERT_EQ_INT(1, fake.read_calls);
    HOST_TEST_ASSERT_EQ_INT(CRYSTAL_CHAR_SYS_STATE, fake.reads[0]);
    HOST_TEST_ASSERT_TRUE(!grinder_session_snapshot(&session)->target_grind_valid);
    HOST_TEST_ASSERT_TRUE(!grinder_session_snapshot(&session)->connected);
}

static void disconnect_invalidates_all_values_from_the_old_link(void)
{
    static const crystal_characteristic_t reads[] = {
        CRYSTAL_CHAR_SYS_STATE, CRYSTAL_CHAR_SERVO_ANGLE,
        CRYSTAL_CHAR_TF_ANGLE, CRYSTAL_CHAR_MT_RPM, CRYSTAL_CHAR_XD_RPM,
    };
    static const uint8_t idle[] = {0, 0};
    fake_transport_t fake;
    grinder_session_t session;
    memset(&fake, 0, sizeof(fake));
    const grinder_transport_t transport = fake_transport_interface(&fake);
    begin_initial_reads(&fake, &session, &transport);
    for (size_t i = 0; i < 5; ++i) {
        grinder_session_on_read(&session, reads[i], idle, sizeof(idle), true);
    }
    HOST_TEST_ASSERT_TRUE(grinder_session_snapshot(&session)->connected);

    grinder_session_on_disconnected(&session, 1000);

    const grinder_snapshot_t *snapshot = grinder_session_snapshot(&session);
    HOST_TEST_ASSERT_TRUE(!snapshot->connected);
    HOST_TEST_ASSERT_EQ_INT(GRINDER_ACTIVITY_UNKNOWN, snapshot->activity);
    HOST_TEST_ASSERT_TRUE(!snapshot->current_grind_valid);
    HOST_TEST_ASSERT_TRUE(!snapshot->target_grind_valid);
    HOST_TEST_ASSERT_TRUE(!snapshot->motor_valid);
    HOST_TEST_ASSERT_TRUE(!snapshot->feed_valid);
}

static void new_pairing_connect_timeout_cancels_without_automatic_retry(void)
{
    fake_transport_t fake;
    grinder_session_t session;
    memset(&fake, 0, sizeof(fake));
    const grinder_transport_t transport = fake_transport_interface(&fake);
    grinder_session_init(&session, &transport, NULL, NULL);
    grinder_session_pair(&session, &(settings_grinder_t){
        .address = {0x12, 0x34, 0x56, 0x78, 0x9A, 0xBC},
    });
    grinder_session_tick(&session, 0);
    grinder_session_tick(&session, 9999);
    HOST_TEST_ASSERT_EQ_INT(GRINDER_SESSION_CONNECTING, session.phase);

    grinder_session_tick(&session, 10000);

    HOST_TEST_ASSERT_EQ_INT(GRINDER_SESSION_IDLE, session.phase);
    HOST_TEST_ASSERT_EQ_INT(1, fake.disconnect_calls);
    grinder_session_tick(&session, 60000);
    HOST_TEST_ASSERT_EQ_INT(1, fake.connect_calls);
}

static void required_initial_read_timeout_aborts_after_five_seconds(void)
{
    fake_transport_t fake;
    grinder_session_t session;
    memset(&fake, 0, sizeof(fake));
    const grinder_transport_t transport = fake_transport_interface(&fake);
    begin_initial_reads(&fake, &session, &transport);
    grinder_session_tick(&session, 100);
    grinder_session_tick(&session, 5099);
    HOST_TEST_ASSERT_EQ_INT(0, fake.disconnect_calls);

    grinder_session_tick(&session, 5100);

    HOST_TEST_ASSERT_EQ_INT(1, fake.disconnect_calls);
    HOST_TEST_ASSERT_EQ_INT(GRINDER_SESSION_IDLE, session.phase);
    HOST_TEST_ASSERT_TRUE(!grinder_session_snapshot(&session)->connected);
}

static void explicit_reconnect_restores_the_saved_target_without_repairing(void)
{
    const settings_grinder_t paired = {
        .address = {0x12, 0x34, 0x56, 0x78, 0x9A, 0xBC},
        .address_type = 1,
        .name = "CRYSTAL-AB12",
    };
    fake_transport_t fake;
    grinder_session_t session;
    memset(&fake, 0, sizeof(fake));
    const grinder_transport_t transport = fake_transport_interface(&fake);
    grinder_session_init(&session, &transport, NULL, &paired);
    grinder_session_request_disconnect(&session);
    grinder_session_on_disconnected(&session, 0);

    HOST_TEST_ASSERT_EQ_INT(0, grinder_session_reconnect(&session));

    HOST_TEST_ASSERT_EQ_INT(2, fake.connect_calls);
    HOST_TEST_ASSERT_BYTES(paired.address, fake.address, 6);
    HOST_TEST_ASSERT_EQ_INT(paired.address_type, fake.address_type);
    HOST_TEST_ASSERT_EQ_INT(GRINDER_SESSION_CONNECTING, session.phase);
    HOST_TEST_ASSERT_TRUE(session.target_paired);
}

static void failed_reconnect_cannot_retain_values_from_the_old_link(void)
{
    const settings_grinder_t paired = {
        .address = {0x12, 0x34, 0x56, 0x78, 0x9A, 0xBC},
        .address_type = 1,
        .name = "CRYSTAL-AB12",
    };
    fake_transport_t fake;
    grinder_session_t session;
    memset(&fake, 0, sizeof(fake));
    const grinder_transport_t transport = fake_transport_interface(&fake);
    grinder_session_init(&session, &transport, NULL, &paired);
    session.snapshot.connected = true;
    session.snapshot.activity = GRINDER_ACTIVITY_IDLE;
    session.snapshot.current_grind = 680;
    session.snapshot.current_grind_valid = true;
    session.snapshot.motor = 800;
    session.snapshot.motor_valid = true;
    session.snapshot.feed = 20;
    session.snapshot.feed_valid = true;
    grinder_session_reconnect(&session);

    grinder_session_on_connect_failed(&session, 1000);

    const grinder_snapshot_t *snapshot = grinder_session_snapshot(&session);
    HOST_TEST_ASSERT_TRUE(!snapshot->connected);
    HOST_TEST_ASSERT_TRUE(!snapshot->connecting);
    HOST_TEST_ASSERT_EQ_INT(GRINDER_ACTIVITY_UNKNOWN, snapshot->activity);
    HOST_TEST_ASSERT_TRUE(!snapshot->current_grind_valid);
    HOST_TEST_ASSERT_TRUE(!snapshot->target_grind_valid);
    HOST_TEST_ASSERT_TRUE(!snapshot->motor_valid);
    HOST_TEST_ASSERT_TRUE(!snapshot->feed_valid);
    HOST_TEST_ASSERT_TRUE(session.target_paired);
}

static void initialize_connected_control_session(grinder_session_t *session,
                                                 fake_transport_t *fake)
{
    memset(fake, 0, sizeof(*fake));
    const grinder_transport_t transport = fake_transport_interface(fake);
    grinder_session_init(session, &transport, NULL, NULL);
    session->phase = GRINDER_SESSION_CONNECTED;
    session->snapshot.connected = true;
    session->snapshot.activity = GRINDER_ACTIVITY_IDLE;
}

static void parameter_sync_reads_idle_before_writing_any_parameter(void)
{
    fake_transport_t fake;
    grinder_session_t session;
    initialize_connected_control_session(&session, &fake);
    const grinder_params_t params = {.grind = 830, .motor = 1200, .feed = 88};

    HOST_TEST_ASSERT_EQ_INT(GRINDER_DEVICE_RESULT_OK,
                            grinder_session_set_params(&session, &params));

    HOST_TEST_ASSERT_EQ_INT(1, fake.read_calls);
    HOST_TEST_ASSERT_EQ_INT(CRYSTAL_CHAR_SYS_STATE, fake.reads[0]);
    HOST_TEST_ASSERT_EQ_INT(0, fake.write_calls);
}

static void idle_parameter_sync_writes_the_big_endian_target_first(void)
{
    fake_transport_t fake;
    grinder_session_t session;
    initialize_connected_control_session(&session, &fake);
    const grinder_params_t params = {.grind = 830, .motor = 1200, .feed = 88};
    grinder_session_set_params(&session, &params);
    const uint8_t idle[] = {0x00, 0x00};

    grinder_session_on_read(&session, CRYSTAL_CHAR_SYS_STATE, idle, 2, true);

    HOST_TEST_ASSERT_EQ_INT(1, fake.write_calls);
    HOST_TEST_ASSERT_EQ_INT(CRYSTAL_CHAR_TF_ANGLE, fake.writes[0]);
    const uint8_t expected[] = {0x03, 0x3E};
    HOST_TEST_ASSERT_BYTES(expected, fake.write_values[0], 2);
}

static void parameter_writes_are_serial_and_separated_by_three_hundred_ms(void)
{
    static const crystal_characteristic_t expected[] = {
        CRYSTAL_CHAR_TF_ANGLE, CRYSTAL_CHAR_BOOT_SIGN,
        CRYSTAL_CHAR_MT_RPM, CRYSTAL_CHAR_XD_RPM,
    };
    static const uint8_t values[][2] = {
        {0x03, 0x3E}, {0x00, 0x05}, {0x04, 0xB0}, {0x00, 0x58},
    };
    fake_transport_t fake;
    grinder_session_t session;
    initialize_connected_control_session(&session, &fake);
    const grinder_params_t params = {.grind = 830, .motor = 1200, .feed = 88};
    grinder_session_set_params(&session, &params);
    const uint8_t idle[] = {0x00, 0x00};
    grinder_session_on_read(&session, CRYSTAL_CHAR_SYS_STATE, idle, 2, true);

    for (size_t i = 0; i < 4; ++i) {
        HOST_TEST_ASSERT_EQ_INT(i + 1, fake.write_calls);
        HOST_TEST_ASSERT_EQ_INT(expected[i], fake.writes[i]);
        HOST_TEST_ASSERT_BYTES(values[i], fake.write_values[i], 2);
        grinder_session_on_write(&session, expected[i], true);
        if (i + 1 < 4) {
            const uint32_t response_time = 1000 + (uint32_t)i * 300;
            grinder_session_tick(&session, response_time);
            grinder_session_tick(&session, response_time + 299);
            HOST_TEST_ASSERT_EQ_INT(i + 1, fake.write_calls);
            grinder_session_tick(&session, response_time + 300);
        }
    }
}

static void parameter_sync_waits_for_idle_before_all_three_readbacks_match(void)
{
    fake_transport_t fake;
    grinder_session_t session;
    initialize_connected_control_session(&session, &fake);
    const grinder_params_t params = {.grind = 830, .motor = 1200, .feed = 88};
    grinder_session_set_params(&session, &params);
    const uint8_t idle[] = {0x00, 0x00};
    grinder_session_on_read(&session, CRYSTAL_CHAR_SYS_STATE, idle, 2, true);
    const crystal_characteristic_t writes[] = {
        CRYSTAL_CHAR_TF_ANGLE, CRYSTAL_CHAR_BOOT_SIGN,
        CRYSTAL_CHAR_MT_RPM, CRYSTAL_CHAR_XD_RPM,
    };
    for (size_t i = 0; i < 4; ++i) {
        grinder_session_on_write(&session, writes[i], true);
        if (i < 3) {
            grinder_session_tick(&session, i * 300);
            grinder_session_tick(&session, i * 300 + 300);
        }
    }

    grinder_device_event_t event;
    HOST_TEST_ASSERT_EQ_INT(1, fake.read_calls);
    HOST_TEST_ASSERT_TRUE(!grinder_session_take_operation_completion(&session, &event));
    const uint8_t active[] = {0x00, 0x01};
    grinder_session_on_notify(&session, CRYSTAL_CHAR_SYS_STATE, active, 2);
    HOST_TEST_ASSERT_EQ_INT(1, fake.read_calls);
    grinder_session_on_notify(&session, CRYSTAL_CHAR_SYS_STATE, idle, 2);

    HOST_TEST_ASSERT_EQ_INT(2, fake.read_calls);
    HOST_TEST_ASSERT_EQ_INT(CRYSTAL_CHAR_SERVO_ANGLE, fake.reads[1]);
    const uint8_t servo[] = {0x03, 0x3E};
    grinder_session_on_read(&session, CRYSTAL_CHAR_SERVO_ANGLE, servo, 2, true);
    HOST_TEST_ASSERT_EQ_INT(3, fake.read_calls);
    HOST_TEST_ASSERT_EQ_INT(CRYSTAL_CHAR_MT_RPM, fake.reads[2]);
    const uint8_t motor[] = {0x04, 0xB0};
    grinder_session_on_read(&session, CRYSTAL_CHAR_MT_RPM, motor, 2, true);
    HOST_TEST_ASSERT_EQ_INT(4, fake.read_calls);
    HOST_TEST_ASSERT_EQ_INT(CRYSTAL_CHAR_XD_RPM, fake.reads[3]);
    const uint8_t feed[] = {0x00, 0x58};
    grinder_session_on_read(&session, CRYSTAL_CHAR_XD_RPM, feed, 2, true);

    HOST_TEST_ASSERT_TRUE(grinder_session_take_operation_completion(&session, &event));
    HOST_TEST_ASSERT_EQ_INT(GRINDER_DEVICE_OPERATION_SET_PARAMS, event.operation);
    HOST_TEST_ASSERT_EQ_INT(GRINDER_DEVICE_RESULT_OK, event.result);
    HOST_TEST_ASSERT_EQ_INT(4, fake.write_calls);
    HOST_TEST_ASSERT_EQ_INT(830, grinder_session_snapshot(&session)->current_grind);
    HOST_TEST_ASSERT_EQ_INT(1200, grinder_session_snapshot(&session)->motor);
    HOST_TEST_ASSERT_EQ_INT(88, grinder_session_snapshot(&session)->feed);
    HOST_TEST_ASSERT_TRUE(!grinder_session_take_operation_completion(&session, &event));
}

static void a_second_parameter_sync_restarts_with_idle_preflight(void)
{
    fake_transport_t fake;
    grinder_session_t session;
    initialize_connected_control_session(&session, &fake);
    const grinder_params_t params = {.grind = 830, .motor = 1200, .feed = 88};
    const uint8_t idle[] = {0, 0};
    const crystal_characteristic_t writes[] = {
        CRYSTAL_CHAR_TF_ANGLE, CRYSTAL_CHAR_BOOT_SIGN,
        CRYSTAL_CHAR_MT_RPM, CRYSTAL_CHAR_XD_RPM,
    };
    grinder_session_set_params(&session, &params);
    grinder_session_on_read(&session, CRYSTAL_CHAR_SYS_STATE, idle, 2, true);
    for (size_t i = 0; i < 4; ++i) {
        grinder_session_on_write(&session, writes[i], true);
        if (i < 3) {
            grinder_session_tick(&session, i * 300);
            grinder_session_tick(&session, i * 300 + 300);
        }
    }
    grinder_session_on_notify(&session, CRYSTAL_CHAR_SYS_STATE, idle, 2);
    const uint8_t servo[] = {0x03, 0x3E};
    const uint8_t motor[] = {0x04, 0xB0};
    const uint8_t feed[] = {0, 88};
    grinder_session_on_read(&session, CRYSTAL_CHAR_SERVO_ANGLE, servo, 2, true);
    grinder_session_on_read(&session, CRYSTAL_CHAR_MT_RPM, motor, 2, true);
    grinder_session_on_read(&session, CRYSTAL_CHAR_XD_RPM, feed, 2, true);
    grinder_device_event_t event;
    HOST_TEST_ASSERT_TRUE(grinder_session_take_operation_completion(&session, &event));

    const grinder_params_t changed = {.grind = 840, .motor = 1210, .feed = 89};
    HOST_TEST_ASSERT_EQ_INT(GRINDER_DEVICE_RESULT_OK,
                            grinder_session_set_params(&session, &changed));
    HOST_TEST_ASSERT_EQ_INT(5, fake.read_calls);
    HOST_TEST_ASSERT_EQ_INT(CRYSTAL_CHAR_SYS_STATE, fake.reads[4]);
    grinder_session_on_read(&session, CRYSTAL_CHAR_SYS_STATE, idle, 2, true);

    HOST_TEST_ASSERT_EQ_INT(5, fake.write_calls);
    HOST_TEST_ASSERT_EQ_INT(CRYSTAL_CHAR_TF_ANGLE, fake.writes[4]);
    const uint8_t expected[] = {0x03, 0x48};
    HOST_TEST_ASSERT_BYTES(expected, fake.write_values[4], 2);
}

static void begin_parameter_readback(grinder_session_t *session,
                                     const grinder_params_t *params)
{
    const uint8_t idle[] = {0, 0};
    const crystal_characteristic_t writes[] = {
        CRYSTAL_CHAR_TF_ANGLE, CRYSTAL_CHAR_BOOT_SIGN,
        CRYSTAL_CHAR_MT_RPM, CRYSTAL_CHAR_XD_RPM,
    };
    grinder_session_set_params(session, params);
    grinder_session_on_read(session, CRYSTAL_CHAR_SYS_STATE, idle, 2, true);
    for (size_t i = 0; i < 4; ++i) {
        grinder_session_on_write(session, writes[i], true);
        if (i < 3) {
            grinder_session_tick(session, i * 300);
            grinder_session_tick(session, i * 300 + 300);
        }
    }
    grinder_session_tick(session, 1000);
    grinder_session_on_notify(session, CRYSTAL_CHAR_SYS_STATE, idle, 2);
}

static void missing_idle_notification_triggers_a_state_read_after_six_seconds(void)
{
    fake_transport_t fake;
    grinder_session_t session;
    initialize_connected_control_session(&session, &fake);
    const grinder_params_t params = {.grind = 830, .motor = 1200, .feed = 88};
    const uint8_t idle[] = {0, 0};
    const crystal_characteristic_t writes[] = {
        CRYSTAL_CHAR_TF_ANGLE, CRYSTAL_CHAR_BOOT_SIGN,
        CRYSTAL_CHAR_MT_RPM, CRYSTAL_CHAR_XD_RPM,
    };
    grinder_session_set_params(&session, &params);
    grinder_session_on_read(&session, CRYSTAL_CHAR_SYS_STATE, idle, 2, true);
    for (size_t i = 0; i < 4; ++i) {
        grinder_session_on_write(&session, writes[i], true);
        if (i < 3) {
            grinder_session_tick(&session, i * 300);
            grinder_session_tick(&session, i * 300 + 300);
        }
    }
    grinder_session_tick(&session, 1000);
    grinder_device_event_t event;

    grinder_session_tick(&session, 6999);
    HOST_TEST_ASSERT_EQ_INT(1, fake.read_calls);
    HOST_TEST_ASSERT_TRUE(!grinder_session_take_operation_completion(&session, &event));
    grinder_session_tick(&session, 7000);

    HOST_TEST_ASSERT_EQ_INT(2, fake.read_calls);
    HOST_TEST_ASSERT_EQ_INT(CRYSTAL_CHAR_SYS_STATE, fake.reads[1]);
    HOST_TEST_ASSERT_TRUE(!grinder_session_take_operation_completion(&session, &event));
    HOST_TEST_ASSERT_EQ_INT(4, fake.write_calls);
}

static void begin_idle_fallback_read(grinder_session_t *session,
                                     const grinder_params_t *params)
{
    const uint8_t idle[] = {0, 0};
    const crystal_characteristic_t writes[] = {
        CRYSTAL_CHAR_TF_ANGLE, CRYSTAL_CHAR_BOOT_SIGN,
        CRYSTAL_CHAR_MT_RPM, CRYSTAL_CHAR_XD_RPM,
    };
    grinder_session_set_params(session, params);
    grinder_session_on_read(session, CRYSTAL_CHAR_SYS_STATE, idle, 2, true);
    for (size_t i = 0; i < 4; ++i) {
        grinder_session_on_write(session, writes[i], true);
        if (i < 3) {
            grinder_session_tick(session, i * 300);
            grinder_session_tick(session, i * 300 + 300);
        }
    }
    grinder_session_tick(session, 1000);
    grinder_session_tick(session, 7000);
}

static void idle_fallback_read_starts_the_three_parameter_readback(void)
{
    fake_transport_t fake;
    grinder_session_t session;
    initialize_connected_control_session(&session, &fake);
    const grinder_params_t params = {.grind = 830, .motor = 1200, .feed = 88};
    begin_idle_fallback_read(&session, &params);
    const uint8_t idle[] = {0, 0};

    grinder_session_on_read(&session, CRYSTAL_CHAR_SYS_STATE, idle, 2, true);

    HOST_TEST_ASSERT_EQ_INT(3, fake.read_calls);
    HOST_TEST_ASSERT_EQ_INT(CRYSTAL_CHAR_SERVO_ANGLE, fake.reads[2]);
    grinder_device_event_t event;
    HOST_TEST_ASSERT_TRUE(!grinder_session_take_operation_completion(&session, &event));
}

static void active_idle_fallback_is_read_again_after_one_second(void)
{
    fake_transport_t fake;
    grinder_session_t session;
    initialize_connected_control_session(&session, &fake);
    const grinder_params_t params = {.grind = 830, .motor = 1200, .feed = 88};
    begin_idle_fallback_read(&session, &params);
    const uint8_t active[] = {0, 1};

    grinder_session_on_read(&session, CRYSTAL_CHAR_SYS_STATE, active, 2, true);
    grinder_session_tick(&session, 7000);
    grinder_session_tick(&session, 7999);
    HOST_TEST_ASSERT_EQ_INT(2, fake.read_calls);
    grinder_device_event_t event;
    HOST_TEST_ASSERT_TRUE(!grinder_session_take_operation_completion(&session, &event));
    grinder_session_tick(&session, 8000);

    HOST_TEST_ASSERT_EQ_INT(3, fake.read_calls);
    HOST_TEST_ASSERT_EQ_INT(CRYSTAL_CHAR_SYS_STATE, fake.reads[2]);
    HOST_TEST_ASSERT_EQ_INT(GRINDER_ACTIVITY_ACTIVE,
                            grinder_session_snapshot(&session)->activity);
}

static void idle_notification_cancels_a_pending_fallback_retry(void)
{
    fake_transport_t fake;
    grinder_session_t session;
    initialize_connected_control_session(&session, &fake);
    const grinder_params_t params = {.grind = 830, .motor = 1200, .feed = 88};
    begin_idle_fallback_read(&session, &params);
    const uint8_t active[] = {0, 1};
    const uint8_t idle[] = {0, 0};
    grinder_session_on_read(&session, CRYSTAL_CHAR_SYS_STATE, active, 2, true);
    grinder_session_tick(&session, 7000);

    grinder_session_on_notify(&session, CRYSTAL_CHAR_SYS_STATE, idle, 2);
    HOST_TEST_ASSERT_EQ_INT(3, fake.read_calls);
    HOST_TEST_ASSERT_EQ_INT(CRYSTAL_CHAR_SERVO_ANGLE, fake.reads[2]);

    grinder_session_tick(&session, 8000);

    HOST_TEST_ASSERT_EQ_INT(3, fake.read_calls);
}

static void failed_idle_fallback_read_fails_without_reading_parameters(void)
{
    fake_transport_t fake;
    grinder_session_t session;
    initialize_connected_control_session(&session, &fake);
    const grinder_params_t params = {.grind = 830, .motor = 1200, .feed = 88};
    begin_idle_fallback_read(&session, &params);

    grinder_session_on_read(&session, CRYSTAL_CHAR_SYS_STATE, NULL, 0, false);

    grinder_device_event_t event;
    HOST_TEST_ASSERT_TRUE(grinder_session_take_operation_completion(&session, &event));
    HOST_TEST_ASSERT_EQ_INT(GRINDER_DEVICE_OPERATION_SET_PARAMS, event.operation);
    HOST_TEST_ASSERT_EQ_INT(GRINDER_DEVICE_RESULT_FAILED, event.result);
    HOST_TEST_ASSERT_EQ_INT(2, fake.read_calls);
    HOST_TEST_ASSERT_EQ_INT(4, fake.write_calls);
}

static void unanswered_idle_fallback_read_times_out_after_five_seconds(void)
{
    fake_transport_t fake;
    grinder_session_t session;
    initialize_connected_control_session(&session, &fake);
    const grinder_params_t params = {.grind = 830, .motor = 1200, .feed = 88};
    begin_idle_fallback_read(&session, &params);
    grinder_session_tick(&session, 7000);
    grinder_device_event_t event;

    grinder_session_tick(&session, 11999);
    HOST_TEST_ASSERT_TRUE(!grinder_session_take_operation_completion(&session, &event));
    grinder_session_tick(&session, 12000);

    HOST_TEST_ASSERT_TRUE(grinder_session_take_operation_completion(&session, &event));
    HOST_TEST_ASSERT_EQ_INT(GRINDER_DEVICE_RESULT_TIMEOUT, event.result);
    HOST_TEST_ASSERT_EQ_INT(2, fake.read_calls);
    HOST_TEST_ASSERT_EQ_INT(4, fake.write_calls);
}

static void failed_readback_is_retried_after_three_hundred_ms(void)
{
    fake_transport_t fake;
    grinder_session_t session;
    initialize_connected_control_session(&session, &fake);
    const grinder_params_t params = {.grind = 830, .motor = 1200, .feed = 88};
    begin_parameter_readback(&session, &params);
    const uint8_t motor[] = {0x04, 0xB0};
    const uint8_t feed[] = {0, 88};

    grinder_session_on_read(&session, CRYSTAL_CHAR_SERVO_ANGLE, NULL, 0, false);
    grinder_session_on_read(&session, CRYSTAL_CHAR_MT_RPM, motor, 2, true);
    grinder_session_on_read(&session, CRYSTAL_CHAR_XD_RPM, feed, 2, true);
    grinder_session_tick(&session, 1000);
    grinder_session_tick(&session, 1299);
    HOST_TEST_ASSERT_EQ_INT(4, fake.read_calls);

    grinder_session_tick(&session, 1300);

    HOST_TEST_ASSERT_EQ_INT(5, fake.read_calls);
    HOST_TEST_ASSERT_EQ_INT(CRYSTAL_CHAR_SERVO_ANGLE, fake.reads[4]);
    HOST_TEST_ASSERT_EQ_INT(4, fake.write_calls);
}

static void malformed_readback_preserves_the_last_value_and_is_retried(void)
{
    fake_transport_t fake;
    grinder_session_t session;
    initialize_connected_control_session(&session, &fake);
    session.snapshot.feed = 20;
    session.snapshot.feed_valid = true;
    const grinder_params_t params = {.grind = 830, .motor = 1200, .feed = 88};
    begin_parameter_readback(&session, &params);
    const uint8_t servo[] = {0x03, 0x3E};
    const uint8_t motor[] = {0x04, 0xB0};
    const uint8_t malformed[] = {0, 88, 0};
    grinder_session_on_read(&session, CRYSTAL_CHAR_SERVO_ANGLE, servo, 2, true);
    grinder_session_on_read(&session, CRYSTAL_CHAR_MT_RPM, motor, 2, true);

    grinder_session_on_read(&session, CRYSTAL_CHAR_XD_RPM,
                            malformed, sizeof(malformed), true);

    HOST_TEST_ASSERT_TRUE(grinder_session_snapshot(&session)->feed_valid);
    HOST_TEST_ASSERT_EQ_INT(20, grinder_session_snapshot(&session)->feed);
    grinder_device_event_t event;
    HOST_TEST_ASSERT_TRUE(!grinder_session_take_operation_completion(&session, &event));
    grinder_session_tick(&session, 1000);
    grinder_session_tick(&session, 1300);
    HOST_TEST_ASSERT_EQ_INT(5, fake.read_calls);
    HOST_TEST_ASSERT_EQ_INT(CRYSTAL_CHAR_SERVO_ANGLE, fake.reads[4]);
}

static void mismatched_readback_retries_after_three_hundred_ms(void)
{
    fake_transport_t fake;
    grinder_session_t session;
    initialize_connected_control_session(&session, &fake);
    const grinder_params_t params = {.grind = 830, .motor = 1200, .feed = 88};
    grinder_session_set_params(&session, &params);
    const uint8_t idle[] = {0, 0};
    grinder_session_on_read(&session, CRYSTAL_CHAR_SYS_STATE, idle, 2, true);
    const crystal_characteristic_t writes[] = {
        CRYSTAL_CHAR_TF_ANGLE, CRYSTAL_CHAR_BOOT_SIGN,
        CRYSTAL_CHAR_MT_RPM, CRYSTAL_CHAR_XD_RPM,
    };
    for (size_t i = 0; i < 4; ++i) {
        grinder_session_on_write(&session, writes[i], true);
        if (i < 3) {
            grinder_session_tick(&session, 1000 + i * 300);
            grinder_session_tick(&session, 1300 + i * 300);
        }
    }
    grinder_session_tick(&session, 2200);
    grinder_session_on_notify(&session, CRYSTAL_CHAR_SYS_STATE, idle, 2);
    const uint8_t wrong[] = {0, 1};
    const uint8_t motor[] = {0x04, 0xB0};
    const uint8_t feed[] = {0, 88};
    grinder_session_on_read(&session, CRYSTAL_CHAR_SERVO_ANGLE, wrong, 2, true);
    grinder_session_on_read(&session, CRYSTAL_CHAR_MT_RPM, motor, 2, true);
    grinder_session_on_read(&session, CRYSTAL_CHAR_XD_RPM, feed, 2, true);
    grinder_device_event_t event;
    HOST_TEST_ASSERT_TRUE(!grinder_session_take_operation_completion(&session, &event));

    grinder_session_tick(&session, 2200);
    grinder_session_tick(&session, 2499);
    HOST_TEST_ASSERT_EQ_INT(4, fake.read_calls);
    grinder_session_tick(&session, 2500);
    HOST_TEST_ASSERT_EQ_INT(5, fake.read_calls);
    HOST_TEST_ASSERT_EQ_INT(CRYSTAL_CHAR_SERVO_ANGLE, fake.reads[4]);
    HOST_TEST_ASSERT_EQ_INT(4, fake.write_calls);
}

static void persistent_readback_mismatch_fails_at_the_three_second_deadline(void)
{
    fake_transport_t fake;
    grinder_session_t session;
    initialize_connected_control_session(&session, &fake);
    const grinder_params_t params = {.grind = 830, .motor = 1200, .feed = 88};
    grinder_session_set_params(&session, &params);
    const uint8_t idle[] = {0, 0};
    grinder_session_on_read(&session, CRYSTAL_CHAR_SYS_STATE, idle, 2, true);
    const crystal_characteristic_t writes[] = {
        CRYSTAL_CHAR_TF_ANGLE, CRYSTAL_CHAR_BOOT_SIGN,
        CRYSTAL_CHAR_MT_RPM, CRYSTAL_CHAR_XD_RPM,
    };
    for (size_t i = 0; i < 4; ++i) {
        grinder_session_on_write(&session, writes[i], true);
        if (i < 3) {
            grinder_session_tick(&session, i * 300);
            grinder_session_tick(&session, i * 300 + 300);
        }
    }
    grinder_session_tick(&session, 1000);
    grinder_session_on_notify(&session, CRYSTAL_CHAR_SYS_STATE, idle, 2);
    const uint8_t wrong[] = {0, 1};
    const uint8_t motor[] = {0x04, 0xB0};
    const uint8_t feed[] = {0, 88};
    grinder_session_on_read(&session, CRYSTAL_CHAR_SERVO_ANGLE, wrong, 2, true);
    grinder_session_on_read(&session, CRYSTAL_CHAR_MT_RPM, motor, 2, true);
    grinder_session_on_read(&session, CRYSTAL_CHAR_XD_RPM, feed, 2, true);
    grinder_session_tick(&session, 1000);
    grinder_device_event_t event;

    grinder_session_tick(&session, 3999);
    HOST_TEST_ASSERT_TRUE(!grinder_session_take_operation_completion(&session, &event));
    grinder_session_tick(&session, 4000);

    HOST_TEST_ASSERT_TRUE(grinder_session_take_operation_completion(&session, &event));
    HOST_TEST_ASSERT_EQ_INT(GRINDER_DEVICE_OPERATION_SET_PARAMS, event.operation);
    HOST_TEST_ASSERT_EQ_INT(GRINDER_DEVICE_RESULT_FAILED, event.result);
    HOST_TEST_ASSERT_EQ_INT(4, fake.write_calls);
}

static void active_or_unknown_preflight_rejects_parameter_writes(void)
{
    static const uint8_t states[][2] = {{0, 1}, {0, 2}};
    static const grinder_device_result_t results[] = {
        GRINDER_DEVICE_RESULT_NOT_IDLE, GRINDER_DEVICE_RESULT_STATE_UNKNOWN,
    };
    for (size_t i = 0; i < 2; ++i) {
        fake_transport_t fake;
        grinder_session_t session;
        initialize_connected_control_session(&session, &fake);
        const grinder_params_t params = {.grind = 830, .motor = 1200, .feed = 88};
        grinder_session_set_params(&session, &params);

        grinder_session_on_read(&session, CRYSTAL_CHAR_SYS_STATE, states[i], 2, true);

        grinder_device_event_t event;
        HOST_TEST_ASSERT_EQ_INT(0, fake.write_calls);
        HOST_TEST_ASSERT_TRUE(grinder_session_take_operation_completion(&session, &event));
        HOST_TEST_ASSERT_EQ_INT(results[i], event.result);
    }
}

static void failed_idle_preflight_cannot_start_parameter_writes(void)
{
    fake_transport_t fake;
    grinder_session_t session;
    initialize_connected_control_session(&session, &fake);
    const grinder_params_t params = {.grind = 830, .motor = 1200, .feed = 88};
    grinder_session_set_params(&session, &params);

    grinder_session_on_read(&session, CRYSTAL_CHAR_SYS_STATE, NULL, 0, false);

    grinder_device_event_t event;
    HOST_TEST_ASSERT_EQ_INT(0, fake.write_calls);
    HOST_TEST_ASSERT_TRUE(grinder_session_take_operation_completion(&session, &event));
    HOST_TEST_ASSERT_EQ_INT(GRINDER_DEVICE_RESULT_FAILED, event.result);
}

static void failed_parameter_write_stops_the_sequence_without_starting(void)
{
    fake_transport_t fake;
    grinder_session_t session;
    initialize_connected_control_session(&session, &fake);
    const grinder_params_t params = {.grind = 830, .motor = 1200, .feed = 88};
    grinder_session_set_params(&session, &params);
    const uint8_t idle[] = {0, 0};
    grinder_session_on_read(&session, CRYSTAL_CHAR_SYS_STATE, idle, 2, true);

    grinder_session_on_write(&session, CRYSTAL_CHAR_TF_ANGLE, false);
    grinder_session_tick(&session, 1000);
    grinder_session_tick(&session, 2000);

    grinder_device_event_t event;
    HOST_TEST_ASSERT_TRUE(grinder_session_take_operation_completion(&session, &event));
    HOST_TEST_ASSERT_EQ_INT(GRINDER_DEVICE_OPERATION_SET_PARAMS, event.operation);
    HOST_TEST_ASSERT_EQ_INT(GRINDER_DEVICE_RESULT_FAILED, event.result);
    HOST_TEST_ASSERT_EQ_INT(1, fake.write_calls);
}

static void unanswered_idle_preflight_times_out_after_five_seconds(void)
{
    fake_transport_t fake;
    grinder_session_t session;
    initialize_connected_control_session(&session, &fake);
    const grinder_params_t params = {.grind = 830, .motor = 1200, .feed = 88};
    grinder_session_set_params(&session, &params);
    grinder_session_tick(&session, 1000);
    grinder_device_event_t event;

    grinder_session_tick(&session, 5999);
    HOST_TEST_ASSERT_TRUE(!grinder_session_take_operation_completion(&session, &event));
    grinder_session_tick(&session, 6000);

    HOST_TEST_ASSERT_TRUE(grinder_session_take_operation_completion(&session, &event));
    HOST_TEST_ASSERT_EQ_INT(GRINDER_DEVICE_RESULT_TIMEOUT, event.result);
    HOST_TEST_ASSERT_EQ_INT(0, fake.write_calls);
}

static void start_rechecks_idle_and_writes_only_smart_start(void)
{
    fake_transport_t fake;
    grinder_session_t session;
    initialize_connected_control_session(&session, &fake);

    HOST_TEST_ASSERT_EQ_INT(GRINDER_DEVICE_RESULT_OK,
                            grinder_session_start(&session));
    HOST_TEST_ASSERT_EQ_INT(1, fake.read_calls);
    HOST_TEST_ASSERT_EQ_INT(CRYSTAL_CHAR_SYS_STATE, fake.reads[0]);
    HOST_TEST_ASSERT_EQ_INT(0, fake.write_calls);
    const uint8_t idle[] = {0, 0};
    grinder_session_on_read(&session, CRYSTAL_CHAR_SYS_STATE, idle, 2, true);

    HOST_TEST_ASSERT_EQ_INT(1, fake.write_calls);
    HOST_TEST_ASSERT_EQ_INT(CRYSTAL_CHAR_BOOT_SIGN, fake.writes[0]);
    const uint8_t start[] = {0, 3};
    HOST_TEST_ASSERT_BYTES(start, fake.write_values[0], 2);
    grinder_session_on_write(&session, CRYSTAL_CHAR_BOOT_SIGN, true);

    grinder_device_event_t event;
    HOST_TEST_ASSERT_TRUE(grinder_session_take_operation_completion(&session, &event));
    HOST_TEST_ASSERT_EQ_INT(GRINDER_DEVICE_OPERATION_START, event.operation);
    HOST_TEST_ASSERT_EQ_INT(GRINDER_DEVICE_RESULT_OK, event.result);
    HOST_TEST_ASSERT_EQ_INT(GRINDER_ACTIVITY_IDLE,
                            grinder_session_snapshot(&session)->activity);
}

static void stop_writes_only_stop_and_waits_for_a_real_idle_notification(void)
{
    fake_transport_t fake;
    grinder_session_t session;
    initialize_connected_control_session(&session, &fake);
    session.snapshot.activity = GRINDER_ACTIVITY_ACTIVE;

    HOST_TEST_ASSERT_EQ_INT(GRINDER_DEVICE_RESULT_OK,
                            grinder_session_stop(&session));

    HOST_TEST_ASSERT_EQ_INT(0, fake.read_calls);
    HOST_TEST_ASSERT_EQ_INT(1, fake.write_calls);
    HOST_TEST_ASSERT_EQ_INT(CRYSTAL_CHAR_BOOT_SIGN, fake.writes[0]);
    const uint8_t stop[] = {0, 4};
    HOST_TEST_ASSERT_BYTES(stop, fake.write_values[0], 2);
    grinder_session_on_write(&session, CRYSTAL_CHAR_BOOT_SIGN, true);
    grinder_device_event_t event;
    HOST_TEST_ASSERT_TRUE(grinder_session_take_operation_completion(&session, &event));
    HOST_TEST_ASSERT_EQ_INT(GRINDER_DEVICE_OPERATION_STOP, event.operation);
    HOST_TEST_ASSERT_EQ_INT(GRINDER_DEVICE_RESULT_OK, event.result);
    HOST_TEST_ASSERT_EQ_INT(GRINDER_ACTIVITY_ACTIVE,
                            grinder_session_snapshot(&session)->activity);
}

static void stale_control_callbacks_cannot_interleave_the_write_sequence(void)
{
    fake_transport_t fake;
    grinder_session_t session;
    initialize_connected_control_session(&session, &fake);
    const grinder_params_t params = {.grind = 830, .motor = 1200, .feed = 88};
    grinder_session_set_params(&session, &params);
    const uint8_t idle[] = {0, 0};
    grinder_session_on_read(&session, CRYSTAL_CHAR_SYS_STATE, idle, 2, true);
    HOST_TEST_ASSERT_EQ_INT(1, fake.write_calls);

    grinder_session_on_read(&session, CRYSTAL_CHAR_SYS_STATE, idle, 2, true);
    grinder_session_on_write(&session, CRYSTAL_CHAR_BOOT_SIGN, true);
    grinder_session_tick(&session, 1000);
    grinder_session_tick(&session, 1300);
    HOST_TEST_ASSERT_EQ_INT(1, fake.write_calls);

    grinder_session_on_write(&session, CRYSTAL_CHAR_TF_ANGLE, true);
    grinder_session_tick(&session, 1300);
    grinder_session_tick(&session, 1600);
    HOST_TEST_ASSERT_EQ_INT(2, fake.write_calls);
    HOST_TEST_ASSERT_EQ_INT(CRYSTAL_CHAR_BOOT_SIGN, fake.writes[1]);
}

static void control_operations_cannot_overlap_an_active_parameter_sync(void)
{
    fake_transport_t fake;
    grinder_session_t session;
    initialize_connected_control_session(&session, &fake);
    const grinder_params_t params = {.grind = 830, .motor = 1200, .feed = 88};
    grinder_session_set_params(&session, &params);

    HOST_TEST_ASSERT_EQ_INT(GRINDER_DEVICE_RESULT_BUSY,
                            grinder_session_start(&session));
    HOST_TEST_ASSERT_EQ_INT(GRINDER_DEVICE_RESULT_BUSY,
                            grinder_session_stop(&session));
    HOST_TEST_ASSERT_EQ_INT(1, fake.read_calls);
    HOST_TEST_ASSERT_EQ_INT(0, fake.write_calls);
}

static void unconsumed_completion_blocks_control_until_the_result_is_taken(void)
{
    fake_transport_t fake;
    grinder_session_t session;
    initialize_connected_control_session(&session, &fake);
    grinder_session_start(&session);
    const uint8_t idle[] = {0, 0};
    grinder_session_on_read(&session, CRYSTAL_CHAR_SYS_STATE, idle, 2, true);
    grinder_session_on_write(&session, CRYSTAL_CHAR_BOOT_SIGN, true);

    HOST_TEST_ASSERT_EQ_INT(GRINDER_DEVICE_RESULT_BUSY,
                            grinder_session_stop(&session));
    HOST_TEST_ASSERT_EQ_INT(1, fake.write_calls);
    grinder_device_event_t event;
    HOST_TEST_ASSERT_TRUE(grinder_session_take_operation_completion(&session, &event));
    HOST_TEST_ASSERT_EQ_INT(GRINDER_DEVICE_RESULT_OK,
                            grinder_session_stop(&session));
    HOST_TEST_ASSERT_EQ_INT(2, fake.write_calls);
    const uint8_t stop[] = {0, 4};
    HOST_TEST_ASSERT_BYTES(stop, fake.write_values[1], 2);
}

static void disconnect_cancels_control_and_late_write_success_is_ignored(void)
{
    fake_transport_t fake;
    grinder_session_t session;
    initialize_connected_control_session(&session, &fake);
    grinder_session_start(&session);
    const uint8_t idle[] = {0, 0};
    grinder_session_on_read(&session, CRYSTAL_CHAR_SYS_STATE, idle, 2, true);
    HOST_TEST_ASSERT_EQ_INT(1, fake.write_calls);

    grinder_session_on_disconnected(&session, 1000);
    grinder_device_event_t event;
    HOST_TEST_ASSERT_TRUE(grinder_session_take_operation_completion(&session, &event));
    HOST_TEST_ASSERT_EQ_INT(GRINDER_DEVICE_OPERATION_START, event.operation);
    HOST_TEST_ASSERT_EQ_INT(GRINDER_DEVICE_RESULT_DISCONNECTED, event.result);

    grinder_session_on_write(&session, CRYSTAL_CHAR_BOOT_SIGN, true);
    HOST_TEST_ASSERT_TRUE(!grinder_session_take_operation_completion(&session, &event));
    HOST_TEST_ASSERT_EQ_INT(1, fake.write_calls);
}

int main(void)
{
    HOST_TEST_RUN(paired_device_automatically_connects_to_its_saved_address);
    HOST_TEST_RUN(new_device_connects_only_after_explicit_pair_request);
    HOST_TEST_RUN(connected_link_starts_crystal_service_discovery);
    HOST_TEST_RUN(subscriptions_follow_the_ios_validated_order_one_at_a_time);
    HOST_TEST_RUN(initial_reads_follow_the_ios_validated_order_one_at_a_time);
    HOST_TEST_RUN(successful_initial_reads_publish_the_connected_snapshot);
    HOST_TEST_RUN(undefined_system_state_is_unknown_but_does_not_block_pairing);
    HOST_TEST_RUN(required_system_state_subscription_failure_aborts_initialization);
    HOST_TEST_RUN(unavailable_system_state_aborts_initialization);
    HOST_TEST_RUN(optional_initial_read_failures_keep_the_connection_but_invalidate_fields);
    HOST_TEST_RUN(notifications_update_the_connected_snapshot);
    HOST_TEST_RUN(late_notifications_after_disconnect_are_ignored);
    HOST_TEST_RUN(unexpected_disconnect_reconnects_after_one_second_and_reinitializes);
    HOST_TEST_RUN(automatic_reconnect_backoff_is_exposed_while_waiting);
    HOST_TEST_RUN(reconnect_backoff_stops_after_the_thirty_second_window);
    HOST_TEST_RUN(failed_connect_attempt_does_not_shorten_the_next_attempt_timeout);
    HOST_TEST_RUN(connect_timeout_and_callback_share_one_backoff_interval);
    HOST_TEST_RUN(intentional_disconnect_waits_until_the_next_cold_start);
    HOST_TEST_RUN(incomplete_required_discovery_is_rejected_before_subscription);
    HOST_TEST_RUN(unsubscribable_optional_characteristics_are_skipped);
    HOST_TEST_RUN(pairing_is_persisted_only_after_complete_initialization);
    HOST_TEST_RUN(pairing_storage_failure_rejects_candidate_and_preserves_old_pairing);
    HOST_TEST_RUN(late_discovery_after_disconnect_does_not_restart_initialization);
    HOST_TEST_RUN(out_of_order_subscription_result_does_not_advance_the_session);
    HOST_TEST_RUN(out_of_order_read_result_does_not_change_the_snapshot);
    HOST_TEST_RUN(disconnect_invalidates_all_values_from_the_old_link);
    HOST_TEST_RUN(new_pairing_connect_timeout_cancels_without_automatic_retry);
    HOST_TEST_RUN(required_initial_read_timeout_aborts_after_five_seconds);
    HOST_TEST_RUN(explicit_reconnect_restores_the_saved_target_without_repairing);
    HOST_TEST_RUN(failed_reconnect_cannot_retain_values_from_the_old_link);
    HOST_TEST_RUN(parameter_sync_reads_idle_before_writing_any_parameter);
    HOST_TEST_RUN(idle_parameter_sync_writes_the_big_endian_target_first);
    HOST_TEST_RUN(parameter_writes_are_serial_and_separated_by_three_hundred_ms);
    HOST_TEST_RUN(parameter_sync_waits_for_idle_before_all_three_readbacks_match);
    HOST_TEST_RUN(a_second_parameter_sync_restarts_with_idle_preflight);
    HOST_TEST_RUN(missing_idle_notification_triggers_a_state_read_after_six_seconds);
    HOST_TEST_RUN(idle_fallback_read_starts_the_three_parameter_readback);
    HOST_TEST_RUN(active_idle_fallback_is_read_again_after_one_second);
    HOST_TEST_RUN(idle_notification_cancels_a_pending_fallback_retry);
    HOST_TEST_RUN(failed_idle_fallback_read_fails_without_reading_parameters);
    HOST_TEST_RUN(unanswered_idle_fallback_read_times_out_after_five_seconds);
    HOST_TEST_RUN(failed_readback_is_retried_after_three_hundred_ms);
    HOST_TEST_RUN(malformed_readback_preserves_the_last_value_and_is_retried);
    HOST_TEST_RUN(mismatched_readback_retries_after_three_hundred_ms);
    HOST_TEST_RUN(persistent_readback_mismatch_fails_at_the_three_second_deadline);
    HOST_TEST_RUN(active_or_unknown_preflight_rejects_parameter_writes);
    HOST_TEST_RUN(failed_idle_preflight_cannot_start_parameter_writes);
    HOST_TEST_RUN(failed_parameter_write_stops_the_sequence_without_starting);
    HOST_TEST_RUN(unanswered_idle_preflight_times_out_after_five_seconds);
    HOST_TEST_RUN(start_rechecks_idle_and_writes_only_smart_start);
    HOST_TEST_RUN(stop_writes_only_stop_and_waits_for_a_real_idle_notification);
    HOST_TEST_RUN(stale_control_callbacks_cannot_interleave_the_write_sequence);
    HOST_TEST_RUN(control_operations_cannot_overlap_an_active_parameter_sync);
    HOST_TEST_RUN(unconsumed_completion_blocks_control_until_the_result_is_taken);
    HOST_TEST_RUN(disconnect_cancels_control_and_late_write_success_is_ignored);
    return host_test_report("grinder_session");
}
