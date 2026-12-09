#include "captive_dns.h"

#include "host_test.h"

#include <string.h>

static uint16_t read_be16(const uint8_t *bytes)
{
    return (uint16_t)((uint16_t)bytes[0] << 8 | bytes[1]);
}

static void standard_a_query_redirects_to_the_gateway(void)
{
    static const uint8_t query[] = {
        0x12, 0x34, 0x01, 0x00, 0x00, 0x01,
        0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
        0x01, 'a', 0x03, 'c', 'o', 'm', 0x00,
        0x00, 0x01, 0x00, 0x01,
    };
    static const uint8_t expected_answer[] = {
        0xc0, 0x0c, 0x00, 0x01, 0x00, 0x01,
        0x00, 0x00, 0x00, 0x3c, 0x00, 0x04,
        192, 168, 8, 1,
    };
    uint8_t reply[128];

    const size_t length = captive_dns_build_reply(
        query, sizeof(query), reply, sizeof(reply));

    HOST_TEST_ASSERT_EQ_INT(sizeof(query) + sizeof(expected_answer), length);
    HOST_TEST_ASSERT_EQ_INT(0x1234, read_be16(reply));
    HOST_TEST_ASSERT_TRUE((reply[2] & 0x80) != 0);
    HOST_TEST_ASSERT_EQ_INT(1, read_be16(reply + 6));
    HOST_TEST_ASSERT_EQ_INT(0, memcmp(reply + sizeof(query), expected_answer,
                                      sizeof(expected_answer)));
}

static void truncated_queries_do_not_produce_a_partial_response(void)
{
    static const uint8_t truncated[] = {
        0x12, 0x34, 0x01, 0x00, 0x00, 0x01,
        0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
        0x03, 'w', 'w', 'w',
    };
    uint8_t reply[64];
    memset(reply, 0xa5, sizeof(reply));

    HOST_TEST_ASSERT_EQ_INT(0, captive_dns_build_reply(
        truncated, sizeof(truncated), reply, sizeof(reply)));
    HOST_TEST_ASSERT_EQ_INT(0xa5, reply[0]);
}

static void an_undersized_response_buffer_is_rejected(void)
{
    static const uint8_t query[] = {
        0x12, 0x34, 0x01, 0x00, 0x00, 0x01,
        0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
        0x01, 'a', 0x03, 'c', 'o', 'm', 0x00,
        0x00, 0x01, 0x00, 0x01,
    };
    uint8_t reply[38];

    HOST_TEST_ASSERT_EQ_INT(0, captive_dns_build_reply(
        query, sizeof(query), reply, sizeof(reply)));
}

int main(void)
{
    HOST_TEST_RUN(standard_a_query_redirects_to_the_gateway);
    HOST_TEST_RUN(truncated_queries_do_not_produce_a_partial_response);
    HOST_TEST_RUN(an_undersized_response_buffer_is_rejected);
    return host_test_report("captive_dns");
}
