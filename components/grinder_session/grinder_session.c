#include "grinder_session.h"

#include <string.h>

static const crystal_characteristic_t subscription_order[] = {
    CRYSTAL_CHAR_SYS_STATE,
    CRYSTAL_CHAR_SERVO_ANGLE,
    CRYSTAL_CHAR_MT_RPM,
    CRYSTAL_CHAR_TF_ANGLE,
    CRYSTAL_CHAR_XD_RPM,
};

static const crystal_characteristic_t read_order[] = {
    CRYSTAL_CHAR_SYS_STATE,
    CRYSTAL_CHAR_SERVO_ANGLE,
    CRYSTAL_CHAR_TF_ANGLE,
    CRYSTAL_CHAR_MT_RPM,
    CRYSTAL_CHAR_XD_RPM,
};

#define SUBSCRIPTION_COUNT ((uint8_t)(sizeof(subscription_order) / \
                                      sizeof(subscription_order[0])))
#define READ_COUNT ((uint8_t)(sizeof(read_order) / sizeof(read_order[0])))

typedef enum {
    CONTROL_STEP_PREFLIGHT = 0,
    CONTROL_STEP_WRITE_GRIND_OR_COMMAND,
    CONTROL_STEP_WAIT_BEFORE_APPLY,
    CONTROL_STEP_WRITE_APPLY_GRIND,
    CONTROL_STEP_WAIT_BEFORE_MOTOR,
    CONTROL_STEP_WRITE_MOTOR,
    CONTROL_STEP_WAIT_BEFORE_FEED,
    CONTROL_STEP_WRITE_FEED,
    CONTROL_STEP_WAIT_FOR_IDLE,
    CONTROL_STEP_READ_IDLE,
    CONTROL_STEP_WAIT_BEFORE_IDLE_READ,
    CONTROL_STEP_VERIFY_GRIND,
    CONTROL_STEP_VERIFY_MOTOR,
    CONTROL_STEP_VERIFY_FEED,
    CONTROL_STEP_WAIT_BEFORE_RETRY
} grinder_control_step_t;

void grinder_session_init(grinder_session_t *session,
                          const grinder_transport_t *transport,
                          settings_store_t *settings,
                          const settings_grinder_t *paired)
{
    memset(session, 0, sizeof(*session));
    session->transport = *transport;
    session->settings = settings;
    session->snapshot.activity = GRINDER_ACTIVITY_UNKNOWN;
    if (paired != 0) {
        session->target = *paired;
        session->has_target = true;
        session->target_paired = true;
        session->phase = GRINDER_SESSION_CONNECTING;
        session->snapshot.connecting = true;
        (void)session->transport.connect(session->transport.context,
                                         paired->address,
                                         paired->address_type);
    }
}

int grinder_session_pair(grinder_session_t *session,
                         const settings_grinder_t *grinder)
{
    session->target = *grinder;
    session->has_target = true;
    session->target_paired = false;
    session->phase = GRINDER_SESSION_CONNECTING;
    session->snapshot.connecting = true;
    return session->transport.connect(session->transport.context,
                                      grinder->address,
                                      grinder->address_type);
}

int grinder_session_reconnect(grinder_session_t *session)
{
    if (!session->has_target || !session->target_paired) {
        return -1;
    }
    session->intentional_disconnect = false;
    session->reconnect_active = false;
    session->reconnect_attempt = 0;
    session->retry_pending = false;
    session->operation_timer_active = false;
    session->phase = GRINDER_SESSION_CONNECTING;
    session->snapshot.connecting = true;
    return session->transport.connect(session->transport.context,
                                      session->target.address,
                                      session->target.address_type);
}

static bool subscription_available(const grinder_session_t *session,
                                   crystal_characteristic_t characteristic)
{
    const uint32_t required = 1u << characteristic;
    return (session->characteristic_mask & required) != 0 &&
           (session->notify_mask & required) != 0 &&
           (session->ccc_mask & required) != 0;
}

static void begin_initial_reads(grinder_session_t *session)
{
    session->phase = GRINDER_SESSION_READING;
    session->read_index = 0;
    (void)session->transport.read(session->transport.context, read_order[0]);
}

static void advance_subscription(grinder_session_t *session)
{
    while (session->subscription_index < SUBSCRIPTION_COUNT &&
           !subscription_available(
               session, subscription_order[session->subscription_index])) {
        ++session->subscription_index;
    }
    if (session->subscription_index < SUBSCRIPTION_COUNT) {
        (void)session->transport.subscribe(
            session->transport.context,
            subscription_order[session->subscription_index]);
    } else {
        begin_initial_reads(session);
    }
}

void grinder_session_on_connected(grinder_session_t *session)
{
    if (session->phase != GRINDER_SESSION_CONNECTING) {
        return;
    }
    session->phase = GRINDER_SESSION_DISCOVERING;
    session->operation_timer_active = false;
    session->snapshot.reconnecting = false;
    session->retry_pending = false;
    session->reconnect_active = false;
    session->reconnect_attempt = 0;
    (void)session->transport.discover(session->transport.context);
}

void grinder_session_on_discovery(grinder_session_t *session,
                                  bool service_found,
                                  uint32_t characteristic_mask,
                                  uint32_t notify_mask,
                                  uint32_t ccc_mask)
{
    (void)characteristic_mask;
    (void)notify_mask;
    (void)ccc_mask;
    if (session->phase != GRINDER_SESSION_DISCOVERING) {
        return;
    }
    const uint32_t required = 1u << CRYSTAL_CHAR_SYS_STATE;
    if (!service_found || (characteristic_mask & required) == 0 ||
        (notify_mask & required) == 0 || (ccc_mask & required) == 0) {
        session->phase = GRINDER_SESSION_IDLE;
        session->snapshot.connecting = false;
        (void)session->transport.disconnect(session->transport.context);
        return;
    }
    session->characteristic_mask = characteristic_mask;
    session->notify_mask = notify_mask;
    session->ccc_mask = ccc_mask;
    session->subscription_index = 0;
    session->phase = GRINDER_SESSION_SUBSCRIBING;
    advance_subscription(session);
}

void grinder_session_on_subscribe(grinder_session_t *session,
                                  crystal_characteristic_t characteristic,
                                  bool success)
{
    (void)characteristic;
    (void)success;
    if (session->phase != GRINDER_SESSION_SUBSCRIBING ||
        session->subscription_index >= SUBSCRIPTION_COUNT ||
        characteristic != subscription_order[session->subscription_index]) {
        return;
    }
    session->operation_timer_active = false;
    if (characteristic == CRYSTAL_CHAR_SYS_STATE && !success) {
        session->phase = GRINDER_SESSION_IDLE;
        session->snapshot.connecting = false;
        (void)session->transport.disconnect(session->transport.context);
        return;
    }
    ++session->subscription_index;
    advance_subscription(session);
}

static void apply_snapshot_value(grinder_session_t *session,
                                 crystal_characteristic_t characteristic,
                                 uint16_t value)
{
    switch (characteristic) {
    case CRYSTAL_CHAR_SYS_STATE:
        session->snapshot.sys_state = value;
        session->snapshot.sys_state_valid = true;
        if (value == 0) {
            session->snapshot.activity = GRINDER_ACTIVITY_IDLE;
        } else if (value == 1) {
            session->snapshot.activity = GRINDER_ACTIVITY_ACTIVE;
        } else {
            session->snapshot.activity = GRINDER_ACTIVITY_UNKNOWN;
        }
        break;
    case CRYSTAL_CHAR_SERVO_ANGLE:
        session->snapshot.current_grind = value;
        session->snapshot.current_grind_valid = true;
        break;
    case CRYSTAL_CHAR_TF_ANGLE:
        session->snapshot.target_grind = value;
        session->snapshot.target_grind_valid = true;
        break;
    case CRYSTAL_CHAR_MT_RPM:
        session->snapshot.motor = value;
        session->snapshot.motor_valid = true;
        break;
    case CRYSTAL_CHAR_XD_RPM:
        session->snapshot.feed = value;
        session->snapshot.feed_valid = true;
        break;
    case CRYSTAL_CHAR_BOOT_SIGN:
    case CRYSTAL_CHAR_COUNT:
    default:
        break;
    }
}

static void complete_control(grinder_session_t *session,
                             grinder_device_result_t result)
{
    session->operation_completion = (grinder_device_event_t){
        .type = GRINDER_DEVICE_EVENT_OPERATION_COMPLETED,
        .operation = session->control_operation,
        .result = result,
    };
    session->operation_completion_pending = true;
    session->control_operation = GRINDER_DEVICE_OPERATION_NONE;
    session->operation_timer_active = false;
    session->verification_window_active = false;
}

static void begin_parameter_verification(grinder_session_t *session)
{
    session->control_step = CONTROL_STEP_VERIFY_GRIND;
    session->verification_mismatch = false;
    session->verification_window_active = false;
    session->operation_timer_active = false;
    (void)session->transport.read(session->transport.context,
                                  CRYSTAL_CHAR_SERVO_ANGLE);
}

void grinder_session_on_read(grinder_session_t *session,
                             crystal_characteristic_t characteristic,
                             const uint8_t *data, size_t length,
                             bool success)
{
    (void)characteristic;
    (void)data;
    (void)length;
    (void)success;
    if (session->control_operation == GRINDER_DEVICE_OPERATION_SET_PARAMS &&
        session->control_step == CONTROL_STEP_PREFLIGHT &&
        characteristic == CRYSTAL_CHAR_SYS_STATE) {
        uint16_t state;
        const bool decoded = success && crystal_proto_decode(data, length, &state);
        session->operation_timer_active = false;
        if (!decoded) {
            complete_control(session, GRINDER_DEVICE_RESULT_FAILED);
            return;
        }
        apply_snapshot_value(session, CRYSTAL_CHAR_SYS_STATE, state);
        if (state != 0) {
            complete_control(session, state == 1 ? GRINDER_DEVICE_RESULT_NOT_IDLE
                                                 : GRINDER_DEVICE_RESULT_STATE_UNKNOWN);
            return;
        }
        uint8_t encoded[CRYSTAL_PROTO_VALUE_SIZE];
        crystal_proto_encode(session->control_params.grind, encoded);
        session->control_step = CONTROL_STEP_WRITE_GRIND_OR_COMMAND;
        (void)session->transport.write(session->transport.context,
                                       CRYSTAL_CHAR_TF_ANGLE, encoded,
                                       sizeof(encoded));
        return;
    }
    if (session->control_operation == GRINDER_DEVICE_OPERATION_START &&
        session->control_step == CONTROL_STEP_PREFLIGHT &&
        characteristic == CRYSTAL_CHAR_SYS_STATE) {
        uint16_t state;
        const bool decoded = success && crystal_proto_decode(data, length, &state);
        session->operation_timer_active = false;
        if (!decoded) {
            complete_control(session, GRINDER_DEVICE_RESULT_FAILED);
            return;
        }
        apply_snapshot_value(session, CRYSTAL_CHAR_SYS_STATE, state);
        if (state != 0) {
            complete_control(session, state == 1 ? GRINDER_DEVICE_RESULT_NOT_IDLE
                                                 : GRINDER_DEVICE_RESULT_STATE_UNKNOWN);
            return;
        }
        uint8_t encoded[CRYSTAL_PROTO_VALUE_SIZE];
        crystal_proto_encode(CRYSTAL_COMMAND_START_SMART, encoded);
        session->control_step = CONTROL_STEP_WRITE_GRIND_OR_COMMAND;
        (void)session->transport.write(session->transport.context,
                                       CRYSTAL_CHAR_BOOT_SIGN, encoded,
                                       sizeof(encoded));
        return;
    }
    if (session->control_operation == GRINDER_DEVICE_OPERATION_SET_PARAMS &&
        session->control_step == CONTROL_STEP_READ_IDLE &&
        characteristic == CRYSTAL_CHAR_SYS_STATE) {
        uint16_t state;
        const bool decoded = success && crystal_proto_decode(data, length, &state);
        if (!decoded) {
            complete_control(session, GRINDER_DEVICE_RESULT_FAILED);
            return;
        }
        apply_snapshot_value(session, CRYSTAL_CHAR_SYS_STATE, state);
        if (state == 0) {
            begin_parameter_verification(session);
        } else {
            session->control_step = CONTROL_STEP_WAIT_BEFORE_IDLE_READ;
            session->operation_timer_active = false;
        }
        return;
    }
    if (session->control_operation == GRINDER_DEVICE_OPERATION_SET_PARAMS &&
        session->control_step >= CONTROL_STEP_VERIFY_GRIND &&
        session->control_step <= CONTROL_STEP_VERIFY_FEED) {
        const crystal_characteristic_t expected =
            session->control_step == CONTROL_STEP_VERIFY_GRIND
                ? CRYSTAL_CHAR_SERVO_ANGLE
            : session->control_step == CONTROL_STEP_VERIFY_MOTOR
                ? CRYSTAL_CHAR_MT_RPM
                : CRYSTAL_CHAR_XD_RPM;
        if (characteristic != expected) {
            return;
        }
        const uint16_t target =
            session->control_step == CONTROL_STEP_VERIFY_GRIND
                ? session->control_params.grind
            : session->control_step == CONTROL_STEP_VERIFY_MOTOR
                ? session->control_params.motor
                : session->control_params.feed;
        uint16_t value;
        const bool decoded = success && crystal_proto_decode(data, length, &value);
        if (decoded) {
            apply_snapshot_value(session, characteristic, value);
        }
        session->operation_timer_active = false;
        if (!decoded || value != target) {
            session->verification_mismatch = true;
        }
        if (session->control_step < CONTROL_STEP_VERIFY_FEED) {
            ++session->control_step;
            (void)session->transport.read(
                session->transport.context,
                session->control_step == CONTROL_STEP_VERIFY_MOTOR
                    ? CRYSTAL_CHAR_MT_RPM
                    : CRYSTAL_CHAR_XD_RPM);
        } else if (session->verification_mismatch) {
            session->control_step = CONTROL_STEP_WAIT_BEFORE_RETRY;
        } else {
            complete_control(session, GRINDER_DEVICE_RESULT_OK);
        }
        return;
    }
    if (session->phase != GRINDER_SESSION_READING ||
        session->read_index >= READ_COUNT ||
        characteristic != read_order[session->read_index]) {
        return;
    }
    session->operation_timer_active = false;
    uint16_t value;
    const bool decoded = success && crystal_proto_decode(data, length, &value);
    if (session->read_index == 0 && !decoded) {
        session->phase = GRINDER_SESSION_IDLE;
        session->snapshot.connecting = false;
        (void)session->transport.disconnect(session->transport.context);
        return;
    }
    if (decoded) {
        apply_snapshot_value(session, characteristic, value);
    }
    ++session->read_index;
    if (session->read_index < READ_COUNT) {
        (void)session->transport.read(session->transport.context,
                                      read_order[session->read_index]);
    } else {
        if (!session->target_paired && session->settings != 0 &&
            settings_store_set_paired_grinder(session->settings,
                                              &session->target) !=
                SETTINGS_STORE_OK) {
            session->phase = GRINDER_SESSION_IDLE;
            session->snapshot.connecting = false;
            (void)session->transport.disconnect(session->transport.context);
            return;
        }
        session->target_paired = true;
        session->phase = GRINDER_SESSION_CONNECTED;
        session->snapshot.connecting = false;
        session->snapshot.connected = true;
    }
}

const grinder_snapshot_t *grinder_session_snapshot(
    const grinder_session_t *session)
{
    return &session->snapshot;
}

void grinder_session_on_notify(grinder_session_t *session,
                               crystal_characteristic_t characteristic,
                               const uint8_t *data, size_t length)
{
    (void)session;
    (void)characteristic;
    (void)data;
    (void)length;
    uint16_t value;
    if (session->snapshot.connected &&
        crystal_proto_decode(data, length, &value)) {
        apply_snapshot_value(session, characteristic, value);
        if (session->control_operation == GRINDER_DEVICE_OPERATION_SET_PARAMS &&
            (session->control_step == CONTROL_STEP_WAIT_FOR_IDLE ||
             session->control_step == CONTROL_STEP_WAIT_BEFORE_IDLE_READ) &&
            characteristic == CRYSTAL_CHAR_SYS_STATE && value == 0) {
            begin_parameter_verification(session);
        }
    }
}

static void schedule_reconnect(grinder_session_t *session, uint32_t now_ms)
{
    session->retry_pending = false;
    if (!session->target_paired || session->intentional_disconnect) {
        session->reconnect_active = false;
        return;
    }
    if (!session->reconnect_active) {
        session->reconnect_active = true;
        session->reconnect_attempt = 0;
        session->reconnect_window_started = now_ms;
    }

    const uint32_t delay = session->reconnect_attempt >= 5
                               ? 30000u
                               : 1000u << session->reconnect_attempt;
    if ((uint32_t)(now_ms - session->reconnect_window_started) + delay >
        30000u) {
        session->reconnect_active = false;
        return;
    }
    ++session->reconnect_attempt;
    session->retry_pending = true;
    session->snapshot.reconnecting = true;
    session->retry_deadline = now_ms + delay;
}

void grinder_session_on_disconnected(grinder_session_t *session,
                                     uint32_t now_ms)
{
    if (session->control_operation != GRINDER_DEVICE_OPERATION_NONE) {
        complete_control(session, GRINDER_DEVICE_RESULT_DISCONNECTED);
    } else {
        session->operation_timer_active = false;
    }
    session->phase = GRINDER_SESSION_IDLE;
    memset(&session->snapshot, 0, sizeof(session->snapshot));
    session->snapshot.activity = GRINDER_ACTIVITY_UNKNOWN;
    schedule_reconnect(session, now_ms);
}

void grinder_session_tick(grinder_session_t *session, uint32_t now_ms)
{
    const grinder_session_phase_t phase = session->phase;
    if (phase == GRINDER_SESSION_CONNECTING ||
        phase == GRINDER_SESSION_DISCOVERING ||
        phase == GRINDER_SESSION_SUBSCRIBING ||
        phase == GRINDER_SESSION_READING) {
        if (!session->operation_timer_active) {
            session->operation_timer_active = true;
            session->operation_started = now_ms;
        } else {
            const uint32_t timeout = phase == GRINDER_SESSION_CONNECTING
                                         ? 10000u
                                         : 5000u;
            if ((uint32_t)(now_ms - session->operation_started) >= timeout) {
                session->operation_timer_active = false;
                if (phase == GRINDER_SESSION_SUBSCRIBING) {
                    grinder_session_on_subscribe(
                        session,
                        subscription_order[session->subscription_index], false);
                } else if (phase == GRINDER_SESSION_READING) {
                    grinder_session_on_read(
                        session, read_order[session->read_index], 0, 0, false);
                } else {
                    session->phase = GRINDER_SESSION_IDLE;
                    session->snapshot.connecting = false;
                    (void)session->transport.disconnect(
                        session->transport.context);
                    if (phase == GRINDER_SESSION_CONNECTING) {
                        schedule_reconnect(session, now_ms);
                    }
                }
            }
        }
    }
    if (session->control_operation != GRINDER_DEVICE_OPERATION_NONE &&
        (session->control_step == CONTROL_STEP_PREFLIGHT ||
         session->control_step == CONTROL_STEP_WRITE_GRIND_OR_COMMAND ||
         session->control_step == CONTROL_STEP_WRITE_APPLY_GRIND ||
         session->control_step == CONTROL_STEP_WRITE_MOTOR ||
         session->control_step == CONTROL_STEP_WRITE_FEED ||
         session->control_step == CONTROL_STEP_READ_IDLE)) {
        if (!session->operation_timer_active) {
            session->operation_timer_active = true;
            session->operation_started = now_ms;
        } else if ((uint32_t)(now_ms - session->operation_started) >= 5000) {
            complete_control(session, GRINDER_DEVICE_RESULT_TIMEOUT);
        }
    }
    if (session->control_operation == GRINDER_DEVICE_OPERATION_SET_PARAMS &&
        session->control_step >= CONTROL_STEP_VERIFY_GRIND &&
        session->control_step <= CONTROL_STEP_WAIT_BEFORE_RETRY) {
        if (!session->verification_window_active) {
            session->verification_window_active = true;
            session->verification_started = now_ms;
        } else if ((uint32_t)(now_ms - session->verification_started) >= 3000) {
            complete_control(session, GRINDER_DEVICE_RESULT_FAILED);
        }
    }
    if (session->control_operation == GRINDER_DEVICE_OPERATION_SET_PARAMS &&
        (session->control_step == CONTROL_STEP_WAIT_FOR_IDLE ||
         session->control_step == CONTROL_STEP_WAIT_BEFORE_IDLE_READ)) {
        const uint32_t delay =
            session->control_step == CONTROL_STEP_WAIT_FOR_IDLE ? 6000u : 1000u;
        if (!session->operation_timer_active) {
            session->operation_timer_active = true;
            session->operation_started = now_ms;
        } else if ((uint32_t)(now_ms - session->operation_started) >= delay) {
            session->control_step = CONTROL_STEP_READ_IDLE;
            session->operation_timer_active = false;
            (void)session->transport.read(session->transport.context,
                                          CRYSTAL_CHAR_SYS_STATE);
        }
    }
    if (session->control_operation == GRINDER_DEVICE_OPERATION_SET_PARAMS &&
        (session->control_step == CONTROL_STEP_WAIT_BEFORE_APPLY ||
         session->control_step == CONTROL_STEP_WAIT_BEFORE_MOTOR ||
         session->control_step == CONTROL_STEP_WAIT_BEFORE_FEED)) {
        if (!session->operation_timer_active) {
            session->operation_timer_active = true;
            session->operation_started = now_ms;
        } else if ((uint32_t)(now_ms - session->operation_started) >= 300) {
            crystal_characteristic_t characteristic = CRYSTAL_CHAR_BOOT_SIGN;
            uint16_t value = CRYSTAL_COMMAND_APPLY_GRIND;
            if (session->control_step == CONTROL_STEP_WAIT_BEFORE_MOTOR) {
                characteristic = CRYSTAL_CHAR_MT_RPM;
                value = session->control_params.motor;
            } else if (session->control_step == CONTROL_STEP_WAIT_BEFORE_FEED) {
                characteristic = CRYSTAL_CHAR_XD_RPM;
                value = session->control_params.feed;
            }
            uint8_t encoded[CRYSTAL_PROTO_VALUE_SIZE];
            crystal_proto_encode(value, encoded);
            ++session->control_step;
            session->operation_timer_active = false;
            (void)session->transport.write(session->transport.context,
                                           characteristic, encoded,
                                           sizeof(encoded));
        }
    }
    if (session->control_operation == GRINDER_DEVICE_OPERATION_SET_PARAMS &&
        session->control_step == CONTROL_STEP_WAIT_BEFORE_RETRY) {
        if (!session->operation_timer_active) {
            session->operation_timer_active = true;
            session->operation_started = now_ms;
        } else if ((uint32_t)(now_ms - session->operation_started) >= 300) {
            session->control_step = CONTROL_STEP_VERIFY_GRIND;
            session->verification_mismatch = false;
            session->operation_timer_active = false;
            (void)session->transport.read(session->transport.context,
                                          CRYSTAL_CHAR_SERVO_ANGLE);
        }
    }
    if (session->retry_pending &&
        (int32_t)(now_ms - session->retry_deadline) >= 0) {
        session->retry_pending = false;
        session->phase = GRINDER_SESSION_CONNECTING;
        session->snapshot.connecting = true;
        (void)session->transport.connect(session->transport.context,
                                         session->target.address,
                                         session->target.address_type);
    }
}

void grinder_session_on_connect_failed(grinder_session_t *session,
                                       uint32_t now_ms)
{
    if (session->phase != GRINDER_SESSION_CONNECTING) {
        return;
    }
    session->operation_timer_active = false;
    session->phase = GRINDER_SESSION_IDLE;
    memset(&session->snapshot, 0, sizeof(session->snapshot));
    session->snapshot.activity = GRINDER_ACTIVITY_UNKNOWN;
    schedule_reconnect(session, now_ms);
}

int grinder_session_request_disconnect(grinder_session_t *session)
{
    session->phase = GRINDER_SESSION_IDLE;
    session->snapshot.connecting = false;
    session->intentional_disconnect = true;
    session->retry_pending = false;
    session->reconnect_active = false;
    return session->transport.disconnect(session->transport.context);
}

grinder_device_result_t grinder_session_set_params(
    grinder_session_t *session, const grinder_params_t *params)
{
    if (session->control_operation != GRINDER_DEVICE_OPERATION_NONE ||
        session->operation_completion_pending) {
        return GRINDER_DEVICE_RESULT_BUSY;
    }
    session->control_operation = GRINDER_DEVICE_OPERATION_SET_PARAMS;
    session->control_params = *params;
    session->control_step = CONTROL_STEP_PREFLIGHT;
    session->operation_timer_active = false;
    (void)session->transport.read(session->transport.context,
                                  CRYSTAL_CHAR_SYS_STATE);
    return GRINDER_DEVICE_RESULT_OK;
}

grinder_device_result_t grinder_session_start(grinder_session_t *session)
{
    (void)session;
    if (session->control_operation != GRINDER_DEVICE_OPERATION_NONE ||
        session->operation_completion_pending) {
        return GRINDER_DEVICE_RESULT_BUSY;
    }
    session->control_operation = GRINDER_DEVICE_OPERATION_START;
    session->control_step = CONTROL_STEP_PREFLIGHT;
    session->operation_timer_active = false;
    (void)session->transport.read(session->transport.context,
                                  CRYSTAL_CHAR_SYS_STATE);
    return GRINDER_DEVICE_RESULT_OK;
}

grinder_device_result_t grinder_session_stop(grinder_session_t *session)
{
    if (session->control_operation != GRINDER_DEVICE_OPERATION_NONE ||
        session->operation_completion_pending) {
        return GRINDER_DEVICE_RESULT_BUSY;
    }
    session->control_operation = GRINDER_DEVICE_OPERATION_STOP;
    session->control_step = CONTROL_STEP_WRITE_GRIND_OR_COMMAND;
    session->operation_timer_active = false;
    uint8_t encoded[CRYSTAL_PROTO_VALUE_SIZE];
    crystal_proto_encode(CRYSTAL_COMMAND_STOP, encoded);
    (void)session->transport.write(session->transport.context,
                                   CRYSTAL_CHAR_BOOT_SIGN, encoded,
                                   sizeof(encoded));
    return GRINDER_DEVICE_RESULT_OK;
}

void grinder_session_on_write(grinder_session_t *session,
                              crystal_characteristic_t characteristic,
                              bool success)
{
    if ((session->control_operation == GRINDER_DEVICE_OPERATION_START ||
         session->control_operation == GRINDER_DEVICE_OPERATION_STOP) &&
        session->control_step == CONTROL_STEP_WRITE_GRIND_OR_COMMAND &&
        characteristic == CRYSTAL_CHAR_BOOT_SIGN) {
        complete_control(session, success ? GRINDER_DEVICE_RESULT_OK
                                          : GRINDER_DEVICE_RESULT_FAILED);
        return;
    }
    if (session->control_operation == GRINDER_DEVICE_OPERATION_SET_PARAMS) {
        crystal_characteristic_t expected = CRYSTAL_CHAR_COUNT;
        if (session->control_step == CONTROL_STEP_WRITE_GRIND_OR_COMMAND) {
            expected = CRYSTAL_CHAR_TF_ANGLE;
        } else if (session->control_step == CONTROL_STEP_WRITE_APPLY_GRIND) {
            expected = CRYSTAL_CHAR_BOOT_SIGN;
        } else if (session->control_step == CONTROL_STEP_WRITE_MOTOR) {
            expected = CRYSTAL_CHAR_MT_RPM;
        } else if (session->control_step == CONTROL_STEP_WRITE_FEED) {
            expected = CRYSTAL_CHAR_XD_RPM;
        }
        if (characteristic != expected) {
            return;
        }
        if (!success) {
            complete_control(session, GRINDER_DEVICE_RESULT_FAILED);
            return;
        }
        ++session->control_step;
        session->operation_timer_active = false;
    }
}

bool grinder_session_take_operation_completion(
    grinder_session_t *session, grinder_device_event_t *event)
{
    if (!session->operation_completion_pending) {
        return false;
    }
    *event = session->operation_completion;
    session->operation_completion_pending = false;
    return true;
}
