#include "gateway_discovery.h"

#include "host_test.h"

#include <string.h>

static void connected_payload_is_one_29_byte_legacy_advertisement(void)
{
    static const uint8_t expected[GATEWAY_DISCOVERY_PAYLOAD_CAPACITY] = {
        0x02, 0x01, 0x06,
        0x0f, 0x09,
        'B', 'O', 'C', 'H', 'O', 'Y', '-', 'G', 'W', '-', '8', 'F', '2', 'C',
        0x09, 0x16, 0xb0, 0xfc, 192, 168, 1, 50, 0x1f, 0x90,
    };
    uint8_t output[GATEWAY_DISCOVERY_PAYLOAD_CAPACITY];
    size_t length = 0;

    HOST_TEST_ASSERT_TRUE(gateway_discovery_encode(
        "BOCHOY-GW-8F2C", "192.168.1.50", 8080, output, &length));
    HOST_TEST_ASSERT_EQ_INT(29, length);
    HOST_TEST_ASSERT_TRUE(memcmp(expected, output, sizeof(expected)) == 0);
}

static void no_ip_omits_service_data_without_using_a_scan_response(void)
{
    uint8_t output[GATEWAY_DISCOVERY_PAYLOAD_CAPACITY];
    size_t length = 0;

    HOST_TEST_ASSERT_TRUE(gateway_discovery_encode(
        "BOCHOY-GW-8F2C", NULL, 8080, output, &length));
    HOST_TEST_ASSERT_EQ_INT(19, length);
    HOST_TEST_ASSERT_EQ_INT(0x0f, output[3]);
    HOST_TEST_ASSERT_EQ_INT(0x09, output[4]);
    HOST_TEST_ASSERT_EQ_INT('C', output[18]);
}

static void an_ip_change_updates_network_order_address_and_big_endian_port(void)
{
    uint8_t output[GATEWAY_DISCOVERY_PAYLOAD_CAPACITY];
    size_t length = 0;

    HOST_TEST_ASSERT_TRUE(gateway_discovery_encode(
        "BOCHOY-GW-0001", "10.20.30.40", 8080, output, &length));
    HOST_TEST_ASSERT_EQ_INT(29, length);
    HOST_TEST_ASSERT_EQ_INT(10, output[23]);
    HOST_TEST_ASSERT_EQ_INT(20, output[24]);
    HOST_TEST_ASSERT_EQ_INT(30, output[25]);
    HOST_TEST_ASSERT_EQ_INT(40, output[26]);
    HOST_TEST_ASSERT_EQ_INT(0x1f, output[27]);
    HOST_TEST_ASSERT_EQ_INT(0x90, output[28]);
}

static void malformed_addresses_are_rejected_rather_than_broadcast(void)
{
    uint8_t output[GATEWAY_DISCOVERY_PAYLOAD_CAPACITY];
    size_t length = 0;

    HOST_TEST_ASSERT_TRUE(!gateway_discovery_encode(
        "BOCHOY-GW-8F2C", "192.168.1.256", 8080, output, &length));
    HOST_TEST_ASSERT_TRUE(!gateway_discovery_encode(
        "BOCHOY-GW-8F2C", "192.168.1", 8080, output, &length));
    HOST_TEST_ASSERT_TRUE(!gateway_discovery_encode(
        "BOCHOY-GW-8F2C", "192.168.1.2x", 8080, output, &length));
}

static void a_name_longer_than_the_legacy_budget_is_rejected(void)
{
    uint8_t output[GATEWAY_DISCOVERY_PAYLOAD_CAPACITY];
    size_t length = 0;

    HOST_TEST_ASSERT_TRUE(!gateway_discovery_encode(
        "BOCHOY-GW-8F2CX", "192.168.1.50", 8080, output, &length));
}

int main(void)
{
    HOST_TEST_RUN(connected_payload_is_one_29_byte_legacy_advertisement);
    HOST_TEST_RUN(no_ip_omits_service_data_without_using_a_scan_response);
    HOST_TEST_RUN(an_ip_change_updates_network_order_address_and_big_endian_port);
    HOST_TEST_RUN(malformed_addresses_are_rejected_rather_than_broadcast);
    HOST_TEST_RUN(a_name_longer_than_the_legacy_budget_is_rejected);
    return host_test_report("gateway_discovery");
}
