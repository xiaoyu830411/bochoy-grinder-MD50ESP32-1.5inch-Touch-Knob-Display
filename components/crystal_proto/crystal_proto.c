#include "crystal_proto.h"

const char *crystal_proto_characteristic_uuid(crystal_characteristic_t characteristic)
{
    static const char *const uuids[CRYSTAL_CHAR_COUNT] = {
        "7fa2d10c-12f3-4b9e-9d77-1a9b65432101",
        "7fa2d10c-12f3-4b9e-9d77-1a9b65432102",
        "7fa2d10c-12f3-4b9e-9d77-1a9b65432103",
        "7fa2d10c-12f3-4b9e-9d77-1a9b65432104",
        "7fa2d10c-12f3-4b9e-9d77-1a9b65432105",
        "7fa2d10c-12f3-4b9e-9d77-1a9b65432106",
    };

    return uuids[characteristic];
}

bool crystal_proto_value_in_range(crystal_characteristic_t characteristic,
                                  int32_t value)
{
    int32_t maximum;

    switch (characteristic) {
    case CRYSTAL_CHAR_MT_RPM:
    case CRYSTAL_CHAR_TF_ANGLE:
        maximum = 1500;
        break;
    case CRYSTAL_CHAR_XD_RPM:
        maximum = 150;
        break;
    case CRYSTAL_CHAR_BOOT_SIGN:
        maximum = 10;
        break;
    case CRYSTAL_CHAR_SYS_STATE:
    case CRYSTAL_CHAR_SERVO_ANGLE:
    case CRYSTAL_CHAR_COUNT:
    default:
        return false;
    }

    return value >= 0 && value <= maximum;
}

bool crystal_proto_command_is_defined(int32_t command)
{
    return command >= CRYSTAL_COMMAND_START_MANUAL &&
           command <= CRYSTAL_COMMAND_APPLY_GRIND;
}

void crystal_proto_encode(uint16_t value,
                          uint8_t output[CRYSTAL_PROTO_VALUE_SIZE])
{
    output[0] = (uint8_t)(value >> 8);
    output[1] = (uint8_t)(value & 0xFF);
}

bool crystal_proto_decode(const uint8_t *data, size_t length,
                          uint16_t *output)
{
    if (length != CRYSTAL_PROTO_VALUE_SIZE) {
        return false;
    }

    *output = ((uint16_t)data[0] << 8) | (uint16_t)data[1];
    return true;
}
