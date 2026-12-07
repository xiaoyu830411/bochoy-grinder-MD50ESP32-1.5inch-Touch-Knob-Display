#ifndef CRYSTAL_PROTO_H
#define CRYSTAL_PROTO_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define CRYSTAL_PROTO_VALUE_SIZE 2
#define CRYSTAL_PROTO_SERVICE_UUID \
    "7fa2d10c-12f3-4b9e-9d77-1a9b65432100"

#define CRYSTAL_COMMAND_START_MANUAL 1
#define CRYSTAL_COMMAND_START_TIMED 2
#define CRYSTAL_COMMAND_START_SMART 3
#define CRYSTAL_COMMAND_STOP 4
#define CRYSTAL_COMMAND_APPLY_GRIND 5

typedef enum {
    CRYSTAL_CHAR_MT_RPM = 0,
    CRYSTAL_CHAR_XD_RPM,
    CRYSTAL_CHAR_BOOT_SIGN,
    CRYSTAL_CHAR_SYS_STATE,
    CRYSTAL_CHAR_SERVO_ANGLE,
    CRYSTAL_CHAR_TF_ANGLE,
    CRYSTAL_CHAR_COUNT
} crystal_characteristic_t;

const char *crystal_proto_characteristic_uuid(crystal_characteristic_t characteristic);
bool crystal_proto_value_in_range(crystal_characteristic_t characteristic,
                                  int32_t value);
bool crystal_proto_command_is_defined(int32_t command);

void crystal_proto_encode(uint16_t value,
                          uint8_t output[CRYSTAL_PROTO_VALUE_SIZE]);
bool crystal_proto_decode(const uint8_t *data, size_t length,
                          uint16_t *output);

#endif
