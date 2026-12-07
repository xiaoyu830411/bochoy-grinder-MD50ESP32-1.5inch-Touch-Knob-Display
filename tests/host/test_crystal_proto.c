#include "crystal_proto.h"
#include "host_test.h"

static void assert_encoding(uint16_t value, uint8_t high, uint8_t low)
{
    const uint8_t expected[CRYSTAL_PROTO_VALUE_SIZE] = {high, low};
    uint8_t actual[CRYSTAL_PROTO_VALUE_SIZE];

    crystal_proto_encode(value, actual);

    HOST_TEST_ASSERT_BYTES(expected, actual, CRYSTAL_PROTO_VALUE_SIZE);
}

static void smart_start_vector_encodes_to_00_03(void)
{
    assert_encoding(3, 0x00, 0x03);
}

static void stop_vector_encodes_to_00_04(void)
{
    assert_encoding(4, 0x00, 0x04);
}

static void apply_grind_vector_encodes_to_00_05(void)
{
    assert_encoding(5, 0x00, 0x05);
}

static void target_grind_vector_encodes_830_to_03_3e(void)
{
    assert_encoding(830, 0x03, 0x3E);
}

static void motor_vector_encodes_1200_to_04_b0(void)
{
    assert_encoding(1200, 0x04, 0xB0);
}

static void feed_vector_encodes_88_to_00_58(void)
{
    assert_encoding(88, 0x00, 0x58);
}

static void upper_boundary_vector_encodes_1500_to_05_dc(void)
{
    assert_encoding(1500, 0x05, 0xDC);
}

static void assert_decoding(uint16_t expected, uint8_t high, uint8_t low)
{
    const uint8_t data[CRYSTAL_PROTO_VALUE_SIZE] = {high, low};
    uint16_t actual = 0xFFFF;

    HOST_TEST_ASSERT_TRUE(crystal_proto_decode(data, sizeof(data), &actual));
    HOST_TEST_ASSERT_EQ_INT(expected, actual);
}

static void smart_start_vector_decodes_00_03_to_3(void)
{
    assert_decoding(3, 0x00, 0x03);
}

static void stop_vector_decodes_00_04_to_4(void)
{
    assert_decoding(4, 0x00, 0x04);
}

static void apply_grind_vector_decodes_00_05_to_5(void)
{
    assert_decoding(5, 0x00, 0x05);
}

static void target_grind_vector_decodes_03_3e_to_830(void)
{
    assert_decoding(830, 0x03, 0x3E);
}

static void motor_vector_decodes_04_b0_to_1200(void)
{
    assert_decoding(1200, 0x04, 0xB0);
}

static void feed_vector_decodes_00_58_to_88(void)
{
    assert_decoding(88, 0x00, 0x58);
}

static void upper_boundary_vector_decodes_05_dc_to_1500(void)
{
    assert_decoding(1500, 0x05, 0xDC);
}

static void decode_rejects_lengths_other_than_two_without_writing_output(void)
{
    const uint8_t data[] = {0x03, 0x3E, 0x00};
    uint16_t output = 0xBEEF;

    HOST_TEST_ASSERT_TRUE(!crystal_proto_decode(data, 0, &output));
    HOST_TEST_ASSERT_TRUE(!crystal_proto_decode(data, 1, &output));
    HOST_TEST_ASSERT_TRUE(!crystal_proto_decode(data, 3, &output));
    HOST_TEST_ASSERT_EQ_INT(0xBEEF, output);
}

static void service_uuid_matches_protocol(void)
{
    HOST_TEST_ASSERT_STREQ("7fa2d10c-12f3-4b9e-9d77-1a9b65432100",
                           CRYSTAL_PROTO_SERVICE_UUID);
}

static void characteristic_uuids_match_their_protocol_suffixes(void)
{
    const char *expected[CRYSTAL_CHAR_COUNT] = {
        "7fa2d10c-12f3-4b9e-9d77-1a9b65432101",
        "7fa2d10c-12f3-4b9e-9d77-1a9b65432102",
        "7fa2d10c-12f3-4b9e-9d77-1a9b65432103",
        "7fa2d10c-12f3-4b9e-9d77-1a9b65432104",
        "7fa2d10c-12f3-4b9e-9d77-1a9b65432105",
        "7fa2d10c-12f3-4b9e-9d77-1a9b65432106",
    };

    for (int i = 0; i < CRYSTAL_CHAR_COUNT; ++i) {
        HOST_TEST_ASSERT_STREQ(expected[i],
                               crystal_proto_characteristic_uuid(
                                   (crystal_characteristic_t)i));
    }
}

static void motor_register_accepts_only_0_through_1500(void)
{
    HOST_TEST_ASSERT_TRUE(crystal_proto_value_in_range(CRYSTAL_CHAR_MT_RPM, 0));
    HOST_TEST_ASSERT_TRUE(crystal_proto_value_in_range(CRYSTAL_CHAR_MT_RPM, 1500));
    HOST_TEST_ASSERT_TRUE(!crystal_proto_value_in_range(CRYSTAL_CHAR_MT_RPM, -1));
    HOST_TEST_ASSERT_TRUE(!crystal_proto_value_in_range(CRYSTAL_CHAR_MT_RPM, 1501));
}

static void feed_register_accepts_only_0_through_150(void)
{
    HOST_TEST_ASSERT_TRUE(crystal_proto_value_in_range(CRYSTAL_CHAR_XD_RPM, 0));
    HOST_TEST_ASSERT_TRUE(crystal_proto_value_in_range(CRYSTAL_CHAR_XD_RPM, 150));
    HOST_TEST_ASSERT_TRUE(!crystal_proto_value_in_range(CRYSTAL_CHAR_XD_RPM, -1));
    HOST_TEST_ASSERT_TRUE(!crystal_proto_value_in_range(CRYSTAL_CHAR_XD_RPM, 151));
}

static void target_grind_register_accepts_only_0_through_1500(void)
{
    HOST_TEST_ASSERT_TRUE(crystal_proto_value_in_range(CRYSTAL_CHAR_TF_ANGLE, 0));
    HOST_TEST_ASSERT_TRUE(crystal_proto_value_in_range(CRYSTAL_CHAR_TF_ANGLE, 1500));
    HOST_TEST_ASSERT_TRUE(!crystal_proto_value_in_range(CRYSTAL_CHAR_TF_ANGLE, -1));
    HOST_TEST_ASSERT_TRUE(!crystal_proto_value_in_range(CRYSTAL_CHAR_TF_ANGLE, 1501));
}

static void command_register_raw_range_is_only_0_through_10(void)
{
    HOST_TEST_ASSERT_TRUE(crystal_proto_value_in_range(CRYSTAL_CHAR_BOOT_SIGN, 0));
    HOST_TEST_ASSERT_TRUE(crystal_proto_value_in_range(CRYSTAL_CHAR_BOOT_SIGN, 10));
    HOST_TEST_ASSERT_TRUE(!crystal_proto_value_in_range(CRYSTAL_CHAR_BOOT_SIGN, -1));
    HOST_TEST_ASSERT_TRUE(!crystal_proto_value_in_range(CRYSTAL_CHAR_BOOT_SIGN, 11));
}

static void state_and_current_grind_registers_reject_writes(void)
{
    HOST_TEST_ASSERT_TRUE(!crystal_proto_value_in_range(CRYSTAL_CHAR_SYS_STATE, 0));
    HOST_TEST_ASSERT_TRUE(!crystal_proto_value_in_range(CRYSTAL_CHAR_SYS_STATE, 1));
    HOST_TEST_ASSERT_TRUE(!crystal_proto_value_in_range(CRYSTAL_CHAR_SERVO_ANGLE, 0));
    HOST_TEST_ASSERT_TRUE(!crystal_proto_value_in_range(CRYSTAL_CHAR_SERVO_ANGLE, 1500));
}

static void unknown_characteristic_has_no_writable_range(void)
{
    HOST_TEST_ASSERT_TRUE(!crystal_proto_value_in_range(CRYSTAL_CHAR_COUNT, 0));
}

static void command_constants_match_protocol(void)
{
    HOST_TEST_ASSERT_EQ_INT(1, CRYSTAL_COMMAND_START_MANUAL);
    HOST_TEST_ASSERT_EQ_INT(2, CRYSTAL_COMMAND_START_TIMED);
    HOST_TEST_ASSERT_EQ_INT(3, CRYSTAL_COMMAND_START_SMART);
    HOST_TEST_ASSERT_EQ_INT(4, CRYSTAL_COMMAND_STOP);
    HOST_TEST_ASSERT_EQ_INT(5, CRYSTAL_COMMAND_APPLY_GRIND);
}

static void only_commands_1_through_5_are_defined(void)
{
    for (int32_t command = 1; command <= 5; ++command) {
        HOST_TEST_ASSERT_TRUE(crystal_proto_command_is_defined(command));
    }

    HOST_TEST_ASSERT_TRUE(!crystal_proto_command_is_defined(-1));
    HOST_TEST_ASSERT_TRUE(!crystal_proto_command_is_defined(0));
    HOST_TEST_ASSERT_TRUE(!crystal_proto_command_is_defined(6));
    HOST_TEST_ASSERT_TRUE(!crystal_proto_command_is_defined(10));
}

int main(void)
{
    HOST_TEST_RUN(smart_start_vector_encodes_to_00_03);
    HOST_TEST_RUN(stop_vector_encodes_to_00_04);
    HOST_TEST_RUN(apply_grind_vector_encodes_to_00_05);
    HOST_TEST_RUN(target_grind_vector_encodes_830_to_03_3e);
    HOST_TEST_RUN(motor_vector_encodes_1200_to_04_b0);
    HOST_TEST_RUN(feed_vector_encodes_88_to_00_58);
    HOST_TEST_RUN(upper_boundary_vector_encodes_1500_to_05_dc);
    HOST_TEST_RUN(smart_start_vector_decodes_00_03_to_3);
    HOST_TEST_RUN(stop_vector_decodes_00_04_to_4);
    HOST_TEST_RUN(apply_grind_vector_decodes_00_05_to_5);
    HOST_TEST_RUN(target_grind_vector_decodes_03_3e_to_830);
    HOST_TEST_RUN(motor_vector_decodes_04_b0_to_1200);
    HOST_TEST_RUN(feed_vector_decodes_00_58_to_88);
    HOST_TEST_RUN(upper_boundary_vector_decodes_05_dc_to_1500);
    HOST_TEST_RUN(decode_rejects_lengths_other_than_two_without_writing_output);
    HOST_TEST_RUN(service_uuid_matches_protocol);
    HOST_TEST_RUN(characteristic_uuids_match_their_protocol_suffixes);
    HOST_TEST_RUN(motor_register_accepts_only_0_through_1500);
    HOST_TEST_RUN(feed_register_accepts_only_0_through_150);
    HOST_TEST_RUN(target_grind_register_accepts_only_0_through_1500);
    HOST_TEST_RUN(command_register_raw_range_is_only_0_through_10);
    HOST_TEST_RUN(state_and_current_grind_registers_reject_writes);
    HOST_TEST_RUN(unknown_characteristic_has_no_writable_range);
    HOST_TEST_RUN(command_constants_match_protocol);
    HOST_TEST_RUN(only_commands_1_through_5_are_defined);

    return host_test_report("crystal_proto");
}
