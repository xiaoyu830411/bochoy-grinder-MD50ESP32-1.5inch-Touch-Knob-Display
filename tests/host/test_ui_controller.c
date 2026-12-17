#include "ui_controller.h"
#include "demo_device.h"
#include "host_test.h"
#include "recipe_seed.h"
#include "wifi_manager.h"

#include <string.h>

#define UI_TEST_STORAGE_VALUES 4
#define UI_TEST_STORAGE_CAPACITY 32768

typedef struct {
    bool present;
    char key[24];
    size_t size;
    uint8_t data[UI_TEST_STORAGE_CAPACITY];
} memory_value_t;

typedef struct {
    memory_value_t values[UI_TEST_STORAGE_VALUES];
    bool fail_writes;
    unsigned settings_write_count;
} memory_storage_t;

typedef struct {
    memory_storage_t memory;
    recipe_store_t store;
    settings_store_t settings;
    wifi_manager_t wifi;
    uint32_t random_value;
    demo_device_t demo;
    actions_t actions;
    i18n_t i18n;
    ui_controller_t ui;
} ui_fixture_t;

static const recipe_limits_t crystal_limits = {
    .grind = {.minimum = 0, .maximum = 1500},
    .motor = {.minimum = 0, .maximum = 1500},
    .feed = {.minimum = 0, .maximum = 150},
};

static memory_value_t *memory_find(memory_storage_t *memory, const char *key)
{
    for (int i = 0; i < UI_TEST_STORAGE_VALUES; ++i) {
        if (memory->values[i].present &&
            strcmp(memory->values[i].key, key) == 0) {
            return &memory->values[i];
        }
    }
    return NULL;
}

static recipe_storage_result_t memory_read(
    void *context, const char *key, void *output, size_t capacity,
    size_t *actual_size)
{
    memory_value_t *value = memory_find(context, key);

    if (value == NULL) {
        return RECIPE_STORAGE_NOT_FOUND;
    }
    if (value->size > capacity) {
        return RECIPE_STORAGE_ERROR;
    }
    memcpy(output, value->data, value->size);
    *actual_size = value->size;
    return RECIPE_STORAGE_OK;
}

static recipe_storage_result_t memory_write(
    void *context, const char *key, const void *data, size_t size)
{
    memory_storage_t *memory = context;
    memory_value_t *value = memory_find(memory, key);

    if (strcmp(key, "settings.lang") == 0) {
        ++memory->settings_write_count;
    }
    if (memory->fail_writes || size > UI_TEST_STORAGE_CAPACITY) {
        return RECIPE_STORAGE_ERROR;
    }
    if (value == NULL) {
        for (int i = 0; i < UI_TEST_STORAGE_VALUES; ++i) {
            if (!memory->values[i].present) {
                value = &memory->values[i];
                break;
            }
        }
    }
    if (value == NULL) {
        return RECIPE_STORAGE_ERROR;
    }
    memset(value, 0, sizeof(*value));
    value->present = true;
    strcpy(value->key, key);
    value->size = size;
    memcpy(value->data, data, size);
    return RECIPE_STORAGE_OK;
}

static grinder_snapshot_t demo_idle_snapshot(void)
{
    return (grinder_snapshot_t){
        .connected = true,
        .activity = GRINDER_ACTIVITY_IDLE,
        .current_grind_valid = true,
        .current_grind = 680,
        .target_grind_valid = true,
        .target_grind = 680,
        .motor_valid = true,
        .motor = 800,
        .feed_valid = true,
        .feed = 20,
    };
}

static uint32_t sequential_random(void *context)
{
    uint32_t *next = context;
    return (*next)++;
}

static void fixture_init(ui_fixture_t *fixture)
{
    memset(fixture, 0, sizeof(*fixture));
    const recipe_storage_t storage = {
        .context = &fixture->memory,
        .read = memory_read,
        .write = memory_write,
    };
    const grinder_snapshot_t snapshot = demo_idle_snapshot();

    HOST_TEST_ASSERT_EQ_INT(RECIPE_STORE_OK,
                            recipe_store_init(&fixture->store, &storage,
                                              &crystal_limits));
    HOST_TEST_ASSERT_EQ_INT(RECIPE_STORE_OK,
                            recipe_seed_if_pristine(&fixture->store));
    HOST_TEST_ASSERT_EQ_INT(SETTINGS_STORE_OK,
                            settings_store_init(&fixture->settings, &storage));
    i18n_init(&fixture->i18n);
    char chinese_pack[8192];
    strcpy(chinese_pack,
        "status.comparing=待比较\n"
        "status.disconnected=未连接\n"
        "status.needs.sync=待同步\n"
        "status.syncing=同步中\n"
        "sync.stage.write=写入参数\n"
        "sync.stage.burr=调整刀盘\n"
        "sync.stage.verify=校验\n"
        "sync.caption.communication=正在与 CRYSTAL 通信\n"
        "sync.caption.burr=刀盘调整中，并非研磨\n"
        "status.ready=就绪\n"
        "status.unknown=待确认\n"
        "status.busy=被占用\n"
        "status.sync.failed=同步失败\n"
        "status.start.failed=启动失败\n"
        "home.action.comparing=正在检查磨豆机参数…\n"
        "home.readout.pending=…\n"
        "home.action.disconnected=未连接 · 短按重连\n"
        "home.action.reconnecting=连接中断 · 正在自动重连\n"
        "home.action.needs.sync=短按同步到磨豆机\n"
        "home.action.syncing=同步中 · 请稍候\n"
        "home.action.ready=就绪 · 短按启动\n"
        "home.action.sync.failed=同步失败 · 短按重试\n"
        "home.action.start.failed=短按返回\n"
        "home.title.start.failed=无法启动\n"
        "home.failure.disconnected=磨豆机未连接\n"
        "home.failure.occupied=磨豆机正被其他设备占用\n"
        "home.failure.unknown=设备状态未知，无法确认空闲\n"
        "home.failure.generic=磨豆机状态异常，请检查后重试\n"
        "home.caption.sync.timeout=BLE 写入超时，请靠近设备后重试\n"
        "home.action.unknown=设备状态待确认\n"
        "home.action.busy=磨豆机忙碌\n"
        "home.caption.mismatch={0}不一致\n"
        "home.hint.edit=长按编辑方案\n"
        "home.free.badge=自由\n"
        "common.list.separator=、\n"
        "metric.grind=研磨度\n"
        "metric.motor=转数\n"
        "metric.feed=下豆值\n"
        "metric.weight=参考豆重\n"
        "metric.short.feed=下豆\n"
        "metric.short.weight=豆重\n"
        "metric.short.grind=研磨\n"
        "metric.short.motor=转数\n"
        "metric.unit.weight=g\n"
        "parameter.separator=|\n"
        "settings.title=设置\n"
        "settings.action.enter=短按进入\n"
        "settings.hint=旋转选择 · 长按返回\n"
        "settings.subpage.hint=长按返回设置\n"
        "settings.wifi=WiFi 配网\n"
        "wifi.softap=SoftAP 已开启\n"
        "wifi.ssid=热点名称\n"
        "wifi.open=手机连接后打开\n"
        "wifi.waiting=等待手机连接…\n"
        "wifi.unconfigured=尚未配网\n"
        "wifi.guide.start=1. 短按开启热点\n"
        "wifi.guide.connect=2. 连接 BOCHOY-GW 热点\n"
        "wifi.guide.open=3. 打开 http://192.168.8.1\n"
        "wifi.softap.starting=正在开启热点…\n"
        "wifi.softap.failed=热点开启失败，请长按返回\n"
        "wifi.action.provision=短按开始配网\n"
        "wifi.password=热点密码\n"
        "wifi.provisioning.hint=长按取消配网并返回\n"
        "wifi.station.ssid=网络名称\n"
        "wifi.connected=网络已连接\n"
        "wifi.action.reprovision=短按重新配网\n"
        "wifi.connecting=正在连接网络…\n"
        "wifi.failed=网络连接失败\n"
        "wifi.reprovision.title=重新配网？\n"
        "wifi.reprovision.subtitle=将断开当前网络\n"
        "wifi.reprovision.hint=再次短按确认 · 长按取消\n"
        "settings.bind=磨豆机绑定 / 解绑\n"
        "bind.title=磨豆机绑定\n"
        "bind.scanning=正在扫描磨豆机…\n"
        "bind.connection=连接状态\n"
        "bind.signal=信号\n"
        "connection.connected=已连接\n"
        "connection.connecting=正在连接…\n"
        "bind.action.disconnect=短按解绑\n"
        "bind.action.connect=短按绑定\n"
        "settings.info=设备信息\n"
        "info.ip=IP 地址\n"
        "info.ip.unavailable=未配置\n"
        "info.firmware=固件版本\n"
        "info.controller=主控\n"
        "info.action.back=短按返回\n"
        "settings.safety=安全提示\n"
        "safety.subtitle=使用前请阅读\n"
        "safety.copy=蓝牙停止不是急停。\\n设备异常时，请直接断开磨豆机电源。\n"
        "safety.action.acknowledge=我已了解\n"
        "settings.ota=OTA 更新\n"
        "ota.current.version=当前版本 {0}\n"
        "ota.latest=已是最新版本\n"
        "ota.last.checked=上次检查：刚刚\n"
        "ota.action.check=短按检查更新\n"
        "settings.language=语言\n"
        "settings.language.zh=简体中文\n"
        "settings.language.en=English\n"
        "settings.language.hint=旋转选择 · 短按确认 · 长按返回\n"
        "common.confirm=确认\n"
        "home.settings.system=系统\n"
        "home.settings.caption=网络、绑定与设备信息\n"
        "home.settings.action=短按进入设置\n"
        "home.settings.hint=长按返回主页\n");
    strcat(chinese_pack,
        "run.step.1=第一步\n"
        "run.step.2=第二步\n"
        "run.step.3=第三步\n"
        "run.step.4=第四步\n"
        "run.step.5=第五步\n"
        "run.completed=研磨完成\n"
        "run.complete.caption=本次研磨已全部完成\n"
        "run.complete.action=短按返回\n"
        "run.complete.hint=全部步骤已实际完成\n"
        "run.elapsed={0}秒\n"
        "run.elapsed.unit=秒\n"
        "run.caption=正计时 · 智能研磨\n"
        "run.action.stop=长按 2 秒停止\n"
        "run.hint=圆环仅作状态提示，不表示进度\n"
        "run.preparing.title=准备下一步参数…\n"
        "run.preparing.caption=预装第 {0} 步\n"
        "run.preparing.action=正在调整刀盘\n"
        "run.preparing.hint=刀盘调整不是研磨\n"
        "run.waiting.title=第 {0} 步完成\n"
        "run.waiting.next=下一步 · {0}\n"
        "run.waiting.action=短按开始第 {0} 步\n"
        "run.waiting.hint=长按终止播放\n"
        "run.step.done=已完成\n"
        "edit.title=编辑 · {0}\n"
        "edit.badge.editing=输入中\n"
        "edit.badge.draft=未写入磨豆机\n"
        "edit.caption.editing=旋转调值 · 短按确认\n"
        "edit.caption.idle=短按进入数值输入\n"
        "edit.action.editing=短按确认数值\n"
        "edit.action.idle=短按调整数值\n"
        "edit.hint=左右滑动切换 · 长按保存\n"
        "edit.steps.page=步骤\n"
        "edit.steps.full=最多 5 步\n"
        "edit.steps.minimum=至少保留 1 步\n"
        "edit.steps.caption=上滑添加 · 下滑删除\n"
        "edit.confirm.hint=上下滑动返回\n"
        "edit.step.add.current=复制当前步骤添加\n"
        "edit.add.confirm.caption=添加\n"
        "edit.delete.step=删除步骤\n"
        "edit.delete.confirm.title=删除当前步骤？\n"
        "edit.delete.confirm.caption=删除\n"
        "edit.delete.confirm.action=确认删除\n"
        "common.cancel=取消\n"
        "error.storage=存储失败\n");
    HOST_TEST_ASSERT_TRUE(i18n_load(&fixture->i18n, I18N_LANGUAGE_ZH,
                                    chinese_pack));
    char english_pack[8192];
    strcpy(english_pack,
        "status.comparing=Checking\n"
        "status.disconnected=Disconnected\n"
        "status.needs.sync=Synchronization needed\n"
        "status.syncing=Synchronizing\n"
        "sync.stage.write=Writing parameters\n"
        "sync.stage.burr=Adjusting burr\n"
        "sync.stage.verify=Verifying\n"
        "sync.caption.communication=Communicating with CRYSTAL\n"
        "sync.caption.burr=Burr adjustment is not grinding\n"
        "status.ready=Ready\n"
        "status.unknown=Pending confirmation\n"
        "status.busy=Occupied\n"
        "status.sync.failed=Synchronization failed\n"
        "status.start.failed=Start failed\n"
        "home.action.comparing=Checking grinder parameters…\n"
        "home.readout.pending=…\n"
        "home.action.disconnected=Disconnected · short press to reconnect\n"
        "home.action.reconnecting=Connection lost · reconnecting automatically\n"
        "home.action.needs.sync=Short press to sync to grinder\n"
        "home.action.syncing=Synchronizing · please wait\n"
        "home.action.ready=Ready · short press to start\n"
        "home.action.sync.failed=Synchronization failed · short press to retry\n"
        "home.action.start.failed=Short press to return\n"
        "home.title.start.failed=Unable to start\n"
        "home.failure.disconnected=Grinder disconnected\n"
        "home.failure.occupied=Grinder is occupied by another device\n"
        "home.failure.unknown=Grinder state unknown; idle cannot be confirmed\n"
        "home.failure.generic=Abnormal grinder state; check and retry\n"
        "home.caption.sync.timeout=BLE write timed out; move closer and retry\n"
        "home.action.unknown=Confirm grinder state\n"
        "home.action.busy=Grinder busy\n"
        "home.caption.mismatch=Parameters differ: {0}\n"
        "home.hint.edit=Long press to edit recipe\n"
        "home.free.badge=Free\n"
        "common.list.separator=,\n"
        "metric.grind=Grind setting\n"
        "metric.motor=Rotations\n"
        "metric.feed=Feed value\n"
        "metric.weight=Reference dose\n"
        "metric.short.feed=Feed\n"
        "metric.short.weight=Dose\n"
        "metric.short.grind=Grind\n"
        "metric.short.motor=Turns\n"
        "metric.unit.weight=g\n"
        "parameter.separator=|\n"
        "settings.title=Settings\n"
        "settings.action.enter=Short press to enter\n"
        "settings.hint=Rotate to select · long press to return\n"
        "settings.subpage.hint=Long press to return to Settings\n"
        "settings.wifi=Wi-Fi setup\n"
        "wifi.softap=SoftAP enabled\n"
        "wifi.ssid=Network name\n"
        "wifi.open=Open after connecting your phone\n"
        "wifi.waiting=Waiting for phone connection…\n"
        "wifi.unconfigured=Not configured\n"
        "wifi.action.provision=Short press to start setup\n"
        "wifi.password=Hotspot password\n"
        "wifi.provisioning.hint=Long press to cancel setup and return\n"
        "wifi.station.ssid=Network name\n"
        "wifi.connected=Network connected\n"
        "wifi.action.reprovision=Short press to set up again\n"
        "wifi.connecting=Connecting to network…\n"
        "wifi.failed=Network connection failed\n"
        "wifi.reprovision.title=Set up Wi-Fi again?\n"
        "wifi.reprovision.subtitle=The current network will disconnect\n"
        "wifi.reprovision.hint=Short press again to confirm · long press to cancel\n"
        "settings.bind=Grinder binding / unbinding\n"
        "bind.title=Grinder binding\n"
        "bind.scanning=Scanning for grinders…\n"
        "bind.connection=Connection\n"
        "bind.signal=Signal\n"
        "connection.connected=Connected\n"
        "connection.connecting=Connecting…\n"
        "bind.action.disconnect=Short press to unbind\n"
        "bind.action.connect=Short press to bind\n"
        "settings.info=Device information\n"
        "info.ip=IP address\n"
        "info.ip.unavailable=Not configured\n"
        "info.firmware=Firmware version\n"
        "info.controller=Controller\n"
        "info.action.back=Short press to return\n"
        "settings.safety=Safety notice\n"
        "safety.subtitle=Read before use\n"
        "safety.copy=Bluetooth stop is not an emergency stop.\\nIf the device malfunctions, disconnect grinder power directly.\n"
        "safety.action.acknowledge=I understand\n"
        "settings.ota=OTA update\n"
        "ota.current.version=Current version {0}\n"
        "ota.latest=Already up to date\n"
        "ota.last.checked=Last checked: just now\n"
        "ota.action.check=Short press to check for updates\n"
        "settings.language=Language\n"
        "settings.language.zh=简体中文\n"
        "settings.language.en=English\n"
        "settings.language.hint=Rotate to select · short press to confirm · long press to return\n"
        "common.confirm=Confirm\n"
        "home.settings.system=System\n"
        "home.settings.caption=Network, binding, and device information\n"
        "home.settings.action=Short press to enter Settings\n"
        "home.settings.hint=Long press to return Home\n");
    strcat(english_pack,
        "wifi.guide.start=1. Short press to start the hotspot\n"
        "wifi.guide.connect=2. Join the BOCHOY-GW hotspot\n"
        "wifi.guide.open=3. Open http://192.168.8.1\n"
        "wifi.softap.starting=Starting hotspot…\n"
        "wifi.softap.failed=Hotspot failed; long press to return\n"
        "run.step.1=Step 1\n"
        "run.step.2=Step 2\n"
        "run.step.3=Step 3\n"
        "run.step.4=Step 4\n"
        "run.step.5=Step 5\n"
        "run.completed=Grinding complete\n"
        "run.complete.caption=All grinding steps are complete\n"
        "run.complete.action=Short press to return\n"
        "run.complete.hint=Every step actually completed\n"
        "run.elapsed={0}s\n"
        "run.elapsed.unit=s\n"
        "run.caption=Elapsed time · smart grinding\n"
        "run.action.stop=Hold for 2 seconds to stop\n"
        "run.hint=The ring indicates state, not progress\n"
        "run.preparing.title=Preparing next-step parameters…\n"
        "run.preparing.caption=Preloading step {0}\n"
        "run.preparing.action=Adjusting the burr\n"
        "run.preparing.hint=Burr adjustment is not grinding\n"
        "run.waiting.title=Step {0} complete\n"
        "run.waiting.next=Next · {0}\n"
        "run.waiting.action=Short press to start step {0}\n"
        "run.waiting.hint=Long press to abort playback\n"
        "run.step.done=Completed\n"
        "edit.title=Edit · {0}\n"
        "edit.badge.editing=Editing\n"
        "edit.badge.draft=Not written to grinder\n"
        "edit.caption.editing=Rotate to adjust · short press to confirm\n"
        "edit.caption.idle=Short press to enter numeric input\n"
        "edit.action.editing=Short press to confirm value\n"
        "edit.action.idle=Short press to adjust value\n"
        "edit.hint=Swipe to switch · long press to save\n"
        "edit.steps.page=Steps\n"
        "edit.steps.full=Maximum 5 steps\n"
        "edit.steps.minimum=Keep at least 1 step\n"
        "edit.steps.caption=Swipe up to add · swipe down to delete\n"
        "edit.confirm.hint=Swipe up or down to go back\n"
        "edit.step.add.current=Copy current step to add\n"
        "edit.add.confirm.caption=Add\n"
        "edit.delete.step=Delete step\n"
        "edit.delete.confirm.title=Delete current step?\n"
        "edit.delete.confirm.caption=Delete\n"
        "edit.delete.confirm.action=Confirm deletion\n"
        "common.cancel=Cancel\n"
        "error.storage=Storage failed\n");
    HOST_TEST_ASSERT_TRUE(i18n_load(&fixture->i18n, I18N_LANGUAGE_EN,
                                    english_pack));
    demo_device_init(&fixture->demo, &snapshot);
    actions_init(&fixture->actions, &fixture->store,
                 demo_device_device(&fixture->demo));
    HOST_TEST_ASSERT_EQ_INT(ACTIONS_RESULT_OK,
                            actions_select(&fixture->actions,
                                           recipe_store_selection(&fixture->store),
                                           0));
    HOST_TEST_ASSERT_EQ_INT(WIFI_MANAGER_OK,
                            wifi_manager_init(&fixture->wifi, &storage,
                                              "BOCHOY-GW-8F2C", sequential_random,
                                              &fixture->random_value));
    wifi_manager_start(&fixture->wifi);
    ui_controller_init(&fixture->ui, &fixture->actions, &fixture->i18n,
                       &fixture->settings, &fixture->wifi);
}

static void fixture_tick(ui_fixture_t *fixture, uint32_t now_ms)
{
    demo_device_tick(&fixture->demo, now_ms);
    actions_tick(&fixture->actions, now_ms);
    ui_controller_tick(&fixture->ui, now_ms);
}

static void fixture_open_numeric_edit(ui_fixture_t *fixture, uint8_t metric_index)
{
    ui_controller_press_down(&fixture->ui, 100);
    fixture_tick(fixture, 2100);
    ui_controller_press_up(&fixture->ui, 2101);
    if (metric_index > 0) {
        ui_controller_swipe_metric(&fixture->ui, metric_index);
    }
    ui_controller_short_press(&fixture->ui, 2200);
}

static void initial_view_is_the_selected_recipe_on_the_home_screen(void)
{
    ui_fixture_t fixture;
    const ui_view_data_t *view;

    fixture_init(&fixture);
    view = ui_controller_view_data(&fixture.ui);
    HOST_TEST_ASSERT_EQ_INT(UI_SCREEN_HOME, view->screen);
    HOST_TEST_ASSERT_EQ_INT(UI_TONE_GRAY, view->tone);
    HOST_TEST_ASSERT_STREQ("三明治", view->recipe_name);
}

typedef enum {
    HOME_SNAPSHOT_IDLE,
    HOME_SNAPSHOT_DISCONNECTED,
    HOME_SNAPSHOT_UNKNOWN,
    HOME_SNAPSHOT_ACTIVE
} home_snapshot_kind_t;

typedef struct {
    actions_phase_t phase;
    home_snapshot_kind_t snapshot_kind;
    ui_tone_t tone;
    bool spinner;
    bool action_enabled;
    const char *status;
    const char *action;
} expected_home_state_t;

static void home_view_maps_every_prototype_status(void)
{
    static const expected_home_state_t expected[] = {
        {ACTIONS_PHASE_COMPARING, HOME_SNAPSHOT_IDLE, UI_TONE_GRAY, false, false,
         "待比较", "正在检查磨豆机参数…"},
        {ACTIONS_PHASE_UNAVAILABLE, HOME_SNAPSHOT_DISCONNECTED, UI_TONE_GRAY,
         false, true, "未连接", "未连接 · 短按重连"},
        {ACTIONS_PHASE_NEEDS_SYNC, HOME_SNAPSHOT_IDLE, UI_TONE_AMBER, false, true,
         "待同步", "短按同步到磨豆机"},
        {ACTIONS_PHASE_SYNCING, HOME_SNAPSHOT_IDLE, UI_TONE_MINT, true, false,
         "同步中", "同步中 · 请稍候"},
        {ACTIONS_PHASE_READY, HOME_SNAPSHOT_IDLE, UI_TONE_GREEN, false, true,
         "就绪", "就绪 · 短按启动"},
        {ACTIONS_PHASE_SYNC_FAILED, HOME_SNAPSHOT_IDLE, UI_TONE_AMBER, false, true,
         "同步失败", "同步失败 · 短按重试"},
        {ACTIONS_PHASE_START_FAILED, HOME_SNAPSHOT_IDLE, UI_TONE_RED, false, true,
         "启动失败", "短按返回"},
        {ACTIONS_PHASE_UNAVAILABLE, HOME_SNAPSHOT_UNKNOWN, UI_TONE_GRAY,
         false, false, "待确认", "设备状态待确认"},
        {ACTIONS_PHASE_UNAVAILABLE, HOME_SNAPSHOT_ACTIVE, UI_TONE_GRAY,
         false, false, "被占用", "磨豆机忙碌"},
    };
    ui_fixture_t fixture;

    fixture_init(&fixture);
    for (size_t i = 0; i < sizeof(expected) / sizeof(expected[0]); ++i) {
        grinder_snapshot_t snapshot = demo_idle_snapshot();
        if (expected[i].snapshot_kind == HOME_SNAPSHOT_DISCONNECTED) {
            snapshot.connected = false;
        } else if (expected[i].snapshot_kind == HOME_SNAPSHOT_UNKNOWN) {
            snapshot.activity = GRINDER_ACTIVITY_UNKNOWN;
        } else if (expected[i].snapshot_kind == HOME_SNAPSHOT_ACTIVE) {
            snapshot.activity = GRINDER_ACTIVITY_ACTIVE;
        }
        fixture.actions.phase = expected[i].phase;
        fixture.actions.occupied = false;
        fake_device_set_snapshot(&fixture.demo.fake, &snapshot);
        ui_controller_tick(&fixture.ui, 0);
        const ui_view_data_t *view = ui_controller_view_data(&fixture.ui);
        HOST_TEST_ASSERT_EQ_INT(UI_SCREEN_HOME, view->screen);
        HOST_TEST_ASSERT_EQ_INT(expected[i].tone, view->tone);
        HOST_TEST_ASSERT_EQ_INT(expected[i].spinner, view->spinner);
        HOST_TEST_ASSERT_EQ_INT(expected[i].action_enabled, view->action_enabled);
        HOST_TEST_ASSERT_STREQ(expected[i].status, view->status);
        HOST_TEST_ASSERT_STREQ(expected[i].action, view->action);
    }
}

static void automatic_reconnect_home_disables_the_manual_reconnect_prompt(void)
{
    ui_fixture_t fixture;
    grinder_snapshot_t snapshot = demo_idle_snapshot();

    fixture_init(&fixture);
    snapshot.connected = false;
    snapshot.connecting = true;
    fake_device_set_snapshot(&fixture.demo.fake, &snapshot);
    fixture_tick(&fixture, 1001);

    const ui_view_data_t *view = ui_controller_view_data(&fixture.ui);
    HOST_TEST_ASSERT_EQ_INT(ACTIONS_PHASE_UNAVAILABLE,
                            actions_status(&fixture.actions).phase);
    HOST_TEST_ASSERT_EQ_INT(UI_TONE_GRAY, view->tone);
    HOST_TEST_ASSERT_STREQ("未连接", view->status);
    HOST_TEST_ASSERT_STREQ("连接中断 · 正在自动重连", view->action);
    HOST_TEST_ASSERT_TRUE(!view->action_enabled);
}

static void automatic_reconnect_backoff_home_disables_the_manual_prompt(void)
{
    ui_fixture_t fixture;
    grinder_snapshot_t snapshot = demo_idle_snapshot();

    fixture_init(&fixture);
    snapshot.connected = false;
    snapshot.connecting = false;
    snapshot.reconnecting = true;
    fake_device_set_snapshot(&fixture.demo.fake, &snapshot);
    fixture_tick(&fixture, 1001);

    const ui_view_data_t *view = ui_controller_view_data(&fixture.ui);
    HOST_TEST_ASSERT_EQ_INT(UI_TONE_GRAY, view->tone);
    HOST_TEST_ASSERT_STREQ("未连接", view->status);
    HOST_TEST_ASSERT_STREQ("连接中断 · 正在自动重连", view->action);
    HOST_TEST_ASSERT_TRUE(!view->action_enabled);
}

static void settled_home_shows_first_step_parameters_and_all_mismatches(void)
{
    ui_fixture_t fixture;

    fixture_init(&fixture);
    fixture_tick(&fixture, 1001);
    const ui_view_data_t *view = ui_controller_view_data(&fixture.ui);
    HOST_TEST_ASSERT_EQ_INT(ACTIONS_PHASE_NEEDS_SYNC,
                            actions_status(&fixture.actions).phase);
    HOST_TEST_ASSERT_STREQ("三明治", view->recipe_name);
    HOST_TEST_ASSERT_STREQ("细粉", view->step_label);
    HOST_TEST_ASSERT_EQ_INT(0, view->step_index);
    HOST_TEST_ASSERT_EQ_INT(3, view->step_count);
    HOST_TEST_ASSERT_STREQ("1/3", view->step_position);
    HOST_TEST_ASSERT_TRUE(!view->free_recipe);
    HOST_TEST_ASSERT_STREQ("420", view->grind_value);
    HOST_TEST_ASSERT_STREQ("研磨度", view->metric_label);
    HOST_TEST_ASSERT_STREQ("260", view->motor_value);
    HOST_TEST_ASSERT_STREQ("8", view->feed_value);
    HOST_TEST_ASSERT_TRUE(view->has_reference_dose);
    HOST_TEST_ASSERT_STREQ("6.0", view->reference_dose_value);
    HOST_TEST_ASSERT_STREQ("研磨度、转数、下豆值不一致", view->caption);
    HOST_TEST_ASSERT_STREQ("长按编辑方案", view->hint);
}

static void settled_home_formats_the_complete_localized_parameter_strip(void)
{
    ui_fixture_t fixture;

    fixture_init(&fixture);
    fixture_tick(&fixture, 1001);
    const ui_view_data_t *view = ui_controller_view_data(&fixture.ui);
    HOST_TEST_ASSERT_STREQ("转数 260  |  下豆 8  |  豆重 6.0",
                           view->parameter_text);
}

static void comparing_home_marks_the_large_grind_readout_as_pending(void)
{
    ui_fixture_t fixture;

    fixture_init(&fixture);
    HOST_TEST_ASSERT_TRUE(ui_controller_view_data(&fixture.ui)->home_readout_pending);
    HOST_TEST_ASSERT_STREQ("…", ui_controller_view_data(&fixture.ui)->home_readout_value);
    fixture_tick(&fixture, 1001);
    HOST_TEST_ASSERT_TRUE(!ui_controller_view_data(&fixture.ui)->home_readout_pending);
    HOST_TEST_ASSERT_STREQ("420", ui_controller_view_data(&fixture.ui)->home_readout_value);
}

static void home_rotation_cycles_recipes_free_recipe_and_settings(void)
{
    ui_fixture_t fixture;
    const ui_view_data_t *view;

    fixture_init(&fixture);
    ui_controller_rotate(&fixture.ui, 1, 0, 100);
    view = ui_controller_view_data(&fixture.ui);
    HOST_TEST_ASSERT_STREQ("拿铁常用", view->recipe_name);
    HOST_TEST_ASSERT_EQ_INT(1, recipe_store_selection(&fixture.store).persistent_index);
    HOST_TEST_ASSERT_EQ_INT(ACTIONS_PHASE_COMPARING,
                            actions_status(&fixture.actions).phase);

    ui_controller_rotate(&fixture.ui, -1, 0, 200);
    HOST_TEST_ASSERT_STREQ("三明治",
                           ui_controller_view_data(&fixture.ui)->recipe_name);
    ui_controller_rotate(&fixture.ui, -1, 0, 300);
    view = ui_controller_view_data(&fixture.ui);
    HOST_TEST_ASSERT_TRUE(view->home_settings_entry);
    HOST_TEST_ASSERT_STREQ("系统", view->status);
    HOST_TEST_ASSERT_STREQ("设置", view->title);
    HOST_TEST_ASSERT_STREQ("网络、绑定与设备信息", view->caption);
    HOST_TEST_ASSERT_STREQ("短按进入设置", view->action);
    HOST_TEST_ASSERT_STREQ("长按返回主页", view->hint);
    HOST_TEST_ASSERT_STREQ("", view->recipe_name);
    HOST_TEST_ASSERT_TRUE(view->action_enabled);
    HOST_TEST_ASSERT_EQ_INT(RECIPE_SELECTION_PERSISTENT,
                            recipe_store_selection(&fixture.store).type);
    HOST_TEST_ASSERT_EQ_INT(0, recipe_store_selection(&fixture.store).persistent_index);

    ui_controller_rotate(&fixture.ui, -1, 0, 400);
    view = ui_controller_view_data(&fixture.ui);
    HOST_TEST_ASSERT_TRUE(!view->home_settings_entry);
    HOST_TEST_ASSERT_TRUE(view->free_recipe);
    HOST_TEST_ASSERT_STREQ("", view->free_badge);
    HOST_TEST_ASSERT_STREQ("自由研磨", view->recipe_name);
    HOST_TEST_ASSERT_EQ_INT(RECIPE_SELECTION_FREE,
                            recipe_store_selection(&fixture.store).type);

    ui_controller_rotate(&fixture.ui, -1, 0, 500);
    HOST_TEST_ASSERT_STREQ("挂耳咖啡",
                           ui_controller_view_data(&fixture.ui)->recipe_name);
    ui_controller_rotate(&fixture.ui, 1, 0, 600);
    HOST_TEST_ASSERT_TRUE(ui_controller_view_data(&fixture.ui)->free_recipe);
    ui_controller_rotate(&fixture.ui, 1, 0, 700);
    HOST_TEST_ASSERT_TRUE(ui_controller_view_data(&fixture.ui)->home_settings_entry);
    ui_controller_rotate(&fixture.ui, 1, 0, 800);
    view = ui_controller_view_data(&fixture.ui);
    HOST_TEST_ASSERT_TRUE(!view->home_settings_entry);
    HOST_TEST_ASSERT_STREQ("三明治", view->recipe_name);
}

static void home_short_press_syncs_and_locks_local_input_until_completion(void)
{
    ui_fixture_t fixture;

    fixture_init(&fixture);
    fixture_tick(&fixture, 1001);
    ui_controller_short_press(&fixture.ui, 1100);
    HOST_TEST_ASSERT_EQ_INT(1, fixture.demo.fake.set_params_calls);
    HOST_TEST_ASSERT_EQ_INT(ACTIONS_PHASE_SYNCING,
                            actions_status(&fixture.actions).phase);
    HOST_TEST_ASSERT_TRUE(ui_controller_view_data(&fixture.ui)->spinner);
    HOST_TEST_ASSERT_TRUE(!ui_controller_view_data(&fixture.ui)->action_enabled);

    ui_controller_rotate(&fixture.ui, 1, 0, 1200);
    ui_controller_short_press(&fixture.ui, 1200);
    HOST_TEST_ASSERT_EQ_INT(0, recipe_store_selection(&fixture.store).persistent_index);
    HOST_TEST_ASSERT_EQ_INT(1, fixture.demo.fake.set_params_calls);

    fixture_tick(&fixture, 1100);
    fixture_tick(&fixture, 3099);
    HOST_TEST_ASSERT_EQ_INT(ACTIONS_PHASE_SYNCING,
                            actions_status(&fixture.actions).phase);
    fixture_tick(&fixture, 3100);
    HOST_TEST_ASSERT_EQ_INT(ACTIONS_PHASE_READY,
                            actions_status(&fixture.actions).phase);
    HOST_TEST_ASSERT_EQ_INT(0, fixture.demo.fake.start_calls);
    HOST_TEST_ASSERT_EQ_INT(UI_TONE_GREEN,
                            ui_controller_view_data(&fixture.ui)->tone);
}

static void settings_entry_short_press_opens_settings_without_touching_the_grinder(void)
{
    ui_fixture_t fixture;

    fixture_init(&fixture);
    ui_controller_rotate(&fixture.ui, -1, 0, 100);
    ui_controller_short_press(&fixture.ui, 200);
    HOST_TEST_ASSERT_EQ_INT(UI_SCREEN_SETTINGS,
                            ui_controller_view_data(&fixture.ui)->screen);
    HOST_TEST_ASSERT_EQ_INT(0, fixture.ui.settings_index);
    HOST_TEST_ASSERT_EQ_INT(0, fixture.demo.fake.set_params_calls);
    HOST_TEST_ASSERT_EQ_INT(0, fixture.demo.fake.start_calls);
}

static void single_step_playback_runs_times_completes_and_returns_to_a_fresh_comparison(void)
{
    ui_fixture_t fixture;
    const ui_view_data_t *view;

    fixture_init(&fixture);
    ui_controller_rotate(&fixture.ui, 1, 0, 100);
    fixture_tick(&fixture, 1101);
    HOST_TEST_ASSERT_EQ_INT(ACTIONS_PHASE_READY,
                            actions_status(&fixture.actions).phase);

    ui_controller_short_press(&fixture.ui, 1200);
    view = ui_controller_view_data(&fixture.ui);
    HOST_TEST_ASSERT_EQ_INT(1, fixture.demo.fake.start_calls);
    HOST_TEST_ASSERT_EQ_INT(UI_SCREEN_RUNNING, view->screen);
    HOST_TEST_ASSERT_EQ_INT(UI_TONE_BLUE, view->tone);
    HOST_TEST_ASSERT_STREQ("拿铁常用", view->recipe_name);
    HOST_TEST_ASSERT_STREQ("意式", view->step_label);
    HOST_TEST_ASSERT_STREQ("第一步", view->step_ordinal);
    HOST_TEST_ASSERT_STREQ("长按 2 秒停止", view->action);
    HOST_TEST_ASSERT_TRUE(view->action_enabled);

    fixture_tick(&fixture, 1200);
    fixture_tick(&fixture, 1700);
    view = ui_controller_view_data(&fixture.ui);
    HOST_TEST_ASSERT_EQ_INT(ACTIONS_PHASE_RUNNING,
                            actions_status(&fixture.actions).phase);
    HOST_TEST_ASSERT_EQ_INT(UI_SCREEN_RUNNING, view->screen);
    HOST_TEST_ASSERT_STREQ("0秒", view->elapsed_value);
    HOST_TEST_ASSERT_STREQ("0", view->elapsed_number);
    HOST_TEST_ASSERT_STREQ("", view->elapsed_unit);
    fixture_tick(&fixture, 2700);
    HOST_TEST_ASSERT_STREQ("1秒", ui_controller_view_data(&fixture.ui)->elapsed_value);
    HOST_TEST_ASSERT_STREQ("1", ui_controller_view_data(&fixture.ui)->elapsed_number);

    ui_controller_short_press(&fixture.ui, 2701);
    ui_controller_rotate(&fixture.ui, 1, 0, 2701);
    HOST_TEST_ASSERT_EQ_INT(0, fixture.demo.fake.stop_calls);
    HOST_TEST_ASSERT_EQ_INT(1, recipe_store_selection(&fixture.store).persistent_index);
    fixture_tick(&fixture, 6699);
    HOST_TEST_ASSERT_EQ_INT(UI_SCREEN_RUNNING,
                            ui_controller_view_data(&fixture.ui)->screen);
    fixture_tick(&fixture, 6700);
    view = ui_controller_view_data(&fixture.ui);
    HOST_TEST_ASSERT_EQ_INT(ACTIONS_PHASE_COMPLETE,
                            actions_status(&fixture.actions).phase);
    HOST_TEST_ASSERT_EQ_INT(UI_SCREEN_COMPLETE, view->screen);
    HOST_TEST_ASSERT_EQ_INT(UI_TONE_BLUE, view->tone);
    HOST_TEST_ASSERT_STREQ("研磨完成", view->title);
    HOST_TEST_ASSERT_STREQ("", view->caption);
    HOST_TEST_ASSERT_STREQ("短按返回", view->action);
    HOST_TEST_ASSERT_STREQ("", view->hint);
    HOST_TEST_ASSERT_EQ_INT(1, view->completed_mask);
    HOST_TEST_ASSERT_EQ_INT(0, view->summary_count);
    HOST_TEST_ASSERT_TRUE(view->action_enabled);

    ui_controller_short_press(&fixture.ui, 6800);
    HOST_TEST_ASSERT_EQ_INT(UI_SCREEN_HOME,
                            ui_controller_view_data(&fixture.ui)->screen);
    HOST_TEST_ASSERT_EQ_INT(ACTIONS_PHASE_COMPARING,
                            actions_status(&fixture.actions).phase);
    fixture_tick(&fixture, 7801);
    HOST_TEST_ASSERT_EQ_INT(ACTIONS_PHASE_READY,
                            actions_status(&fixture.actions).phase);
    HOST_TEST_ASSERT_EQ_INT(1, fixture.demo.fake.start_calls);
}

static void multi_step_playback_prepares_waits_for_confirmation_without_a_step_summary(void)
{
    ui_fixture_t fixture;
    grinder_snapshot_t matching = demo_idle_snapshot();
    const ui_view_data_t *view;

    matching.current_grind = 420;
    matching.target_grind = 420;
    matching.motor = 260;
    matching.feed = 8;
    fixture_init(&fixture);
    fake_device_set_snapshot(&fixture.demo.fake, &matching);
    fixture_tick(&fixture, 1001);
    HOST_TEST_ASSERT_EQ_INT(ACTIONS_PHASE_READY,
                            actions_status(&fixture.actions).phase);
    ui_controller_short_press(&fixture.ui, 1100);
    fixture_tick(&fixture, 1100);
    fixture_tick(&fixture, 1600);
    fixture_tick(&fixture, 6600);
    fixture_tick(&fixture, 6600);

    view = ui_controller_view_data(&fixture.ui);
    HOST_TEST_ASSERT_EQ_INT(ACTIONS_PHASE_PREPARING_NEXT,
                            actions_status(&fixture.actions).phase);
    HOST_TEST_ASSERT_EQ_INT(UI_SCREEN_PREPARING, view->screen);
    HOST_TEST_ASSERT_EQ_INT(UI_TONE_MINT, view->tone);
    HOST_TEST_ASSERT_TRUE(view->spinner);
    HOST_TEST_ASSERT_TRUE(!view->action_enabled);
    HOST_TEST_ASSERT_STREQ("中粉", view->step_label);
    HOST_TEST_ASSERT_STREQ("第二步", view->step_ordinal);
    HOST_TEST_ASSERT_STREQ("2/3", view->step_position);
    HOST_TEST_ASSERT_STREQ("准备下一步参数…", view->title);
    HOST_TEST_ASSERT_STREQ("预装第 2 步", view->caption);
    HOST_TEST_ASSERT_STREQ("正在调整刀盘", view->action);
    HOST_TEST_ASSERT_STREQ("刀盘调整不是研磨", view->hint);
    HOST_TEST_ASSERT_EQ_INT(1, view->completed_mask);

    fixture_tick(&fixture, 8600);
    fixture_tick(&fixture, 8999);
    view = ui_controller_view_data(&fixture.ui);
    HOST_TEST_ASSERT_EQ_INT(ACTIONS_PHASE_AWAIT_NEXT,
                            actions_status(&fixture.actions).phase);
    HOST_TEST_ASSERT_EQ_INT(UI_SCREEN_WAITING, view->screen);
    HOST_TEST_ASSERT_EQ_INT(UI_TONE_GREEN, view->tone);
    HOST_TEST_ASSERT_TRUE(!view->spinner);
    HOST_TEST_ASSERT_TRUE(view->action_enabled);
    HOST_TEST_ASSERT_STREQ("680", view->grind_value);
    HOST_TEST_ASSERT_STREQ("研磨度", view->metric_label);
    HOST_TEST_ASSERT_STREQ("", view->subtitle);
    HOST_TEST_ASSERT_STREQ("", view->title);
    HOST_TEST_ASSERT_STREQ("第二步", view->step_ordinal);
    HOST_TEST_ASSERT_STREQ("短按开始第 2 步", view->action);
    HOST_TEST_ASSERT_STREQ("长按终止播放", view->hint);
    HOST_TEST_ASSERT_EQ_INT(1, fixture.demo.fake.start_calls);

    ui_controller_short_press(&fixture.ui, 9000);
    fixture_tick(&fixture, 9000);
    fixture_tick(&fixture, 9500);
    HOST_TEST_ASSERT_EQ_INT(2, fixture.demo.fake.start_calls);
    fixture_tick(&fixture, 14500);
    fixture_tick(&fixture, 14500);
    fixture_tick(&fixture, 16500);
    HOST_TEST_ASSERT_EQ_INT(UI_SCREEN_WAITING,
                            ui_controller_view_data(&fixture.ui)->screen);
    HOST_TEST_ASSERT_STREQ("粗粉", ui_controller_view_data(&fixture.ui)->step_label);
    ui_controller_short_press(&fixture.ui, 17000);
    fixture_tick(&fixture, 17000);
    fixture_tick(&fixture, 17500);
    fixture_tick(&fixture, 22500);

    view = ui_controller_view_data(&fixture.ui);
    HOST_TEST_ASSERT_EQ_INT(UI_SCREEN_COMPLETE, view->screen);
    HOST_TEST_ASSERT_EQ_INT(3, fixture.demo.fake.start_calls);
    HOST_TEST_ASSERT_EQ_INT(7, view->completed_mask);
    HOST_TEST_ASSERT_EQ_INT(0, view->summary_count);
}

static void physical_long_press_requires_two_seconds_and_stops_only_once(void)
{
    ui_fixture_t fixture;

    fixture_init(&fixture);
    ui_controller_rotate(&fixture.ui, 1, 0, 100);
    fixture_tick(&fixture, 1101);
    ui_controller_short_press(&fixture.ui, 1200);
    fixture_tick(&fixture, 1200);
    fixture_tick(&fixture, 1700);

    ui_controller_press_down(&fixture.ui, 2000);
    fixture_tick(&fixture, 2999);
    ui_controller_press_up(&fixture.ui, 3000);
    HOST_TEST_ASSERT_EQ_INT(0, fixture.demo.fake.stop_calls);

    ui_controller_press_down(&fixture.ui, 4000);
    fixture_tick(&fixture, 5999);
    HOST_TEST_ASSERT_EQ_INT(0, fixture.demo.fake.stop_calls);
    fixture_tick(&fixture, 6000);
    HOST_TEST_ASSERT_EQ_INT(1, fixture.demo.fake.stop_calls);
    HOST_TEST_ASSERT_EQ_INT(ACTIONS_PHASE_STOPPING,
                            actions_status(&fixture.actions).phase);
    fixture_tick(&fixture, 6001);
    HOST_TEST_ASSERT_EQ_INT(1, fixture.demo.fake.stop_calls);
    ui_controller_press_up(&fixture.ui, 6100);
    HOST_TEST_ASSERT_EQ_INT(1, fixture.demo.fake.stop_calls);
    fixture_tick(&fixture, 6501);
    HOST_TEST_ASSERT_EQ_INT(UI_SCREEN_HOME,
                            ui_controller_view_data(&fixture.ui)->screen);
    HOST_TEST_ASSERT_EQ_INT(1, fixture.demo.fake.stop_calls);
}

static void edit_long_press_opens_a_draft_and_numeric_rotation_changes_only_the_draft(void)
{
    ui_fixture_t fixture;
    const ui_view_data_t *view;

    fixture_init(&fixture);
    ui_controller_press_down(&fixture.ui, 100);
    fixture_tick(&fixture, 2099);
    HOST_TEST_ASSERT_EQ_INT(UI_SCREEN_HOME,
                            ui_controller_view_data(&fixture.ui)->screen);
    fixture_tick(&fixture, 2100);
    ui_controller_press_up(&fixture.ui, 2101);
    view = ui_controller_view_data(&fixture.ui);
    HOST_TEST_ASSERT_EQ_INT(UI_SCREEN_EDIT, view->screen);
    HOST_TEST_ASSERT_EQ_INT(UI_TONE_AMBER, view->tone);
    HOST_TEST_ASSERT_STREQ("三明治", view->title);
    HOST_TEST_ASSERT_STREQ("三明治", view->recipe_name);
    HOST_TEST_ASSERT_STREQ("细粉", view->step_label);
    HOST_TEST_ASSERT_EQ_INT(3, view->step_tab_count);
    HOST_TEST_ASSERT_STREQ("1", view->step_tab_labels[0]);
    HOST_TEST_ASSERT_STREQ("2", view->step_tab_labels[1]);
    HOST_TEST_ASSERT_STREQ("3", view->step_tab_labels[2]);
    HOST_TEST_ASSERT_EQ_INT(0, view->metric_index);
    HOST_TEST_ASSERT_TRUE(!view->editing_value);
    HOST_TEST_ASSERT_STREQ("研磨度", view->metric_label);
    HOST_TEST_ASSERT_EQ_INT(5, view->metric_tab_count);
    HOST_TEST_ASSERT_STREQ("研磨", view->metric_tabs[0]);
    HOST_TEST_ASSERT_STREQ("转数", view->metric_tabs[1]);
    HOST_TEST_ASSERT_STREQ("下豆", view->metric_tabs[2]);
    HOST_TEST_ASSERT_STREQ("豆重", view->metric_tabs[3]);
    HOST_TEST_ASSERT_STREQ("步骤", view->metric_tabs[4]);
    HOST_TEST_ASSERT_STREQ("420", view->metric_value);
    HOST_TEST_ASSERT_STREQ("未写入磨豆机", view->status);
    HOST_TEST_ASSERT_STREQ("短按进入数值输入", view->caption);
    HOST_TEST_ASSERT_STREQ("短按调整数值", view->action);
    HOST_TEST_ASSERT_STREQ("左右滑动切换 · 长按保存", view->hint);

    ui_controller_short_press(&fixture.ui, 2200);
    view = ui_controller_view_data(&fixture.ui);
    HOST_TEST_ASSERT_TRUE(view->editing_value);
    HOST_TEST_ASSERT_STREQ("输入中", view->status);
    HOST_TEST_ASSERT_STREQ("旋转调值 · 短按确认", view->caption);
    HOST_TEST_ASSERT_STREQ("短按确认数值", view->action);
    ui_controller_rotate(&fixture.ui, 1, 0, 2300);
    HOST_TEST_ASSERT_STREQ("421", ui_controller_view_data(&fixture.ui)->metric_value);
    HOST_TEST_ASSERT_EQ_INT(420,
                            recipe_store_persistent_at(&fixture.store, 0)->steps[0].grind_setting);
    HOST_TEST_ASSERT_EQ_INT(0, fixture.demo.fake.set_params_calls);
    HOST_TEST_ASSERT_EQ_INT(0, fixture.demo.fake.start_calls);
    ui_controller_short_press(&fixture.ui, 2400);
    HOST_TEST_ASSERT_TRUE(!ui_controller_view_data(&fixture.ui)->editing_value);
}

static void numeric_edit_value_blinks_every_half_second(void)
{
    ui_fixture_t fixture;

    fixture_init(&fixture);
    ui_controller_press_down(&fixture.ui, 100);
    fixture_tick(&fixture, 2100);
    ui_controller_press_up(&fixture.ui, 2101);
    ui_controller_short_press(&fixture.ui, 2200);
    HOST_TEST_ASSERT_TRUE(ui_controller_view_data(&fixture.ui)->edit_value_visible);

    fixture_tick(&fixture, 2699);
    HOST_TEST_ASSERT_TRUE(ui_controller_view_data(&fixture.ui)->edit_value_visible);
    fixture_tick(&fixture, 2700);
    HOST_TEST_ASSERT_TRUE(!ui_controller_view_data(&fixture.ui)->edit_value_visible);
    fixture_tick(&fixture, 3199);
    HOST_TEST_ASSERT_TRUE(!ui_controller_view_data(&fixture.ui)->edit_value_visible);
    fixture_tick(&fixture, 3200);
    HOST_TEST_ASSERT_TRUE(ui_controller_view_data(&fixture.ui)->edit_value_visible);
}

static void rotation_during_the_hidden_phase_makes_the_numeric_value_visible(void)
{
    ui_fixture_t fixture;

    fixture_init(&fixture);
    fixture_open_numeric_edit(&fixture, 0);
    fixture_tick(&fixture, 2700);
    HOST_TEST_ASSERT_TRUE(!ui_controller_view_data(&fixture.ui)->edit_value_visible);

    ui_controller_rotate(&fixture.ui, 1, 2700, 2750);
    HOST_TEST_ASSERT_TRUE(ui_controller_view_data(&fixture.ui)->edit_value_visible);
}

static void numeric_value_stays_visible_for_one_second_after_rotation(void)
{
    ui_fixture_t fixture;

    fixture_init(&fixture);
    fixture_open_numeric_edit(&fixture, 0);
    ui_controller_rotate(&fixture.ui, 1, 2700, 2750);
    fixture_tick(&fixture, 3749);
    HOST_TEST_ASSERT_TRUE(ui_controller_view_data(&fixture.ui)->edit_value_visible);
}

static void rotation_pause_resumes_in_the_visible_phase_after_one_second(void)
{
    ui_fixture_t fixture;

    fixture_init(&fixture);
    fixture_open_numeric_edit(&fixture, 0);
    ui_controller_rotate(&fixture.ui, 1, 2700, 2750);
    fixture_tick(&fixture, 3750);
    HOST_TEST_ASSERT_TRUE(ui_controller_view_data(&fixture.ui)->edit_value_visible);
    fixture_tick(&fixture, 4250);
    HOST_TEST_ASSERT_TRUE(!ui_controller_view_data(&fixture.ui)->edit_value_visible);
}

static void reentering_numeric_edit_clears_the_rotation_pause(void)
{
    ui_fixture_t fixture;

    fixture_init(&fixture);
    fixture_open_numeric_edit(&fixture, 0);
    ui_controller_rotate(&fixture.ui, 1, 2700, 2750);
    ui_controller_short_press(&fixture.ui, 2800);
    ui_controller_short_press(&fixture.ui, 3000);
    fixture_tick(&fixture, 3500);
    HOST_TEST_ASSERT_TRUE(!ui_controller_view_data(&fixture.ui)->edit_value_visible);
}

static void each_numeric_rotation_restarts_the_one_second_pause(void)
{
    ui_fixture_t fixture;

    fixture_init(&fixture);
    fixture_open_numeric_edit(&fixture, 0);
    ui_controller_rotate(&fixture.ui, 1, 2700, 2750);
    ui_controller_rotate(&fixture.ui, 1, 3550, 3600);
    fixture_tick(&fixture, 4599);
    HOST_TEST_ASSERT_TRUE(ui_controller_view_data(&fixture.ui)->edit_value_visible);
}

static void clamped_numeric_rotation_also_pauses_blinking(void)
{
    ui_fixture_t fixture;

    fixture_init(&fixture);
    fixture_open_numeric_edit(&fixture, 0);
    ui_controller_rotate(&fixture.ui, 1500, 2700, 2750);
    HOST_TEST_ASSERT_STREQ("1500", ui_controller_view_data(&fixture.ui)->metric_value);
    fixture_tick(&fixture, 3749);
    HOST_TEST_ASSERT_TRUE(ui_controller_view_data(&fixture.ui)->edit_value_visible);
}

static void edit_navigation_separates_step_metric_and_value_input_with_clamping(void)
{
    ui_fixture_t fixture;
    const ui_view_data_t *view;

    fixture_init(&fixture);
    ui_controller_press_down(&fixture.ui, 100);
    fixture_tick(&fixture, 2100);
    ui_controller_press_up(&fixture.ui, 2101);

    ui_controller_rotate(&fixture.ui, 1, 0, 2200);
    view = ui_controller_view_data(&fixture.ui);
    HOST_TEST_ASSERT_EQ_INT(1, view->step_index);
    HOST_TEST_ASSERT_STREQ("中粉", view->step_label);
    HOST_TEST_ASSERT_STREQ("680", view->metric_value);
    ui_controller_rotate(&fixture.ui, -1, 0, 2300);
    HOST_TEST_ASSERT_EQ_INT(0, ui_controller_view_data(&fixture.ui)->step_index);

    ui_controller_swipe_metric(&fixture.ui, 1);
    HOST_TEST_ASSERT_EQ_INT(1, ui_controller_view_data(&fixture.ui)->metric_index);
    HOST_TEST_ASSERT_STREQ("转数", ui_controller_view_data(&fixture.ui)->metric_label);
    ui_controller_short_press(&fixture.ui, 2400);
    ui_controller_rotate(&fixture.ui, -100, 0, 2500);
    HOST_TEST_ASSERT_STREQ("0", ui_controller_view_data(&fixture.ui)->metric_value);
    ui_controller_swipe_metric(&fixture.ui, 1);
    HOST_TEST_ASSERT_EQ_INT(1, ui_controller_view_data(&fixture.ui)->metric_index);
    ui_controller_short_press(&fixture.ui, 2600);

    ui_controller_swipe_metric(&fixture.ui, 1);
    ui_controller_swipe_metric(&fixture.ui, 1);
    view = ui_controller_view_data(&fixture.ui);
    HOST_TEST_ASSERT_EQ_INT(3, view->metric_index);
    HOST_TEST_ASSERT_STREQ("参考豆重", view->metric_label);
    HOST_TEST_ASSERT_STREQ("", view->metric_unit);
    ui_controller_short_press(&fixture.ui, 2700);
    ui_controller_rotate(&fixture.ui, -60, 0, 2800);
    view = ui_controller_view_data(&fixture.ui);
    HOST_TEST_ASSERT_STREQ("0", view->metric_value);
    HOST_TEST_ASSERT_TRUE(!view->has_reference_dose);
    ui_controller_rotate(&fixture.ui, -1, 0, 2900);
    HOST_TEST_ASSERT_STREQ("0", ui_controller_view_data(&fixture.ui)->metric_value);
    ui_controller_rotate(&fixture.ui, 1, 0, 3000);
    HOST_TEST_ASSERT_STREQ("0.1", ui_controller_view_data(&fixture.ui)->metric_value);
    HOST_TEST_ASSERT_TRUE(ui_controller_view_data(&fixture.ui)->has_reference_dose);
    HOST_TEST_ASSERT_EQ_INT(1, fixture.ui.edit_draft.steps[0].reference_dose_tenths);
    ui_controller_rotate(&fixture.ui, 1, 0, 3300);
    HOST_TEST_ASSERT_STREQ("0.2", ui_controller_view_data(&fixture.ui)->metric_value);
    ui_controller_rotate(&fixture.ui, 1, 0, 3600);
    HOST_TEST_ASSERT_STREQ("0.3", ui_controller_view_data(&fixture.ui)->metric_value);
    HOST_TEST_ASSERT_EQ_INT(3, fixture.ui.edit_draft.steps[0].reference_dose_tenths);
    ui_controller_rotate(&fixture.ui, 1997, 0, 3900);
    HOST_TEST_ASSERT_STREQ("200.0", ui_controller_view_data(&fixture.ui)->metric_value);
    HOST_TEST_ASSERT_EQ_INT(2000, fixture.ui.edit_draft.steps[0].reference_dose_tenths);
    ui_controller_short_press(&fixture.ui, 4000);
    ui_controller_swipe_metric(&fixture.ui, 1);
    HOST_TEST_ASSERT_EQ_INT(4, ui_controller_view_data(&fixture.ui)->metric_index);
    ui_controller_swipe_metric(&fixture.ui, 1);
    HOST_TEST_ASSERT_EQ_INT(0, ui_controller_view_data(&fixture.ui)->metric_index);
}

static void grind_rotation_uses_one_to_ten_units_per_detent_with_acceleration(void)
{
    ui_fixture_t fixture;
    fixture_init(&fixture);
    fixture_open_numeric_edit(&fixture, 0);
    ui_controller_rotate(&fixture.ui, 1, 1000, 2300);
    HOST_TEST_ASSERT_STREQ("421", ui_controller_view_data(&fixture.ui)->metric_value);

    ui_controller_rotate(&fixture.ui, 1, 1150, 2320);
    HOST_TEST_ASSERT_STREQ("423", ui_controller_view_data(&fixture.ui)->metric_value);

    ui_controller_rotate(&fixture.ui, 1, 1230, 2340);
    HOST_TEST_ASSERT_STREQ("428", ui_controller_view_data(&fixture.ui)->metric_value);

    ui_controller_rotate(&fixture.ui, 1, 1260, 2360);
    HOST_TEST_ASSERT_STREQ("438", ui_controller_view_data(&fixture.ui)->metric_value);
}

static void motor_rotation_uses_ten_units_per_detent_at_five_times_speed(void)
{
    ui_fixture_t fixture;
    fixture_init(&fixture);
    fixture_open_numeric_edit(&fixture, 1);
    ui_controller_rotate(&fixture.ui, 1, 1000, 2300);

    ui_controller_rotate(&fixture.ui, 1, 1080, 2320);

    HOST_TEST_ASSERT_STREQ("320", ui_controller_view_data(&fixture.ui)->metric_value);
}

static void feed_rotation_uses_one_unit_per_detent_at_ten_times_speed(void)
{
    ui_fixture_t fixture;
    fixture_init(&fixture);
    fixture_open_numeric_edit(&fixture, 2);
    ui_controller_rotate(&fixture.ui, 1, 1000, 2300);

    ui_controller_rotate(&fixture.ui, 1, 1040, 2320);

    HOST_TEST_ASSERT_STREQ("19", ui_controller_view_data(&fixture.ui)->metric_value);
}

static void reference_dose_rotation_uses_point_one_gram_detents_at_ten_times_speed(void)
{
    ui_fixture_t fixture;
    fixture_init(&fixture);
    fixture_open_numeric_edit(&fixture, 3);
    ui_controller_rotate(&fixture.ui, 1, 1000, 2300);

    ui_controller_rotate(&fixture.ui, 1, 1040, 2320);

    HOST_TEST_ASSERT_STREQ("7.1", ui_controller_view_data(&fixture.ui)->metric_value);
}

static void accumulated_rotation_delta_is_not_amplified_again(void)
{
    ui_fixture_t fixture;
    fixture_init(&fixture);
    fixture_open_numeric_edit(&fixture, 0);
    ui_controller_rotate(&fixture.ui, 1, 1000, 2300);
    ui_controller_rotate(&fixture.ui, 1, 1040, 2320);

    ui_controller_rotate(&fixture.ui, 3, 1080, 2340);

    HOST_TEST_ASSERT_STREQ("434", ui_controller_view_data(&fixture.ui)->metric_value);
}

static void exiting_and_reentering_numeric_input_restores_single_speed(void)
{
    ui_fixture_t fixture;
    fixture_init(&fixture);
    fixture_open_numeric_edit(&fixture, 0);
    ui_controller_rotate(&fixture.ui, 1, 1000, 2300);
    ui_controller_rotate(&fixture.ui, 1, 1040, 2320);
    ui_controller_short_press(&fixture.ui, 2400);
    ui_controller_short_press(&fixture.ui, 2500);

    ui_controller_rotate(&fixture.ui, 1, 1080, 2600);

    HOST_TEST_ASSERT_STREQ("432", ui_controller_view_data(&fixture.ui)->metric_value);
}

static void switching_metric_fields_restores_single_speed(void)
{
    ui_fixture_t fixture;
    fixture_init(&fixture);
    fixture_open_numeric_edit(&fixture, 0);
    ui_controller_rotate(&fixture.ui, 1, 1000, 2300);
    ui_controller_rotate(&fixture.ui, 1, 1040, 2320);
    ui_controller_short_press(&fixture.ui, 2400);
    ui_controller_swipe_metric(&fixture.ui, 1);
    ui_controller_short_press(&fixture.ui, 2500);

    ui_controller_rotate(&fixture.ui, 1, 1080, 2600);

    HOST_TEST_ASSERT_STREQ("270", ui_controller_view_data(&fixture.ui)->metric_value);
}

static void clamping_at_a_metric_boundary_resets_acceleration_history(void)
{
    ui_fixture_t fixture;
    fixture_init(&fixture);
    fixture_open_numeric_edit(&fixture, 0);
    fixture.ui.edit_draft.steps[0].grind_setting = 1490;
    ui_controller_rotate(&fixture.ui, 1, 1000, 2300);

    ui_controller_rotate(&fixture.ui, 1, 1040, 2320);

    HOST_TEST_ASSERT_STREQ("1500", ui_controller_view_data(&fixture.ui)->metric_value);
    HOST_TEST_ASSERT_TRUE(!fixture.ui.rotation_acceleration.has_previous);
}

static void clamping_at_the_lower_boundary_resets_acceleration_history(void)
{
    ui_fixture_t fixture;
    fixture_init(&fixture);
    fixture_open_numeric_edit(&fixture, 2);
    ui_controller_rotate(&fixture.ui, -1, 1000, 2300);

    ui_controller_rotate(&fixture.ui, -1, 1040, 2320);

    HOST_TEST_ASSERT_STREQ("0", ui_controller_view_data(&fixture.ui)->metric_value);
    HOST_TEST_ASSERT_TRUE(!fixture.ui.rotation_acceleration.has_previous);
}

static void fast_home_rotation_still_moves_one_recipe_per_detent(void)
{
    ui_fixture_t fixture;
    fixture_init(&fixture);
    ui_controller_rotate(&fixture.ui, 1, 1000, 100);

    ui_controller_rotate(&fixture.ui, 1, 1040, 120);

    HOST_TEST_ASSERT_STREQ("手冲 · 中细",
                            ui_controller_view_data(&fixture.ui)->recipe_name);
}

static void fast_step_navigation_still_moves_one_step_per_detent(void)
{
    ui_fixture_t fixture;
    fixture_init(&fixture);
    ui_controller_press_down(&fixture.ui, 100);
    fixture_tick(&fixture, 2100);
    ui_controller_press_up(&fixture.ui, 2101);
    ui_controller_rotate(&fixture.ui, 1, 1000, 2200);

    ui_controller_rotate(&fixture.ui, 1, 1040, 2220);

    HOST_TEST_ASSERT_EQ_INT(2, ui_controller_view_data(&fixture.ui)->step_index);
}

static void fast_settings_navigation_still_moves_one_item_per_detent(void)
{
    ui_fixture_t fixture;
    fixture_init(&fixture);
    ui_controller_rotate(&fixture.ui, -1, 1000, 100);
    ui_controller_short_press(&fixture.ui, 200);
    ui_controller_rotate(&fixture.ui, 1, 1100, 300);

    ui_controller_rotate(&fixture.ui, 1, 1140, 320);

    HOST_TEST_ASSERT_EQ_INT(2, ui_controller_view_data(&fixture.ui)->settings_index);
}

static void step_add_requires_confirmation_before_copying_the_current_step(void)
{
    ui_fixture_t fixture;

    fixture_init(&fixture);
    ui_controller_press_down(&fixture.ui, 100);
    fixture_tick(&fixture, 2100);
    ui_controller_press_up(&fixture.ui, 2101);
    ui_controller_swipe_metric(&fixture.ui, -1);

    ui_controller_add_step(&fixture.ui);
    const ui_view_data_t *view = ui_controller_view_data(&fixture.ui);
    HOST_TEST_ASSERT_TRUE(view->add_confirmation);
    HOST_TEST_ASSERT_EQ_INT(3, view->step_count);
    HOST_TEST_ASSERT_STREQ("三明治", view->title);
    HOST_TEST_ASSERT_STREQ("添加", view->caption);
    HOST_TEST_ASSERT_STREQ("确认", view->action);
    HOST_TEST_ASSERT_STREQ("", view->secondary_action);
    HOST_TEST_ASSERT_TRUE(!view->secondary_action_enabled);
    HOST_TEST_ASSERT_STREQ("上下滑动返回", view->hint);

    ui_controller_short_press(&fixture.ui, 2200);
    view = ui_controller_view_data(&fixture.ui);
    HOST_TEST_ASSERT_TRUE(!view->add_confirmation);
    HOST_TEST_ASSERT_EQ_INT(4, view->step_count);
    HOST_TEST_ASSERT_EQ_INT(3, view->step_index);
    HOST_TEST_ASSERT_STREQ("420", view->grind_value);
}

static void add_confirmation_cancel_preserves_the_current_draft(void)
{
    ui_fixture_t fixture;

    fixture_init(&fixture);
    ui_controller_press_down(&fixture.ui, 100);
    fixture_tick(&fixture, 2100);
    ui_controller_press_up(&fixture.ui, 2101);
    ui_controller_swipe_metric(&fixture.ui, -1);
    ui_controller_add_step(&fixture.ui);

    ui_controller_cancel_delete(&fixture.ui);

    const ui_view_data_t *view = ui_controller_view_data(&fixture.ui);
    HOST_TEST_ASSERT_TRUE(!view->add_confirmation);
    HOST_TEST_ASSERT_EQ_INT(3, view->step_count);
    HOST_TEST_ASSERT_EQ_INT(0, view->step_index);
}

static void add_confirmation_long_press_cancels_without_saving_the_recipe(void)
{
    ui_fixture_t fixture;

    fixture_init(&fixture);
    ui_controller_press_down(&fixture.ui, 100);
    fixture_tick(&fixture, 2100);
    ui_controller_press_up(&fixture.ui, 2101);
    ui_controller_swipe_metric(&fixture.ui, -1);
    ui_controller_add_step(&fixture.ui);
    ui_controller_press_down(&fixture.ui, 2200);
    fixture_tick(&fixture, 4199);
    HOST_TEST_ASSERT_TRUE(ui_controller_view_data(&fixture.ui)->add_confirmation);

    fixture_tick(&fixture, 4200);
    ui_controller_press_up(&fixture.ui, 4201);

    const ui_view_data_t *view = ui_controller_view_data(&fixture.ui);
    HOST_TEST_ASSERT_TRUE(!view->add_confirmation);
    HOST_TEST_ASSERT_EQ_INT(UI_SCREEN_EDIT, view->screen);
    HOST_TEST_ASSERT_EQ_INT(3, view->step_count);
    HOST_TEST_ASSERT_EQ_INT(3,
                            recipe_store_persistent_at(&fixture.store, 0)->step_count);
}

static void step_confirmation_locks_rotation_and_horizontal_navigation(void)
{
    ui_fixture_t fixture;

    fixture_init(&fixture);
    ui_controller_press_down(&fixture.ui, 100);
    fixture_tick(&fixture, 2100);
    ui_controller_press_up(&fixture.ui, 2101);
    ui_controller_swipe_metric(&fixture.ui, -1);
    ui_controller_add_step(&fixture.ui);

    ui_controller_rotate(&fixture.ui, 1, 0, 2150);
    ui_controller_swipe_metric(&fixture.ui, 1);
    const ui_view_data_t *view = ui_controller_view_data(&fixture.ui);
    HOST_TEST_ASSERT_EQ_INT(4, view->metric_index);
    HOST_TEST_ASSERT_EQ_INT(0, view->step_index);
    HOST_TEST_ASSERT_TRUE(view->add_confirmation);
    HOST_TEST_ASSERT_TRUE(!view->delete_confirmation);
    HOST_TEST_ASSERT_EQ_INT(3, view->step_count);
}

static void vertical_swipe_cancels_add_confirmation_without_changing_the_draft(void)
{
    ui_fixture_t fixture;

    fixture_init(&fixture);
    ui_controller_press_down(&fixture.ui, 100);
    fixture_tick(&fixture, 2100);
    ui_controller_press_up(&fixture.ui, 2101);
    ui_controller_swipe_metric(&fixture.ui, -1);
    ui_controller_add_step(&fixture.ui);
    ui_controller_add_step(&fixture.ui);
    const ui_view_data_t *view = ui_controller_view_data(&fixture.ui);
    HOST_TEST_ASSERT_TRUE(!view->add_confirmation);
    HOST_TEST_ASSERT_EQ_INT(4, view->metric_index);
    HOST_TEST_ASSERT_EQ_INT(3, view->step_count);
    HOST_TEST_ASSERT_EQ_INT(0, view->step_index);

    ui_controller_add_step(&fixture.ui);
    ui_controller_delete_step(&fixture.ui);
    view = ui_controller_view_data(&fixture.ui);
    HOST_TEST_ASSERT_TRUE(!view->add_confirmation);
    HOST_TEST_ASSERT_TRUE(!view->delete_confirmation);
    HOST_TEST_ASSERT_EQ_INT(3, view->step_count);
    HOST_TEST_ASSERT_EQ_INT(0, view->step_index);
}

static void vertical_swipe_cancels_delete_confirmation_without_changing_the_draft(void)
{
    ui_fixture_t fixture;

    fixture_init(&fixture);
    ui_controller_press_down(&fixture.ui, 100);
    fixture_tick(&fixture, 2100);
    ui_controller_press_up(&fixture.ui, 2101);
    ui_controller_swipe_metric(&fixture.ui, -1);
    ui_controller_delete_step(&fixture.ui);
    ui_controller_add_step(&fixture.ui);
    const ui_view_data_t *view = ui_controller_view_data(&fixture.ui);
    HOST_TEST_ASSERT_TRUE(!view->delete_confirmation);
    HOST_TEST_ASSERT_EQ_INT(4, view->metric_index);
    HOST_TEST_ASSERT_EQ_INT(3, view->step_count);
    HOST_TEST_ASSERT_EQ_INT(0, view->step_index);

    ui_controller_delete_step(&fixture.ui);
    ui_controller_delete_step(&fixture.ui);
    view = ui_controller_view_data(&fixture.ui);
    HOST_TEST_ASSERT_TRUE(!view->add_confirmation);
    HOST_TEST_ASSERT_TRUE(!view->delete_confirmation);
    HOST_TEST_ASSERT_EQ_INT(3, view->step_count);
    HOST_TEST_ASSERT_EQ_INT(0, view->step_index);
}

static void step_page_copies_adds_and_requires_confirmation_for_delete_within_one_to_five(void)
{
    ui_fixture_t fixture;
    const ui_view_data_t *view;

    fixture_init(&fixture);
    ui_controller_press_down(&fixture.ui, 100);
    fixture_tick(&fixture, 2100);
    ui_controller_press_up(&fixture.ui, 2101);
    ui_controller_swipe_metric(&fixture.ui, -1);
    view = ui_controller_view_data(&fixture.ui);
    HOST_TEST_ASSERT_EQ_INT(4, view->metric_index);
    HOST_TEST_ASSERT_STREQ("步骤", view->metric_label);
    HOST_TEST_ASSERT_STREQ("", view->metric_value);
    HOST_TEST_ASSERT_STREQ("上滑添加 · 下滑删除", view->caption);
    HOST_TEST_ASSERT_STREQ("", view->action);
    HOST_TEST_ASSERT_STREQ("", view->secondary_action);
    HOST_TEST_ASSERT_TRUE(!view->action_enabled);
    HOST_TEST_ASSERT_TRUE(!view->secondary_action_enabled);

    ui_controller_short_press(&fixture.ui, 2200);
    HOST_TEST_ASSERT_EQ_INT(3, ui_controller_view_data(&fixture.ui)->step_count);

    ui_controller_add_step(&fixture.ui);
    ui_controller_short_press(&fixture.ui, 2300);
    view = ui_controller_view_data(&fixture.ui);
    HOST_TEST_ASSERT_EQ_INT(4, view->step_count);
    HOST_TEST_ASSERT_EQ_INT(3, view->step_index);
    HOST_TEST_ASSERT_STREQ("细粉", view->step_label);
    HOST_TEST_ASSERT_STREQ("420", view->grind_value);
    ui_controller_add_step(&fixture.ui);
    ui_controller_short_press(&fixture.ui, 2400);
    HOST_TEST_ASSERT_EQ_INT(5, ui_controller_view_data(&fixture.ui)->step_count);
    HOST_TEST_ASSERT_TRUE(!ui_controller_view_data(&fixture.ui)->action_enabled);
    ui_controller_add_step(&fixture.ui);
    view = ui_controller_view_data(&fixture.ui);
    HOST_TEST_ASSERT_TRUE(!view->add_confirmation);
    HOST_TEST_ASSERT_STREQ("最多 5 步", view->caption);
    ui_controller_short_press(&fixture.ui, 2500);
    HOST_TEST_ASSERT_EQ_INT(5, ui_controller_view_data(&fixture.ui)->step_count);
    ui_controller_rotate(&fixture.ui, 1, 0, 2550);
    HOST_TEST_ASSERT_STREQ("上滑添加 · 下滑删除",
                           ui_controller_view_data(&fixture.ui)->caption);
    ui_controller_rotate(&fixture.ui, -1, 0, 2575);

    ui_controller_delete_step(&fixture.ui);
    view = ui_controller_view_data(&fixture.ui);
    HOST_TEST_ASSERT_TRUE(view->delete_confirmation);
    HOST_TEST_ASSERT_EQ_INT(5, view->step_count);
    HOST_TEST_ASSERT_STREQ("三明治", view->title);
    HOST_TEST_ASSERT_STREQ("删除", view->caption);
    HOST_TEST_ASSERT_STREQ("确认", view->action);
    HOST_TEST_ASSERT_STREQ("", view->secondary_action);
    HOST_TEST_ASSERT_TRUE(!view->secondary_action_enabled);
    HOST_TEST_ASSERT_STREQ("上下滑动返回", view->hint);
    ui_controller_cancel_delete(&fixture.ui);
    HOST_TEST_ASSERT_TRUE(!ui_controller_view_data(&fixture.ui)->delete_confirmation);
    HOST_TEST_ASSERT_EQ_INT(5, ui_controller_view_data(&fixture.ui)->step_count);

    ui_controller_delete_step(&fixture.ui);
    ui_controller_short_press(&fixture.ui, 2500);
    view = ui_controller_view_data(&fixture.ui);
    HOST_TEST_ASSERT_TRUE(!view->delete_confirmation);
    HOST_TEST_ASSERT_EQ_INT(4, view->step_count);
    HOST_TEST_ASSERT_EQ_INT(3, view->step_index);
    for (uint8_t i = 0;
         i < RECIPE_MAX_STEPS && ui_controller_view_data(&fixture.ui)->step_count > 1;
         ++i) {
        ui_controller_delete_step(&fixture.ui);
        ui_controller_short_press(&fixture.ui, 2600);
    }
    view = ui_controller_view_data(&fixture.ui);
    HOST_TEST_ASSERT_EQ_INT(1, view->step_count);
    HOST_TEST_ASSERT_TRUE(!view->secondary_action_enabled);
    ui_controller_delete_step(&fixture.ui);
    HOST_TEST_ASSERT_TRUE(!ui_controller_view_data(&fixture.ui)->delete_confirmation);
    HOST_TEST_ASSERT_STREQ("至少保留 1 步",
                           ui_controller_view_data(&fixture.ui)->caption);
    HOST_TEST_ASSERT_EQ_INT(3,
                            recipe_store_persistent_at(&fixture.store, 0)->step_count);
}

static void edit_long_press_saves_the_persistent_draft_once_without_writing_the_grinder(void)
{
    ui_fixture_t fixture;

    fixture_init(&fixture);
    ui_controller_press_down(&fixture.ui, 100);
    fixture_tick(&fixture, 2100);
    ui_controller_press_up(&fixture.ui, 2101);
    ui_controller_short_press(&fixture.ui, 2200);
    ui_controller_rotate(&fixture.ui, 1, 0, 2300);
    ui_controller_short_press(&fixture.ui, 2400);
    ui_controller_press_down(&fixture.ui, 3000);
    fixture_tick(&fixture, 4999);
    HOST_TEST_ASSERT_EQ_INT(420,
                            recipe_store_persistent_at(&fixture.store, 0)->steps[0].grind_setting);
    fixture_tick(&fixture, 5000);
    ui_controller_press_up(&fixture.ui, 5001);

    HOST_TEST_ASSERT_EQ_INT(UI_SCREEN_HOME,
                            ui_controller_view_data(&fixture.ui)->screen);
    HOST_TEST_ASSERT_EQ_INT(421,
                            recipe_store_persistent_at(&fixture.store, 0)->steps[0].grind_setting);
    HOST_TEST_ASSERT_STREQ("421", ui_controller_view_data(&fixture.ui)->grind_value);
    HOST_TEST_ASSERT_EQ_INT(ACTIONS_PHASE_NEEDS_SYNC,
                            actions_status(&fixture.actions).phase);
    HOST_TEST_ASSERT_EQ_INT(0, fixture.demo.fake.set_params_calls);
    HOST_TEST_ASSERT_EQ_INT(0, fixture.demo.fake.start_calls);
}

static void reference_dose_edit_saves_and_reloads_integer_tenths(void)
{
    ui_fixture_t fixture;
    recipe_store_t restored;

    fixture_init(&fixture);
    ui_controller_press_down(&fixture.ui, 100);
    fixture_tick(&fixture, 2100);
    ui_controller_press_up(&fixture.ui, 2101);
    ui_controller_swipe_metric(&fixture.ui, 3);
    ui_controller_short_press(&fixture.ui, 2200);
    ui_controller_rotate(&fixture.ui, 1, 0, 2300);
    HOST_TEST_ASSERT_EQ_INT(61, fixture.ui.edit_draft.steps[0].reference_dose_tenths);
    ui_controller_short_press(&fixture.ui, 2400);
    ui_controller_press_down(&fixture.ui, 3000);
    fixture_tick(&fixture, 5000);
    ui_controller_press_up(&fixture.ui, 5001);

    HOST_TEST_ASSERT_EQ_INT(61,
        recipe_store_persistent_at(&fixture.store, 0)->steps[0].reference_dose_tenths);
    const recipe_storage_t storage = {
        .context = &fixture.memory,
        .read = memory_read,
        .write = memory_write,
    };
    HOST_TEST_ASSERT_EQ_INT(RECIPE_STORE_OK,
                            recipe_store_init(&restored, &storage, &crystal_limits));
    HOST_TEST_ASSERT_EQ_INT(61,
        recipe_store_persistent_at(&restored, 0)->steps[0].reference_dose_tenths);
}

static void successful_edit_save_resets_acceleration_history(void)
{
    ui_fixture_t fixture;
    fixture_init(&fixture);
    fixture_open_numeric_edit(&fixture, 0);
    ui_controller_rotate(&fixture.ui, 1, 1000, 2300);
    ui_controller_rotate(&fixture.ui, 1, 1040, 2320);

    ui_controller_press_down(&fixture.ui, 3000);
    fixture_tick(&fixture, 5000);
    ui_controller_press_up(&fixture.ui, 5001);

    HOST_TEST_ASSERT_EQ_INT(UI_SCREEN_HOME,
                            ui_controller_view_data(&fixture.ui)->screen);
    HOST_TEST_ASSERT_TRUE(!fixture.ui.rotation_acceleration.has_previous);
}

static void failed_edit_save_resets_acceleration_without_losing_the_draft(void)
{
    ui_fixture_t fixture;
    fixture_init(&fixture);
    fixture_open_numeric_edit(&fixture, 0);
    ui_controller_rotate(&fixture.ui, 1, 1000, 2300);
    ui_controller_rotate(&fixture.ui, 1, 1040, 2320);
    fixture.memory.fail_writes = true;

    ui_controller_press_down(&fixture.ui, 3000);
    fixture_tick(&fixture, 5000);
    ui_controller_press_up(&fixture.ui, 5001);

    HOST_TEST_ASSERT_TRUE(ui_controller_view_data(&fixture.ui)->save_failed);
    HOST_TEST_ASSERT_STREQ("431", ui_controller_view_data(&fixture.ui)->metric_value);
    HOST_TEST_ASSERT_TRUE(!fixture.ui.rotation_acceleration.has_previous);
}

static void free_recipe_save_updates_only_free_and_storage_failure_keeps_the_draft_open(void)
{
    ui_fixture_t fixture;

    fixture_init(&fixture);
    ui_controller_rotate(&fixture.ui, -1, 0, 100);
    ui_controller_rotate(&fixture.ui, -1, 0, 200);
    ui_controller_press_down(&fixture.ui, 300);
    fixture_tick(&fixture, 2300);
    ui_controller_press_up(&fixture.ui, 2301);
    ui_controller_short_press(&fixture.ui, 2400);
    ui_controller_rotate(&fixture.ui, 1, 0, 2500);
    ui_controller_short_press(&fixture.ui, 2600);
    ui_controller_press_down(&fixture.ui, 3000);
    fixture_tick(&fixture, 5000);
    ui_controller_press_up(&fixture.ui, 5001);
    HOST_TEST_ASSERT_EQ_INT(751, recipe_store_free(&fixture.store)->steps[0].grind_setting);
    HOST_TEST_ASSERT_EQ_INT(420,
                            recipe_store_persistent_at(&fixture.store, 0)->steps[0].grind_setting);
    HOST_TEST_ASSERT_TRUE(ui_controller_view_data(&fixture.ui)->free_recipe);
    HOST_TEST_ASSERT_EQ_INT(UI_SCREEN_HOME,
                            ui_controller_view_data(&fixture.ui)->screen);
    HOST_TEST_ASSERT_EQ_INT(0, fixture.demo.fake.set_params_calls);

    fixture_init(&fixture);
    ui_controller_press_down(&fixture.ui, 100);
    fixture_tick(&fixture, 2100);
    ui_controller_press_up(&fixture.ui, 2101);
    ui_controller_short_press(&fixture.ui, 2200);
    ui_controller_rotate(&fixture.ui, 1, 0, 2300);
    ui_controller_short_press(&fixture.ui, 2400);
    fixture.memory.fail_writes = true;
    ui_controller_press_down(&fixture.ui, 3000);
    fixture_tick(&fixture, 5000);
    ui_controller_press_up(&fixture.ui, 5001);
    const ui_view_data_t *view = ui_controller_view_data(&fixture.ui);
    HOST_TEST_ASSERT_EQ_INT(UI_SCREEN_EDIT, view->screen);
    HOST_TEST_ASSERT_TRUE(view->save_failed);
    HOST_TEST_ASSERT_STREQ("存储失败", view->caption);
    HOST_TEST_ASSERT_STREQ("421", view->metric_value);
    HOST_TEST_ASSERT_EQ_INT(420,
                            recipe_store_persistent_at(&fixture.store, 0)->steps[0].grind_setting);
    HOST_TEST_ASSERT_EQ_INT(0, fixture.demo.fake.set_params_calls);

    fixture.memory.fail_writes = false;
    ui_controller_press_down(&fixture.ui, 5100);
    fixture_tick(&fixture, 7100);
    ui_controller_press_up(&fixture.ui, 7101);
    HOST_TEST_ASSERT_EQ_INT(UI_SCREEN_HOME,
                            ui_controller_view_data(&fixture.ui)->screen);
    HOST_TEST_ASSERT_EQ_INT(421,
                            recipe_store_persistent_at(&fixture.store, 0)->steps[0].grind_setting);
}

static void settings_has_six_cyclic_items_and_long_press_returns_hierarchy(void)
{
    static const char *const expected_items[] = {
        "WiFi 配网", "磨豆机绑定 / 解绑", "设备信息", "安全提示", "OTA 更新", "语言",
    };
    ui_fixture_t fixture;
    const ui_view_data_t *view;

    fixture_init(&fixture);
    ui_controller_rotate(&fixture.ui, -1, 0, 100);
    ui_controller_short_press(&fixture.ui, 200);
    view = ui_controller_view_data(&fixture.ui);
    HOST_TEST_ASSERT_EQ_INT(UI_SCREEN_SETTINGS, view->screen);
    HOST_TEST_ASSERT_STREQ("设置", view->title);
    HOST_TEST_ASSERT_EQ_INT(6, view->settings_count);
    HOST_TEST_ASSERT_EQ_INT(0, view->settings_index);
    HOST_TEST_ASSERT_STREQ("1/6", view->step_position);
    for (uint8_t i = 0; i < 6; ++i) {
        HOST_TEST_ASSERT_STREQ(expected_items[i], view->settings_items[i]);
    }
    HOST_TEST_ASSERT_STREQ("短按进入", view->action);
    HOST_TEST_ASSERT_STREQ("旋转选择 · 长按返回", view->hint);
    HOST_TEST_ASSERT_TRUE(view->action_enabled);

    ui_controller_rotate(&fixture.ui, -1, 0, 300);
    HOST_TEST_ASSERT_EQ_INT(5, ui_controller_view_data(&fixture.ui)->settings_index);
    HOST_TEST_ASSERT_STREQ("6/6", ui_controller_view_data(&fixture.ui)->step_position);
    ui_controller_rotate(&fixture.ui, 1, 0, 400);
    HOST_TEST_ASSERT_EQ_INT(0, ui_controller_view_data(&fixture.ui)->settings_index);
    ui_controller_short_press(&fixture.ui, 500);
    HOST_TEST_ASSERT_EQ_INT(UI_SCREEN_WIFI,
                            ui_controller_view_data(&fixture.ui)->screen);
    HOST_TEST_ASSERT_STREQ("长按返回设置",
                           ui_controller_view_data(&fixture.ui)->hint);

    ui_controller_press_down(&fixture.ui, 600);
    fixture_tick(&fixture, 2600);
    ui_controller_press_up(&fixture.ui, 2601);
    HOST_TEST_ASSERT_EQ_INT(UI_SCREEN_SETTINGS,
                            ui_controller_view_data(&fixture.ui)->screen);
    ui_controller_press_down(&fixture.ui, 2700);
    fixture_tick(&fixture, 4700);
    ui_controller_press_up(&fixture.ui, 4701);
    view = ui_controller_view_data(&fixture.ui);
    HOST_TEST_ASSERT_EQ_INT(UI_SCREEN_HOME, view->screen);
    HOST_TEST_ASSERT_TRUE(!view->home_settings_entry);
    HOST_TEST_ASSERT_STREQ("三明治", view->recipe_name);
    HOST_TEST_ASSERT_EQ_INT(ACTIONS_PHASE_COMPARING,
                            actions_status(&fixture.actions).phase);
}

static void language_page_opens_with_the_persisted_language_pending(void)
{
    ui_fixture_t fixture;

    fixture_init(&fixture);
    HOST_TEST_ASSERT_EQ_INT(SETTINGS_STORE_OK,
                            settings_store_set_language(&fixture.settings,
                                                        I18N_LANGUAGE_EN));
    ui_controller_rotate(&fixture.ui, -1, 0, 100);
    ui_controller_short_press(&fixture.ui, 200);
    ui_controller_rotate(&fixture.ui, -1, 0, 300);
    ui_controller_short_press(&fixture.ui, 400);

    const ui_view_data_t *view = ui_controller_view_data(&fixture.ui);
    HOST_TEST_ASSERT_EQ_INT(UI_SCREEN_LANGUAGE, view->screen);
    HOST_TEST_ASSERT_EQ_INT(I18N_LANGUAGE_EN, view->language_index);
    HOST_TEST_ASSERT_EQ_INT(I18N_LANGUAGE_EN,
                            settings_store_language(&fixture.settings));
}

static void language_rotation_changes_only_the_pending_selection(void)
{
    ui_fixture_t fixture;

    fixture_init(&fixture);
    ui_controller_rotate(&fixture.ui, -1, 0, 100);
    ui_controller_short_press(&fixture.ui, 200);
    ui_controller_rotate(&fixture.ui, -1, 0, 300);
    ui_controller_short_press(&fixture.ui, 400);
    ui_controller_rotate(&fixture.ui, 1, 0, 500);

    const ui_view_data_t *view = ui_controller_view_data(&fixture.ui);
    HOST_TEST_ASSERT_EQ_INT(I18N_LANGUAGE_EN, view->language_index);
    HOST_TEST_ASSERT_EQ_INT(I18N_LANGUAGE_ZH, fixture.i18n.language);
    HOST_TEST_ASSERT_EQ_INT(I18N_LANGUAGE_ZH,
                            settings_store_language(&fixture.settings));
    HOST_TEST_ASSERT_TRUE(memory_find(&fixture.memory, "settings.lang") == NULL);
}

static void confirming_language_persists_once_and_immediately_rebuilds_english_view_data(void)
{
    ui_fixture_t fixture;

    fixture_init(&fixture);
    ui_controller_rotate(&fixture.ui, -1, 0, 100);
    ui_controller_short_press(&fixture.ui, 200);
    ui_controller_rotate(&fixture.ui, -1, 0, 300);
    ui_controller_short_press(&fixture.ui, 400);
    ui_controller_rotate(&fixture.ui, 1, 0, 500);
    HOST_TEST_ASSERT_EQ_INT(0, fixture.memory.settings_write_count);

    ui_controller_short_press(&fixture.ui, 600);

    const ui_view_data_t *view = ui_controller_view_data(&fixture.ui);
    HOST_TEST_ASSERT_EQ_INT(UI_SCREEN_LANGUAGE, view->screen);
    HOST_TEST_ASSERT_EQ_INT(I18N_LANGUAGE_EN, fixture.i18n.language);
    HOST_TEST_ASSERT_EQ_INT(I18N_LANGUAGE_EN,
                            settings_store_language(&fixture.settings));
    HOST_TEST_ASSERT_EQ_INT(1, fixture.memory.settings_write_count);
    HOST_TEST_ASSERT_EQ_INT(I18N_LANGUAGE_EN, view->language_index);
    HOST_TEST_ASSERT_STREQ("Rotate to select · short press to confirm · long press to return",
                           view->hint);
}

static void failed_language_write_keeps_current_language_and_reports_storage_error(void)
{
    ui_fixture_t fixture;

    fixture_init(&fixture);
    ui_controller_rotate(&fixture.ui, -1, 0, 100);
    ui_controller_short_press(&fixture.ui, 200);
    ui_controller_rotate(&fixture.ui, -1, 0, 300);
    ui_controller_short_press(&fixture.ui, 400);
    ui_controller_rotate(&fixture.ui, 1, 0, 500);
    fixture.memory.fail_writes = true;
    ui_controller_short_press(&fixture.ui, 600);

    const ui_view_data_t *view = ui_controller_view_data(&fixture.ui);
    HOST_TEST_ASSERT_EQ_INT(UI_SCREEN_LANGUAGE, view->screen);
    HOST_TEST_ASSERT_EQ_INT(I18N_LANGUAGE_EN, view->language_index);
    HOST_TEST_ASSERT_EQ_INT(I18N_LANGUAGE_ZH, fixture.i18n.language);
    HOST_TEST_ASSERT_EQ_INT(I18N_LANGUAGE_ZH,
                            settings_store_language(&fixture.settings));
    HOST_TEST_ASSERT_EQ_INT(1, fixture.memory.settings_write_count);
    HOST_TEST_ASSERT_TRUE(view->save_failed);
    HOST_TEST_ASSERT_STREQ("存储失败", view->caption);
}

static void language_page_exposes_localized_options_and_actions(void)
{
    ui_fixture_t fixture;

    fixture_init(&fixture);
    ui_controller_rotate(&fixture.ui, -1, 0, 100);
    ui_controller_short_press(&fixture.ui, 200);
    ui_controller_rotate(&fixture.ui, -1, 0, 300);
    ui_controller_short_press(&fixture.ui, 400);

    const ui_view_data_t *view = ui_controller_view_data(&fixture.ui);
    HOST_TEST_ASSERT_EQ_INT(UI_TONE_GRAY, view->tone);
    HOST_TEST_ASSERT_STREQ("语言", view->title);
    HOST_TEST_ASSERT_EQ_INT(2, view->language_count);
    HOST_TEST_ASSERT_EQ_INT(I18N_LANGUAGE_ZH, view->language_index);
    HOST_TEST_ASSERT_STREQ("简体中文", view->language_options[0]);
    HOST_TEST_ASSERT_STREQ("English", view->language_options[1]);
    HOST_TEST_ASSERT_STREQ("确认", view->action);
    HOST_TEST_ASSERT_STREQ("旋转选择 · 短按确认 · 长按返回", view->hint);
    HOST_TEST_ASSERT_TRUE(view->action_enabled);
}

static void long_press_discards_an_unconfirmed_language_selection(void)
{
    ui_fixture_t fixture;

    fixture_init(&fixture);
    ui_controller_rotate(&fixture.ui, -1, 0, 100);
    ui_controller_short_press(&fixture.ui, 200);
    ui_controller_rotate(&fixture.ui, -1, 0, 300);
    ui_controller_short_press(&fixture.ui, 400);
    ui_controller_rotate(&fixture.ui, 1, 0, 500);
    ui_controller_press_down(&fixture.ui, 600);
    fixture_tick(&fixture, 2600);
    ui_controller_press_up(&fixture.ui, 2601);

    const ui_view_data_t *view = ui_controller_view_data(&fixture.ui);
    HOST_TEST_ASSERT_EQ_INT(UI_SCREEN_SETTINGS, view->screen);
    HOST_TEST_ASSERT_EQ_INT(I18N_LANGUAGE_ZH, fixture.i18n.language);
    HOST_TEST_ASSERT_EQ_INT(I18N_LANGUAGE_ZH,
                            settings_store_language(&fixture.settings));
    HOST_TEST_ASSERT_EQ_INT(0, fixture.memory.settings_write_count);
    HOST_TEST_ASSERT_STREQ("设置", view->title);
}

static void unconfigured_wifi_page_offers_local_provisioning_without_demo_credentials(void)
{
    ui_fixture_t fixture;

    fixture_init(&fixture);
    ui_controller_rotate(&fixture.ui, -1, 0, 100);
    ui_controller_short_press(&fixture.ui, 200);
    ui_controller_short_press(&fixture.ui, 300);

    const ui_view_data_t *view = ui_controller_view_data(&fixture.ui);
    HOST_TEST_ASSERT_EQ_INT(UI_SCREEN_WIFI, view->screen);
    HOST_TEST_ASSERT_EQ_INT(UI_TONE_GRAY, view->tone);
    HOST_TEST_ASSERT_STREQ("WiFi 配网", view->title);
    HOST_TEST_ASSERT_STREQ("尚未配网", view->subtitle);
    HOST_TEST_ASSERT_EQ_INT(0, view->detail_count);
    HOST_TEST_ASSERT_STREQ("1. 短按开启热点\n2. 连接 BOCHOY-GW 热点\n"
                           "3. 打开 http://192.168.8.1", view->caption);
    HOST_TEST_ASSERT_EQ_INT('\0', view->status[0]);
    HOST_TEST_ASSERT_STREQ("短按开始配网", view->action);
    HOST_TEST_ASSERT_STREQ("长按返回设置", view->hint);
    HOST_TEST_ASSERT_TRUE(view->action_enabled);
    HOST_TEST_ASSERT_TRUE(!fixture.wifi.provisioning_active);
}

static void unconfigured_wifi_short_press_starts_a_local_provisioning_session(void)
{
    ui_fixture_t fixture;

    fixture_init(&fixture);
    ui_controller_rotate(&fixture.ui, -1, 0, 100);
    ui_controller_short_press(&fixture.ui, 200);
    ui_controller_short_press(&fixture.ui, 300);
    ui_controller_short_press(&fixture.ui, 400);

    HOST_TEST_ASSERT_TRUE(fixture.wifi.provisioning_active);
    HOST_TEST_ASSERT_STREQ("BOCHOY-GW-8F2C", fixture.wifi.ap_name);
    HOST_TEST_ASSERT_STREQ("01234567", fixture.wifi.ap_password);
    HOST_TEST_ASSERT_EQ_INT(400, fixture.wifi.provisioning_last_activity);
    HOST_TEST_ASSERT_TRUE(!wifi_credentials_store_has(&fixture.wifi.credentials));
}

static void physical_short_press_shows_softap_starting_before_credentials_are_ready(void)
{
    ui_fixture_t fixture;

    fixture_init(&fixture);
    ui_controller_rotate(&fixture.ui, -1, 0, 100);
    ui_controller_short_press(&fixture.ui, 200);
    ui_controller_short_press(&fixture.ui, 300);
    ui_controller_press_down(&fixture.ui, 400);
    ui_controller_press_up(&fixture.ui, 401);

    const ui_view_data_t *view = ui_controller_view_data(&fixture.ui);
    HOST_TEST_ASSERT_TRUE(fixture.wifi.provisioning_active);
    HOST_TEST_ASSERT_TRUE(!fixture.wifi.provisioning_ready);
    HOST_TEST_ASSERT_EQ_INT(UI_TONE_BLUE, view->tone);
    HOST_TEST_ASSERT_TRUE(view->spinner);
    HOST_TEST_ASSERT_STREQ("正在开启热点…", view->subtitle);
    HOST_TEST_ASSERT_EQ_INT(0, view->detail_count);
    HOST_TEST_ASSERT_EQ_INT('\0', view->status[0]);
    HOST_TEST_ASSERT_TRUE(!view->action_enabled);
    HOST_TEST_ASSERT_STREQ("长按取消配网并返回", view->hint);
}

static void softap_start_failure_is_visible_without_exposing_unusable_credentials(void)
{
    ui_fixture_t fixture;

    fixture_init(&fixture);
    ui_controller_rotate(&fixture.ui, -1, 0, 100);
    ui_controller_short_press(&fixture.ui, 200);
    ui_controller_short_press(&fixture.ui, 300);
    ui_controller_short_press(&fixture.ui, 400);
    HOST_TEST_ASSERT_EQ_INT(WIFI_MANAGER_OK,
                            wifi_manager_on_softap_start_failed(&fixture.wifi));
    fixture_tick(&fixture, 401);

    const ui_view_data_t *view = ui_controller_view_data(&fixture.ui);
    HOST_TEST_ASSERT_EQ_INT(UI_TONE_RED, view->tone);
    HOST_TEST_ASSERT_TRUE(!view->spinner);
    HOST_TEST_ASSERT_STREQ("热点开启失败，请长按返回", view->subtitle);
    HOST_TEST_ASSERT_EQ_INT(0, view->detail_count);
    HOST_TEST_ASSERT_EQ_INT('\0', view->status[0]);
    HOST_TEST_ASSERT_TRUE(!view->action_enabled);
    HOST_TEST_ASSERT_STREQ("长按返回设置", view->hint);
}

static void provisioning_wifi_page_exposes_session_credentials_and_fixed_setup_url(void)
{
    ui_fixture_t fixture;

    fixture_init(&fixture);
    ui_controller_rotate(&fixture.ui, -1, 0, 100);
    ui_controller_short_press(&fixture.ui, 200);
    ui_controller_short_press(&fixture.ui, 300);
    ui_controller_short_press(&fixture.ui, 400);
    HOST_TEST_ASSERT_EQ_INT(WIFI_MANAGER_OK,
                            wifi_manager_on_softap_started(&fixture.wifi));
    fixture_tick(&fixture, 401);

    const ui_view_data_t *view = ui_controller_view_data(&fixture.ui);
    HOST_TEST_ASSERT_EQ_INT(UI_SCREEN_WIFI, view->screen);
    HOST_TEST_ASSERT_EQ_INT(UI_TONE_BLUE, view->tone);
    HOST_TEST_ASSERT_STREQ("SoftAP 已开启", view->subtitle);
    HOST_TEST_ASSERT_EQ_INT(3, view->detail_count);
    HOST_TEST_ASSERT_STREQ("热点名称", view->detail_labels[0]);
    HOST_TEST_ASSERT_STREQ("BOCHOY-GW-8F2C", view->detail_values[0]);
    HOST_TEST_ASSERT_STREQ("热点密码", view->detail_labels[1]);
    HOST_TEST_ASSERT_STREQ("01234567", view->detail_values[1]);
    HOST_TEST_ASSERT_STREQ("手机连接后打开", view->detail_labels[2]);
    HOST_TEST_ASSERT_STREQ("http://192.168.8.1", view->detail_values[2]);
    HOST_TEST_ASSERT_STREQ("等待手机连接…", view->status);
    HOST_TEST_ASSERT_EQ_INT('\0', view->action[0]);
    HOST_TEST_ASSERT_TRUE(!view->action_enabled);
    HOST_TEST_ASSERT_STREQ("长按取消配网并返回", view->hint);
}

static void long_press_cancels_starting_ready_and_failed_provisioning(void)
{
    for (uint8_t state = 0; state < 3; ++state) {
        ui_fixture_t fixture;
        fixture_init(&fixture);
        ui_controller_rotate(&fixture.ui, -1, 0, 100);
        ui_controller_short_press(&fixture.ui, 200);
        ui_controller_short_press(&fixture.ui, 300);
        ui_controller_short_press(&fixture.ui, 400);
        if (state == 1) {
            HOST_TEST_ASSERT_EQ_INT(WIFI_MANAGER_OK,
                                    wifi_manager_on_softap_started(&fixture.wifi));
        } else if (state == 2) {
            HOST_TEST_ASSERT_EQ_INT(WIFI_MANAGER_OK,
                                    wifi_manager_on_softap_start_failed(&fixture.wifi));
        }
        ui_controller_press_down(&fixture.ui, 500);
        fixture_tick(&fixture, 2500);
        ui_controller_press_up(&fixture.ui, 2501);

        HOST_TEST_ASSERT_EQ_INT(UI_SCREEN_SETTINGS,
                                ui_controller_view_data(&fixture.ui)->screen);
        HOST_TEST_ASSERT_TRUE(!fixture.wifi.provisioning_active);
        HOST_TEST_ASSERT_TRUE(!fixture.wifi.provisioning_ready);
        HOST_TEST_ASSERT_TRUE(!fixture.wifi.provisioning_failed);
        HOST_TEST_ASSERT_EQ_INT('\0', fixture.wifi.ap_password[0]);
        HOST_TEST_ASSERT_TRUE(!wifi_credentials_store_has(&fixture.wifi.credentials));
    }
}

static void connected_wifi_page_shows_the_actual_station_ssid_and_ip(void)
{
    ui_fixture_t fixture;

    fixture_init(&fixture);
    const wifi_credentials_t credentials = {
        .ssid = "HomeWiFi",
        .password = "home-password",
    };
    HOST_TEST_ASSERT_EQ_INT(WIFI_CREDENTIALS_OK,
                            wifi_credentials_store_save(&fixture.wifi.credentials,
                                                        &credentials));
    wifi_manager_start(&fixture.wifi);
    HOST_TEST_ASSERT_EQ_INT(WIFI_MANAGER_OK,
                            wifi_manager_on_got_ip(&fixture.wifi,
                                                   "192.168.1.50"));
    ui_controller_rotate(&fixture.ui, -1, 0, 100);
    ui_controller_short_press(&fixture.ui, 200);
    ui_controller_short_press(&fixture.ui, 300);

    const ui_view_data_t *view = ui_controller_view_data(&fixture.ui);
    HOST_TEST_ASSERT_EQ_INT(UI_TONE_MINT, view->tone);
    HOST_TEST_ASSERT_STREQ("已连接", view->subtitle);
    HOST_TEST_ASSERT_EQ_INT(2, view->detail_count);
    HOST_TEST_ASSERT_STREQ("网络名称", view->detail_labels[0]);
    HOST_TEST_ASSERT_STREQ("HomeWiFi", view->detail_values[0]);
    HOST_TEST_ASSERT_STREQ("IP 地址", view->detail_labels[1]);
    HOST_TEST_ASSERT_STREQ("192.168.1.50", view->detail_values[1]);
    HOST_TEST_ASSERT_STREQ("网络已连接", view->status);
    HOST_TEST_ASSERT_STREQ("短按重新配网", view->action);
    HOST_TEST_ASSERT_TRUE(view->action_enabled);
}

static void wifi_page_refreshes_from_connecting_to_connected_without_input(void)
{
    ui_fixture_t fixture;

    fixture_init(&fixture);
    const wifi_credentials_t credentials = {
        .ssid = "HomeWiFi",
        .password = "home-password",
    };
    HOST_TEST_ASSERT_EQ_INT(WIFI_CREDENTIALS_OK,
                            wifi_credentials_store_save(&fixture.wifi.credentials,
                                                        &credentials));
    wifi_manager_start(&fixture.wifi);
    ui_controller_rotate(&fixture.ui, -1, 0, 100);
    ui_controller_short_press(&fixture.ui, 200);
    ui_controller_short_press(&fixture.ui, 300);

    const ui_view_data_t *view = ui_controller_view_data(&fixture.ui);
    HOST_TEST_ASSERT_EQ_INT(UI_TONE_BLUE, view->tone);
    HOST_TEST_ASSERT_TRUE(view->spinner);
    HOST_TEST_ASSERT_STREQ("正在连接…", view->subtitle);
    HOST_TEST_ASSERT_EQ_INT(1, view->detail_count);
    HOST_TEST_ASSERT_STREQ("网络名称", view->detail_labels[0]);
    HOST_TEST_ASSERT_STREQ("HomeWiFi", view->detail_values[0]);
    HOST_TEST_ASSERT_STREQ("正在连接网络…", view->status);

    HOST_TEST_ASSERT_EQ_INT(WIFI_MANAGER_OK,
                            wifi_manager_on_got_ip(&fixture.wifi,
                                                   "192.168.1.60"));
    fixture_tick(&fixture, 400);
    HOST_TEST_ASSERT_STREQ("网络已连接", view->status);
    HOST_TEST_ASSERT_EQ_INT(2, view->detail_count);
    HOST_TEST_ASSERT_STREQ("192.168.1.60", view->detail_values[1]);
    HOST_TEST_ASSERT_TRUE(!view->spinner);
}

static void failed_wifi_page_keeps_the_attempted_ssid_and_offers_reprovisioning(void)
{
    ui_fixture_t fixture;

    fixture_init(&fixture);
    const wifi_credentials_t credentials = {
        .ssid = "WrongNetwork",
        .password = "wrong-password",
    };
    HOST_TEST_ASSERT_EQ_INT(WIFI_CREDENTIALS_OK,
                            wifi_credentials_store_save(&fixture.wifi.credentials,
                                                        &credentials));
    wifi_manager_start(&fixture.wifi);
    HOST_TEST_ASSERT_EQ_INT(WIFI_MANAGER_OK,
                            wifi_manager_on_connection_failed(&fixture.wifi));
    ui_controller_rotate(&fixture.ui, -1, 0, 100);
    ui_controller_short_press(&fixture.ui, 200);
    ui_controller_short_press(&fixture.ui, 300);

    const ui_view_data_t *view = ui_controller_view_data(&fixture.ui);
    HOST_TEST_ASSERT_EQ_INT(UI_TONE_RED, view->tone);
    HOST_TEST_ASSERT_TRUE(!view->spinner);
    HOST_TEST_ASSERT_STREQ("网络连接失败", view->subtitle);
    HOST_TEST_ASSERT_EQ_INT(1, view->detail_count);
    HOST_TEST_ASSERT_STREQ("网络名称", view->detail_labels[0]);
    HOST_TEST_ASSERT_STREQ("WrongNetwork", view->detail_values[0]);
    HOST_TEST_ASSERT_STREQ("网络连接失败", view->status);
    HOST_TEST_ASSERT_STREQ("短按重新配网", view->action);
    HOST_TEST_ASSERT_TRUE(view->action_enabled);
}

static void failed_wifi_short_press_starts_provisioning_without_connected_confirmation(void)
{
    ui_fixture_t fixture;

    fixture_init(&fixture);
    const wifi_credentials_t credentials = {
        .ssid = "WrongNetwork",
        .password = "wrong-password",
    };
    HOST_TEST_ASSERT_EQ_INT(WIFI_CREDENTIALS_OK,
                            wifi_credentials_store_save(&fixture.wifi.credentials,
                                                        &credentials));
    wifi_manager_start(&fixture.wifi);
    HOST_TEST_ASSERT_EQ_INT(WIFI_MANAGER_OK,
                            wifi_manager_on_connection_failed(&fixture.wifi));
    ui_controller_rotate(&fixture.ui, -1, 0, 100);
    ui_controller_short_press(&fixture.ui, 200);
    ui_controller_short_press(&fixture.ui, 300);
    ui_controller_short_press(&fixture.ui, 400);

    HOST_TEST_ASSERT_TRUE(fixture.wifi.provisioning_active);
    HOST_TEST_ASSERT_STREQ("01234567", fixture.wifi.ap_password);
    HOST_TEST_ASSERT_EQ_INT(400, fixture.wifi.provisioning_last_activity);
}

static void connecting_wifi_short_press_starts_provisioning_without_connected_confirmation(void)
{
    ui_fixture_t fixture;

    fixture_init(&fixture);
    const wifi_credentials_t credentials = {
        .ssid = "HomeWiFi",
        .password = "home-password",
    };
    HOST_TEST_ASSERT_EQ_INT(WIFI_CREDENTIALS_OK,
                            wifi_credentials_store_save(&fixture.wifi.credentials,
                                                        &credentials));
    wifi_manager_start(&fixture.wifi);
    ui_controller_rotate(&fixture.ui, -1, 0, 100);
    ui_controller_short_press(&fixture.ui, 200);
    ui_controller_short_press(&fixture.ui, 300);
    ui_controller_short_press(&fixture.ui, 400);

    HOST_TEST_ASSERT_TRUE(fixture.wifi.provisioning_active);
    HOST_TEST_ASSERT_STREQ("01234567", fixture.wifi.ap_password);
    HOST_TEST_ASSERT_EQ_INT(400, fixture.wifi.provisioning_last_activity);
}

static void connected_reprovisioning_requires_a_second_confirming_short_press(void)
{
    ui_fixture_t fixture;

    fixture_init(&fixture);
    const wifi_credentials_t credentials = {
        .ssid = "HomeWiFi",
        .password = "home-password",
    };
    HOST_TEST_ASSERT_EQ_INT(WIFI_CREDENTIALS_OK,
                            wifi_credentials_store_save(&fixture.wifi.credentials,
                                                        &credentials));
    wifi_manager_start(&fixture.wifi);
    HOST_TEST_ASSERT_EQ_INT(WIFI_MANAGER_OK,
                            wifi_manager_on_got_ip(&fixture.wifi,
                                                   "192.168.1.50"));
    ui_controller_rotate(&fixture.ui, -1, 0, 100);
    ui_controller_short_press(&fixture.ui, 200);
    ui_controller_short_press(&fixture.ui, 300);
    ui_controller_short_press(&fixture.ui, 400);

    const ui_view_data_t *view = ui_controller_view_data(&fixture.ui);
    HOST_TEST_ASSERT_TRUE(!fixture.wifi.provisioning_active);
    HOST_TEST_ASSERT_EQ_INT(WIFI_STATE_CONNECTED, fixture.wifi.state);
    HOST_TEST_ASSERT_EQ_INT(UI_SCREEN_WIFI, view->screen);
    HOST_TEST_ASSERT_EQ_INT(UI_TONE_AMBER, view->tone);
    HOST_TEST_ASSERT_STREQ("重新配网？", view->status);
    HOST_TEST_ASSERT_STREQ("将断开当前网络", view->subtitle);
    HOST_TEST_ASSERT_EQ_INT(0, view->detail_count);
    HOST_TEST_ASSERT_STREQ("确认", view->action);
    HOST_TEST_ASSERT_STREQ("再次短按确认 · 长按取消", view->hint);

    ui_controller_short_press(&fixture.ui, 500);
    HOST_TEST_ASSERT_TRUE(fixture.wifi.provisioning_active);
    HOST_TEST_ASSERT_STREQ("01234567", fixture.wifi.ap_password);
    HOST_TEST_ASSERT_EQ_INT(500, fixture.wifi.provisioning_last_activity);
}

static void disconnect_during_reprovision_confirmation_cancels_the_pending_confirmation(void)
{
    ui_fixture_t fixture;

    fixture_init(&fixture);
    const wifi_credentials_t credentials = {
        .ssid = "HomeWiFi",
        .password = "home-password",
    };
    HOST_TEST_ASSERT_EQ_INT(WIFI_CREDENTIALS_OK,
                            wifi_credentials_store_save(&fixture.wifi.credentials,
                                                        &credentials));
    wifi_manager_start(&fixture.wifi);
    HOST_TEST_ASSERT_EQ_INT(WIFI_MANAGER_OK,
                            wifi_manager_on_got_ip(&fixture.wifi,
                                                   "192.168.1.50"));
    ui_controller_rotate(&fixture.ui, -1, 0, 100);
    ui_controller_short_press(&fixture.ui, 200);
    ui_controller_short_press(&fixture.ui, 300);
    ui_controller_short_press(&fixture.ui, 400);
    HOST_TEST_ASSERT_STREQ("重新配网？",
                           ui_controller_view_data(&fixture.ui)->status);

    HOST_TEST_ASSERT_EQ_INT(WIFI_MANAGER_OK,
                            wifi_manager_on_connection_failed(&fixture.wifi));
    fixture_tick(&fixture, 500);
    HOST_TEST_ASSERT_STREQ("网络连接失败",
                           ui_controller_view_data(&fixture.ui)->status);
    ui_controller_short_press(&fixture.ui, 600);
    HOST_TEST_ASSERT_TRUE(fixture.wifi.provisioning_active);
}

static void info_page_uses_real_identity_and_marks_ip_unavailable_without_network(void)
{
    ui_fixture_t fixture;

    fixture_init(&fixture);
    strcpy(fixture.wifi.ap_name, "BOCHOY-GW-A1B2");
    ui_controller_rotate(&fixture.ui, -1, 0, 100);
    ui_controller_short_press(&fixture.ui, 200);
    ui_controller_rotate(&fixture.ui, 2, 0, 300);
    ui_controller_short_press(&fixture.ui, 400);

    const ui_view_data_t *view = ui_controller_view_data(&fixture.ui);
    HOST_TEST_ASSERT_EQ_INT(UI_SCREEN_INFO, view->screen);
    HOST_TEST_ASSERT_EQ_INT(UI_TONE_GRAY, view->tone);
    HOST_TEST_ASSERT_STREQ("设备信息", view->title);
    HOST_TEST_ASSERT_STREQ("BOCHOY-GW-A1B2", view->subtitle);
    HOST_TEST_ASSERT_EQ_INT(3, view->detail_count);
    HOST_TEST_ASSERT_STREQ("IP 地址", view->detail_labels[0]);
    HOST_TEST_ASSERT_STREQ("未配置", view->detail_values[0]);
    HOST_TEST_ASSERT_STREQ("固件版本", view->detail_labels[1]);
    HOST_TEST_ASSERT_STREQ("v0.9", view->detail_values[1]);
    HOST_TEST_ASSERT_STREQ("主控", view->detail_labels[2]);
    HOST_TEST_ASSERT_STREQ("ESP32-S3", view->detail_values[2]);
    HOST_TEST_ASSERT_STREQ("短按返回", view->action);
    HOST_TEST_ASSERT_STREQ("长按返回设置", view->hint);
    HOST_TEST_ASSERT_TRUE(view->action_enabled);
}

static void info_page_shows_the_connected_network_ip(void)
{
    ui_fixture_t fixture;

    fixture_init(&fixture);
    const wifi_credentials_t credentials = {
        .ssid = "HomeWiFi",
        .password = "home-password",
    };
    HOST_TEST_ASSERT_EQ_INT(WIFI_CREDENTIALS_OK,
                            wifi_credentials_store_save(&fixture.wifi.credentials,
                                                        &credentials));
    wifi_manager_start(&fixture.wifi);
    HOST_TEST_ASSERT_EQ_INT(WIFI_MANAGER_OK,
                            wifi_manager_on_got_ip(&fixture.wifi,
                                                   "192.168.1.50"));
    ui_controller_rotate(&fixture.ui, -1, 0, 100);
    ui_controller_short_press(&fixture.ui, 200);
    ui_controller_rotate(&fixture.ui, 2, 0, 300);
    ui_controller_short_press(&fixture.ui, 400);

    HOST_TEST_ASSERT_STREQ("192.168.1.50",
                           ui_controller_view_data(&fixture.ui)->detail_values[0]);
}

static void info_short_press_returns_to_the_selected_settings_item(void)
{
    ui_fixture_t fixture;

    fixture_init(&fixture);
    ui_controller_rotate(&fixture.ui, -1, 0, 100);
    ui_controller_short_press(&fixture.ui, 200);
    ui_controller_rotate(&fixture.ui, 2, 0, 300);
    ui_controller_short_press(&fixture.ui, 400);
    ui_controller_short_press(&fixture.ui, 500);

    const ui_view_data_t *view = ui_controller_view_data(&fixture.ui);
    HOST_TEST_ASSERT_EQ_INT(UI_SCREEN_SETTINGS, view->screen);
    HOST_TEST_ASSERT_EQ_INT(2, view->settings_index);
    HOST_TEST_ASSERT_EQ_INT(0, fixture.demo.fake.set_params_calls);
    HOST_TEST_ASSERT_EQ_INT(0, fixture.demo.fake.start_calls);
}

static void safety_page_exposes_the_warning_and_acknowledgement_action(void)
{
    ui_fixture_t fixture;

    fixture_init(&fixture);
    ui_controller_rotate(&fixture.ui, -1, 0, 100);
    ui_controller_short_press(&fixture.ui, 200);
    ui_controller_rotate(&fixture.ui, 3, 0, 300);
    ui_controller_short_press(&fixture.ui, 400);

    const ui_view_data_t *view = ui_controller_view_data(&fixture.ui);
    HOST_TEST_ASSERT_EQ_INT(UI_SCREEN_SAFETY, view->screen);
    HOST_TEST_ASSERT_EQ_INT(UI_TONE_AMBER, view->tone);
    HOST_TEST_ASSERT_STREQ("安全提示", view->title);
    HOST_TEST_ASSERT_STREQ("使用前请阅读", view->subtitle);
    HOST_TEST_ASSERT_STREQ("蓝牙停止不是急停。\n设备异常时，请直接断开磨豆机电源。",
                           view->caption);
    HOST_TEST_ASSERT_STREQ("我已了解", view->action);
    HOST_TEST_ASSERT_STREQ("长按返回设置", view->hint);
    HOST_TEST_ASSERT_TRUE(view->action_enabled);
}

static void safety_acknowledgement_returns_to_the_selected_settings_item(void)
{
    ui_fixture_t fixture;

    fixture_init(&fixture);
    ui_controller_rotate(&fixture.ui, -1, 0, 100);
    ui_controller_short_press(&fixture.ui, 200);
    ui_controller_rotate(&fixture.ui, 3, 0, 300);
    ui_controller_short_press(&fixture.ui, 400);
    ui_controller_short_press(&fixture.ui, 500);

    const ui_view_data_t *view = ui_controller_view_data(&fixture.ui);
    HOST_TEST_ASSERT_EQ_INT(UI_SCREEN_SETTINGS, view->screen);
    HOST_TEST_ASSERT_EQ_INT(3, view->settings_index);
}

static void ota_page_exposes_the_prototype_demo_version_and_check_action(void)
{
    ui_fixture_t fixture;

    fixture_init(&fixture);
    ui_controller_rotate(&fixture.ui, -1, 0, 100);
    ui_controller_short_press(&fixture.ui, 200);
    ui_controller_rotate(&fixture.ui, 4, 0, 300);
    ui_controller_short_press(&fixture.ui, 400);

    const ui_view_data_t *view = ui_controller_view_data(&fixture.ui);
    HOST_TEST_ASSERT_EQ_INT(UI_SCREEN_OTA, view->screen);
    HOST_TEST_ASSERT_EQ_INT(UI_TONE_GRAY, view->tone);
    HOST_TEST_ASSERT_STREQ("OTA 更新", view->title);
    HOST_TEST_ASSERT_STREQ("当前版本 v0.9", view->subtitle);
    HOST_TEST_ASSERT_STREQ("已是最新版本", view->status);
    HOST_TEST_ASSERT_STREQ("上次检查：刚刚", view->caption);
    HOST_TEST_ASSERT_STREQ("短按检查更新", view->action);
    HOST_TEST_ASSERT_STREQ("长按返回设置", view->hint);
    HOST_TEST_ASSERT_TRUE(view->action_enabled);
}

typedef struct {
    demo_device_t *demo;
    grinder_device_t device;
    grinder_scan_result_t results[2];
    uint8_t result_count;
    unsigned start_scan_calls;
    unsigned stop_scan_calls;
    unsigned pair_calls;
    uint8_t paired_index;
} pairing_test_device_t;

static pairing_test_device_t *pairing_test_context(grinder_device_t *device)
{
    return device->context;
}

static void pairing_test_get_snapshot(grinder_device_t *device,
                                      grinder_snapshot_t *snapshot)
{
    grinder_device_get_snapshot(
        demo_device_device(pairing_test_context(device)->demo), snapshot);
}

static void pairing_test_get_capabilities(grinder_device_t *device,
                                          grinder_capabilities_t *capabilities)
{
    grinder_device_get_capabilities(
        demo_device_device(pairing_test_context(device)->demo), capabilities);
}

static bool pairing_test_poll_event(grinder_device_t *device,
                                    grinder_device_event_t *event)
{
    return grinder_device_poll_event(
        demo_device_device(pairing_test_context(device)->demo), event);
}

static grinder_device_result_t pairing_test_start_scan(grinder_device_t *device)
{
    ++pairing_test_context(device)->start_scan_calls;
    return GRINDER_DEVICE_RESULT_OK;
}

static void pairing_test_stop_scan(grinder_device_t *device)
{
    ++pairing_test_context(device)->stop_scan_calls;
}

static uint8_t pairing_test_scan_count(grinder_device_t *device)
{
    return pairing_test_context(device)->result_count;
}

static bool pairing_test_scan_result(grinder_device_t *device, uint8_t index,
                                     grinder_scan_result_t *result)
{
    pairing_test_device_t *pairing = pairing_test_context(device);
    if (index >= pairing->result_count) {
        return false;
    }
    *result = pairing->results[index];
    return true;
}

static grinder_device_result_t pairing_test_pair(grinder_device_t *device,
                                                 uint8_t index)
{
    pairing_test_device_t *pairing = pairing_test_context(device);
    if (index >= pairing->result_count) {
        return GRINDER_DEVICE_RESULT_INVALID_ARGUMENT;
    }
    ++pairing->pair_calls;
    pairing->paired_index = index;
    return GRINDER_DEVICE_RESULT_OK;
}

static const grinder_device_ops_t pairing_test_ops = {
    .get_snapshot = pairing_test_get_snapshot,
    .get_capabilities = pairing_test_get_capabilities,
    .poll_event = pairing_test_poll_event,
    .start_scan = pairing_test_start_scan,
    .stop_scan = pairing_test_stop_scan,
    .scan_count = pairing_test_scan_count,
    .scan_result = pairing_test_scan_result,
    .pair = pairing_test_pair,
};

static void pairing_test_init(pairing_test_device_t *pairing,
                              ui_fixture_t *fixture)
{
    memset(pairing, 0, sizeof(*pairing));
    pairing->demo = &fixture->demo;
    fake_device_set_snapshot(&fixture->demo.fake, &(grinder_snapshot_t){
        .activity = GRINDER_ACTIVITY_UNKNOWN,
    });
    pairing->device.context = pairing;
    pairing->device.ops = &pairing_test_ops;
    actions_init(&fixture->actions, &fixture->store, &pairing->device);
    ui_controller_init(&fixture->ui, &fixture->actions, &fixture->i18n,
                       &fixture->settings, &fixture->wifi);
}

static void unpaired_scanning_device_starts_on_bind_page_with_real_advertisement(void)
{
    ui_fixture_t fixture;
    pairing_test_device_t pairing;
    fixture_init(&fixture);
    pairing_test_init(&pairing, &fixture);
    pairing.results[0] = (grinder_scan_result_t){
        .address = {0xAA, 0xBB, 0xCC, 0xDD, 0xEE, 0xFF},
        .address_type = 1,
        .name = "CRYSTAL-REAL",
        .rssi = -63,
    };
    pairing.result_count = 1;

    ui_controller_tick(&fixture.ui, 0);

    const ui_view_data_t *view = ui_controller_view_data(&fixture.ui);
    HOST_TEST_ASSERT_EQ_INT(UI_SCREEN_BIND, view->screen);
    HOST_TEST_ASSERT_EQ_INT(1, pairing.start_scan_calls);
    HOST_TEST_ASSERT_STREQ("CRYSTAL-REAL", view->subtitle);
    HOST_TEST_ASSERT_STREQ("-63 dBm", view->detail_values[1]);
    HOST_TEST_ASSERT_EQ_INT(0, fixture.demo.fake.connect_calls);
}

static void bind_rotation_selects_one_result_and_short_press_pairs_only_it(void)
{
    ui_fixture_t fixture;
    pairing_test_device_t pairing;
    fixture_init(&fixture);
    pairing_test_init(&pairing, &fixture);
    pairing.results[0] = (grinder_scan_result_t){
        .address = {1}, .name = "CRYSTAL-A", .rssi = -70,
    };
    pairing.results[1] = (grinder_scan_result_t){
        .address = {2}, .name = "CRYSTAL-B", .rssi = -55,
    };
    pairing.result_count = 2;
    ui_controller_tick(&fixture.ui, 0);

    ui_controller_rotate(&fixture.ui, 1, 0, 100);
    const ui_view_data_t *view = ui_controller_view_data(&fixture.ui);
    HOST_TEST_ASSERT_STREQ("CRYSTAL-B", view->subtitle);
    HOST_TEST_ASSERT_STREQ("-55 dBm", view->detail_values[1]);
    ui_controller_short_press(&fixture.ui, 200);

    HOST_TEST_ASSERT_EQ_INT(1, pairing.pair_calls);
    HOST_TEST_ASSERT_EQ_INT(1, pairing.paired_index);
    HOST_TEST_ASSERT_EQ_INT(0, fixture.demo.fake.start_calls);
    HOST_TEST_ASSERT_EQ_INT(0, fixture.demo.fake.set_params_calls);
}

static void first_pairing_success_returns_home_without_changing_the_selection(void)
{
    ui_fixture_t fixture;
    pairing_test_device_t pairing;
    const settings_grinder_t paired = {
        .address = {1}, .address_type = 1, .name = "CRYSTAL-A",
    };
    fixture_init(&fixture);
    pairing_test_init(&pairing, &fixture);
    pairing.results[0] = (grinder_scan_result_t){
        .address = {1}, .address_type = 1, .name = "CRYSTAL-A",
    };
    pairing.result_count = 1;
    ui_controller_tick(&fixture.ui, 0);
    ui_controller_short_press(&fixture.ui, 100);
    HOST_TEST_ASSERT_EQ_INT(1, pairing.pair_calls);

    HOST_TEST_ASSERT_EQ_INT(SETTINGS_STORE_OK,
                            settings_store_set_paired_grinder(&fixture.settings,
                                                              &paired));
    fake_device_set_snapshot(&fixture.demo.fake, &(grinder_snapshot_t){
        .connected = true,
        .activity = GRINDER_ACTIVITY_IDLE,
        .current_grind_valid = true,
        .current_grind = 680,
        .motor_valid = true,
        .motor = 800,
        .feed_valid = true,
        .feed = 20,
    });
    fixture_tick(&fixture, 200);

    const ui_view_data_t *view = ui_controller_view_data(&fixture.ui);
    HOST_TEST_ASSERT_EQ_INT(UI_SCREEN_HOME, view->screen);
    HOST_TEST_ASSERT_STREQ("三明治", view->recipe_name);
    HOST_TEST_ASSERT_EQ_INT(1, pairing.stop_scan_calls);
    HOST_TEST_ASSERT_EQ_INT(0, fixture.demo.fake.set_params_calls);
    HOST_TEST_ASSERT_EQ_INT(0, fixture.demo.fake.start_calls);
}

static void settings_pairing_success_also_returns_home(void)
{
    ui_fixture_t fixture;
    pairing_test_device_t pairing;
    const settings_grinder_t paired = {
        .address = {1}, .address_type = 1, .name = "CRYSTAL-A",
    };
    fixture_init(&fixture);
    HOST_TEST_ASSERT_EQ_INT(SETTINGS_STORE_OK,
                            settings_store_set_paired_grinder(&fixture.settings,
                                                              &paired));
    pairing_test_init(&pairing, &fixture);
    pairing.results[0] = (grinder_scan_result_t){
        .address = {1}, .address_type = 1, .name = "CRYSTAL-A",
    };
    pairing.result_count = 1;
    ui_controller_rotate(&fixture.ui, -1, 0, 100);
    ui_controller_short_press(&fixture.ui, 200);
    ui_controller_rotate(&fixture.ui, 1, 0, 300);
    ui_controller_short_press(&fixture.ui, 400);
    ui_controller_short_press(&fixture.ui, 500);
    HOST_TEST_ASSERT_EQ_INT(1, pairing.pair_calls);

    fake_device_set_snapshot(&fixture.demo.fake, &(grinder_snapshot_t){
        .connected = true,
        .activity = GRINDER_ACTIVITY_IDLE,
    });
    fixture_tick(&fixture, 600);

    HOST_TEST_ASSERT_EQ_INT(UI_SCREEN_HOME,
                            ui_controller_view_data(&fixture.ui)->screen);
}

static void first_boot_bind_long_press_returns_home_and_stops_scanning(void)
{
    ui_fixture_t fixture;
    pairing_test_device_t pairing;
    fixture_init(&fixture);
    pairing_test_init(&pairing, &fixture);

    ui_controller_press_down(&fixture.ui, 100);
    ui_controller_tick(&fixture.ui, 2100);
    ui_controller_press_up(&fixture.ui, 2100);

    HOST_TEST_ASSERT_EQ_INT(UI_SCREEN_HOME,
                            ui_controller_view_data(&fixture.ui)->screen);
    HOST_TEST_ASSERT_EQ_INT(1, pairing.stop_scan_calls);
}

static void connecting_bind_page_locks_rotation_and_repeat_pairing(void)
{
    ui_fixture_t fixture;
    pairing_test_device_t pairing;
    fixture_init(&fixture);
    pairing_test_init(&pairing, &fixture);
    pairing.results[0] = (grinder_scan_result_t){.name = "CRYSTAL-A"};
    pairing.results[1] = (grinder_scan_result_t){.name = "CRYSTAL-B"};
    pairing.result_count = 2;
    fake_device_set_snapshot(&fixture.demo.fake, &(grinder_snapshot_t){
        .connecting = true,
        .activity = GRINDER_ACTIVITY_UNKNOWN,
    });
    ui_controller_tick(&fixture.ui, 0);

    ui_controller_rotate(&fixture.ui, 1, 0, 100);
    ui_controller_short_press(&fixture.ui, 200);

    const ui_view_data_t *view = ui_controller_view_data(&fixture.ui);
    HOST_TEST_ASSERT_STREQ("CRYSTAL-A", view->subtitle);
    HOST_TEST_ASSERT_STREQ("正在连接…", view->detail_values[0]);
    HOST_TEST_ASSERT_TRUE(!view->action_enabled);
    HOST_TEST_ASSERT_EQ_INT(0, pairing.pair_calls);
}

static void bind_page_reflects_the_latest_snapshot_and_dynamic_action(void)
{
    ui_fixture_t fixture;

    fixture_init(&fixture);
    ui_controller_rotate(&fixture.ui, -1, 0, 100);
    ui_controller_short_press(&fixture.ui, 200);
    ui_controller_rotate(&fixture.ui, 1, 0, 300);
    ui_controller_short_press(&fixture.ui, 400);

    const ui_view_data_t *view = ui_controller_view_data(&fixture.ui);
    HOST_TEST_ASSERT_EQ_INT(UI_SCREEN_BIND, view->screen);
    HOST_TEST_ASSERT_EQ_INT(UI_TONE_GRAY, view->tone);
    HOST_TEST_ASSERT_STREQ("磨豆机绑定", view->title);
    HOST_TEST_ASSERT_STREQ("正在扫描磨豆机…", view->subtitle);
    HOST_TEST_ASSERT_EQ_INT(2, view->detail_count);
    HOST_TEST_ASSERT_STREQ("连接状态", view->detail_labels[0]);
    HOST_TEST_ASSERT_STREQ("已连接", view->detail_values[0]);
    HOST_TEST_ASSERT_STREQ("信号", view->detail_labels[1]);
    HOST_TEST_ASSERT_STREQ("—", view->detail_values[1]);
    HOST_TEST_ASSERT_STREQ("短按解绑", view->action);
    HOST_TEST_ASSERT_STREQ("长按返回设置", view->hint);
    HOST_TEST_ASSERT_TRUE(view->action_enabled);

    grinder_snapshot_t snapshot = demo_idle_snapshot();
    snapshot.connected = false;
    fake_device_set_snapshot(&fixture.demo.fake, &snapshot);
    ui_controller_tick(&fixture.ui, 500);
    view = ui_controller_view_data(&fixture.ui);
    HOST_TEST_ASSERT_STREQ("未连接", view->detail_values[0]);
    HOST_TEST_ASSERT_STREQ("—", view->detail_values[1]);
    HOST_TEST_ASSERT_STREQ("短按绑定", view->action);
}

static void bind_short_press_disconnects_and_reconnects_only_after_async_snapshots(void)
{
    ui_fixture_t fixture;

    fixture_init(&fixture);
    ui_controller_rotate(&fixture.ui, -1, 0, 100);
    ui_controller_short_press(&fixture.ui, 200);
    ui_controller_rotate(&fixture.ui, 1, 0, 300);
    ui_controller_short_press(&fixture.ui, 400);
    ui_controller_short_press(&fixture.ui, 500);
    HOST_TEST_ASSERT_EQ_INT(1, fixture.demo.fake.disconnect_calls);
    HOST_TEST_ASSERT_EQ_INT(0, fixture.demo.fake.connect_calls);
    fixture_tick(&fixture, 500);
    fixture_tick(&fixture, 999);
    HOST_TEST_ASSERT_STREQ("已连接",
                           ui_controller_view_data(&fixture.ui)->detail_values[0]);
    fixture_tick(&fixture, 1000);
    HOST_TEST_ASSERT_STREQ("未连接",
                           ui_controller_view_data(&fixture.ui)->detail_values[0]);
    HOST_TEST_ASSERT_STREQ("短按绑定",
                           ui_controller_view_data(&fixture.ui)->action);

    ui_controller_short_press(&fixture.ui, 1100);
    HOST_TEST_ASSERT_EQ_INT(1, fixture.demo.fake.connect_calls);
    fixture_tick(&fixture, 1100);
    fixture_tick(&fixture, 1599);
    HOST_TEST_ASSERT_STREQ("未连接",
                           ui_controller_view_data(&fixture.ui)->detail_values[0]);
    fixture_tick(&fixture, 1600);
    HOST_TEST_ASSERT_STREQ("已连接",
                           ui_controller_view_data(&fixture.ui)->detail_values[0]);
    HOST_TEST_ASSERT_STREQ("短按解绑",
                           ui_controller_view_data(&fixture.ui)->action);
    HOST_TEST_ASSERT_EQ_INT(0, fixture.demo.fake.set_params_calls);
    HOST_TEST_ASSERT_EQ_INT(0, fixture.demo.fake.start_calls);
}

static void connection_badge_uses_the_latest_snapshot_across_screens(void)
{
    ui_fixture_t fixture;

    fixture_init(&fixture);
    const ui_view_data_t *view = ui_controller_view_data(&fixture.ui);
    HOST_TEST_ASSERT_TRUE(view->grinder_connected);
    HOST_TEST_ASSERT_STREQ("已连接", view->connection_text);

    grinder_snapshot_t snapshot = demo_idle_snapshot();
    snapshot.connected = false;
    fake_device_set_snapshot(&fixture.demo.fake, &snapshot);
    ui_controller_tick(&fixture.ui, 100);
    view = ui_controller_view_data(&fixture.ui);
    HOST_TEST_ASSERT_TRUE(!view->grinder_connected);
    HOST_TEST_ASSERT_STREQ("未连接", view->connection_text);

    ui_controller_rotate(&fixture.ui, -1, 0, 200);
    ui_controller_short_press(&fixture.ui, 300);
    view = ui_controller_view_data(&fixture.ui);
    HOST_TEST_ASSERT_EQ_INT(UI_SCREEN_SETTINGS, view->screen);
    HOST_TEST_ASSERT_TRUE(!view->grinder_connected);
    HOST_TEST_ASSERT_STREQ("未连接", view->connection_text);
}

static void syncing_view_advances_through_three_timed_stages_without_completing_early(void)
{
    ui_fixture_t fixture;

    fixture_init(&fixture);
    fixture_tick(&fixture, 1001);
    ui_controller_short_press(&fixture.ui, 1100);
    fixture_tick(&fixture, 1100);
    const ui_view_data_t *view = ui_controller_view_data(&fixture.ui);
    HOST_TEST_ASSERT_EQ_INT(3, view->sync_stage_count);
    HOST_TEST_ASSERT_EQ_INT(0, view->sync_stage);
    HOST_TEST_ASSERT_STREQ("写入参数", view->title);
    HOST_TEST_ASSERT_STREQ("正在与 CRYSTAL 通信", view->caption);
    HOST_TEST_ASSERT_STREQ("写入参数", view->sync_stage_labels[0]);
    HOST_TEST_ASSERT_STREQ("调整刀盘", view->sync_stage_labels[1]);
    HOST_TEST_ASSERT_STREQ("校验", view->sync_stage_labels[2]);

    fixture_tick(&fixture, 1899);
    HOST_TEST_ASSERT_EQ_INT(0, ui_controller_view_data(&fixture.ui)->sync_stage);
    fixture_tick(&fixture, 1900);
    view = ui_controller_view_data(&fixture.ui);
    HOST_TEST_ASSERT_EQ_INT(1, view->sync_stage);
    HOST_TEST_ASSERT_STREQ("调整刀盘", view->title);
    HOST_TEST_ASSERT_STREQ("刀盘调整中，并非研磨", view->caption);
    HOST_TEST_ASSERT_EQ_INT(ACTIONS_PHASE_SYNCING,
                            actions_status(&fixture.actions).phase);

    fixture_tick(&fixture, 2749);
    HOST_TEST_ASSERT_EQ_INT(1, ui_controller_view_data(&fixture.ui)->sync_stage);
    fixture_tick(&fixture, 2750);
    view = ui_controller_view_data(&fixture.ui);
    HOST_TEST_ASSERT_EQ_INT(2, view->sync_stage);
    HOST_TEST_ASSERT_STREQ("校验", view->title);
    HOST_TEST_ASSERT_STREQ("正在与 CRYSTAL 通信", view->caption);
    HOST_TEST_ASSERT_EQ_INT(ACTIONS_PHASE_SYNCING,
                            actions_status(&fixture.actions).phase);
    fixture_tick(&fixture, 3100);
    HOST_TEST_ASSERT_EQ_INT(ACTIONS_PHASE_READY,
                            actions_status(&fixture.actions).phase);
    HOST_TEST_ASSERT_EQ_INT(0, ui_controller_view_data(&fixture.ui)->sync_stage_count);
}

static void failure_views_expose_the_latest_device_reason(void)
{
    static const struct {
        grinder_device_result_t result;
        const char *caption;
    } expected[] = {
        {GRINDER_DEVICE_RESULT_DISCONNECTED, "磨豆机未连接"},
        {GRINDER_DEVICE_RESULT_OCCUPIED, "磨豆机正被其他设备占用"},
        {GRINDER_DEVICE_RESULT_STATE_UNKNOWN, "设备状态未知，无法确认空闲"},
        {GRINDER_DEVICE_RESULT_FAILED, "磨豆机状态异常，请检查后重试"},
    };
    ui_fixture_t fixture;

    fixture_init(&fixture);
    for (size_t i = 0; i < sizeof(expected) / sizeof(expected[0]); ++i) {
        fixture.actions.phase = ACTIONS_PHASE_START_FAILED;
        fixture.actions.last_device_result = expected[i].result;
        ui_controller_tick(&fixture.ui, 100 + (uint32_t)i);
        const ui_view_data_t *view = ui_controller_view_data(&fixture.ui);
        HOST_TEST_ASSERT_EQ_INT(UI_TONE_RED, view->tone);
        HOST_TEST_ASSERT_STREQ("无法启动", view->title);
        HOST_TEST_ASSERT_STREQ(expected[i].caption, view->caption);
    }

    fixture.actions.phase = ACTIONS_PHASE_SYNC_FAILED;
    fixture.actions.last_device_result = GRINDER_DEVICE_RESULT_TIMEOUT;
    ui_controller_tick(&fixture.ui, 200);
    HOST_TEST_ASSERT_STREQ("BLE 写入超时，请靠近设备后重试",
                           ui_controller_view_data(&fixture.ui)->caption);
}

static void preparing_long_press_aborts_playback_without_sending_stop(void)
{
    ui_fixture_t fixture;
    grinder_snapshot_t matching = demo_idle_snapshot();

    matching.current_grind = 420;
    matching.target_grind = 420;
    matching.motor = 260;
    matching.feed = 8;
    fixture_init(&fixture);
    fake_device_set_snapshot(&fixture.demo.fake, &matching);
    fixture_tick(&fixture, 1001);
    ui_controller_short_press(&fixture.ui, 1100);
    fixture_tick(&fixture, 1100);
    fixture_tick(&fixture, 1600);
    fixture_tick(&fixture, 6600);
    HOST_TEST_ASSERT_EQ_INT(UI_SCREEN_PREPARING,
                            ui_controller_view_data(&fixture.ui)->screen);

    ui_controller_press_down(&fixture.ui, 7000);
    fixture_tick(&fixture, 8999);
    HOST_TEST_ASSERT_EQ_INT(UI_SCREEN_PREPARING,
                            ui_controller_view_data(&fixture.ui)->screen);
    fixture_tick(&fixture, 9000);
    ui_controller_press_up(&fixture.ui, 9001);
    HOST_TEST_ASSERT_EQ_INT(UI_SCREEN_HOME,
                            ui_controller_view_data(&fixture.ui)->screen);
    HOST_TEST_ASSERT_EQ_INT(ACTIONS_PHASE_READY,
                            actions_status(&fixture.actions).phase);
    HOST_TEST_ASSERT_EQ_INT(1, fixture.demo.fake.set_params_calls);
    HOST_TEST_ASSERT_EQ_INT(1, fixture.demo.fake.start_calls);
    HOST_TEST_ASSERT_EQ_INT(0, fixture.demo.fake.stop_calls);
}

static void failed_start_short_press_recompares_without_retrying_start(void)
{
    ui_fixture_t fixture;
    grinder_snapshot_t matching = demo_idle_snapshot();

    matching.current_grind = 420;
    matching.target_grind = 420;
    matching.motor = 260;
    matching.feed = 8;
    fixture_init(&fixture);
    fake_device_set_snapshot(&fixture.demo.fake, &matching);
    fixture_tick(&fixture, 1001);
    fake_device_reject_next_operation(&fixture.demo.fake,
                                      GRINDER_DEVICE_RESULT_FAILED);
    ui_controller_short_press(&fixture.ui, 1100);
    HOST_TEST_ASSERT_EQ_INT(ACTIONS_PHASE_START_FAILED,
                            actions_status(&fixture.actions).phase);
    HOST_TEST_ASSERT_EQ_INT(UI_SCREEN_HOME,
                            ui_controller_view_data(&fixture.ui)->screen);
    HOST_TEST_ASSERT_EQ_INT(0, fixture.demo.fake.start_calls);

    ui_controller_short_press(&fixture.ui, 1200);
    HOST_TEST_ASSERT_EQ_INT(ACTIONS_PHASE_COMPARING,
                            actions_status(&fixture.actions).phase);
    HOST_TEST_ASSERT_EQ_INT(0, fixture.demo.fake.start_calls);
    fixture_tick(&fixture, 2199);
    HOST_TEST_ASSERT_EQ_INT(ACTIONS_PHASE_COMPARING,
                            actions_status(&fixture.actions).phase);
    fixture_tick(&fixture, 2200);
    HOST_TEST_ASSERT_EQ_INT(ACTIONS_PHASE_READY,
                            actions_status(&fixture.actions).phase);
    HOST_TEST_ASSERT_EQ_INT(0, fixture.demo.fake.start_calls);
}

static void controller_init_applies_the_persisted_language_to_immediate_view_data(void)
{
    ui_fixture_t fixture;

    fixture_init(&fixture);
    HOST_TEST_ASSERT_EQ_INT(SETTINGS_STORE_OK,
                            settings_store_set_language(&fixture.settings,
                                                        I18N_LANGUAGE_EN));
    ui_controller_init(&fixture.ui, &fixture.actions, &fixture.i18n,
                       &fixture.settings, &fixture.wifi);

    const ui_view_data_t *view = ui_controller_view_data(&fixture.ui);
    HOST_TEST_ASSERT_EQ_INT(I18N_LANGUAGE_EN, fixture.i18n.language);
    HOST_TEST_ASSERT_STREQ("Checking grinder parameters…", view->action);
    HOST_TEST_ASSERT_STREQ("Connected", view->connection_text);
}

int main(void)
{
    HOST_TEST_RUN(initial_view_is_the_selected_recipe_on_the_home_screen);
    HOST_TEST_RUN(home_view_maps_every_prototype_status);
    HOST_TEST_RUN(automatic_reconnect_home_disables_the_manual_reconnect_prompt);
    HOST_TEST_RUN(automatic_reconnect_backoff_home_disables_the_manual_prompt);
    HOST_TEST_RUN(settled_home_shows_first_step_parameters_and_all_mismatches);
    HOST_TEST_RUN(settled_home_formats_the_complete_localized_parameter_strip);
    HOST_TEST_RUN(comparing_home_marks_the_large_grind_readout_as_pending);
    HOST_TEST_RUN(home_rotation_cycles_recipes_free_recipe_and_settings);
    HOST_TEST_RUN(home_short_press_syncs_and_locks_local_input_until_completion);
    HOST_TEST_RUN(settings_entry_short_press_opens_settings_without_touching_the_grinder);
    HOST_TEST_RUN(single_step_playback_runs_times_completes_and_returns_to_a_fresh_comparison);
    HOST_TEST_RUN(multi_step_playback_prepares_waits_for_confirmation_without_a_step_summary);
    HOST_TEST_RUN(physical_long_press_requires_two_seconds_and_stops_only_once);
    HOST_TEST_RUN(edit_long_press_opens_a_draft_and_numeric_rotation_changes_only_the_draft);
    HOST_TEST_RUN(numeric_edit_value_blinks_every_half_second);
    HOST_TEST_RUN(rotation_during_the_hidden_phase_makes_the_numeric_value_visible);
    HOST_TEST_RUN(numeric_value_stays_visible_for_one_second_after_rotation);
    HOST_TEST_RUN(rotation_pause_resumes_in_the_visible_phase_after_one_second);
    HOST_TEST_RUN(reentering_numeric_edit_clears_the_rotation_pause);
    HOST_TEST_RUN(each_numeric_rotation_restarts_the_one_second_pause);
    HOST_TEST_RUN(clamped_numeric_rotation_also_pauses_blinking);
    HOST_TEST_RUN(edit_navigation_separates_step_metric_and_value_input_with_clamping);
    HOST_TEST_RUN(grind_rotation_uses_one_to_ten_units_per_detent_with_acceleration);
    HOST_TEST_RUN(motor_rotation_uses_ten_units_per_detent_at_five_times_speed);
    HOST_TEST_RUN(feed_rotation_uses_one_unit_per_detent_at_ten_times_speed);
    HOST_TEST_RUN(reference_dose_rotation_uses_point_one_gram_detents_at_ten_times_speed);
    HOST_TEST_RUN(accumulated_rotation_delta_is_not_amplified_again);
    HOST_TEST_RUN(exiting_and_reentering_numeric_input_restores_single_speed);
    HOST_TEST_RUN(switching_metric_fields_restores_single_speed);
    HOST_TEST_RUN(clamping_at_a_metric_boundary_resets_acceleration_history);
    HOST_TEST_RUN(clamping_at_the_lower_boundary_resets_acceleration_history);
    HOST_TEST_RUN(fast_home_rotation_still_moves_one_recipe_per_detent);
    HOST_TEST_RUN(fast_step_navigation_still_moves_one_step_per_detent);
    HOST_TEST_RUN(fast_settings_navigation_still_moves_one_item_per_detent);
    HOST_TEST_RUN(step_add_requires_confirmation_before_copying_the_current_step);
    HOST_TEST_RUN(add_confirmation_cancel_preserves_the_current_draft);
    HOST_TEST_RUN(add_confirmation_long_press_cancels_without_saving_the_recipe);
    HOST_TEST_RUN(step_confirmation_locks_rotation_and_horizontal_navigation);
    HOST_TEST_RUN(vertical_swipe_cancels_add_confirmation_without_changing_the_draft);
    HOST_TEST_RUN(vertical_swipe_cancels_delete_confirmation_without_changing_the_draft);
    HOST_TEST_RUN(step_page_copies_adds_and_requires_confirmation_for_delete_within_one_to_five);
    HOST_TEST_RUN(edit_long_press_saves_the_persistent_draft_once_without_writing_the_grinder);
    HOST_TEST_RUN(reference_dose_edit_saves_and_reloads_integer_tenths);
    HOST_TEST_RUN(successful_edit_save_resets_acceleration_history);
    HOST_TEST_RUN(failed_edit_save_resets_acceleration_without_losing_the_draft);
    HOST_TEST_RUN(free_recipe_save_updates_only_free_and_storage_failure_keeps_the_draft_open);
    HOST_TEST_RUN(settings_has_six_cyclic_items_and_long_press_returns_hierarchy);
    HOST_TEST_RUN(language_page_opens_with_the_persisted_language_pending);
    HOST_TEST_RUN(language_rotation_changes_only_the_pending_selection);
    HOST_TEST_RUN(confirming_language_persists_once_and_immediately_rebuilds_english_view_data);
    HOST_TEST_RUN(failed_language_write_keeps_current_language_and_reports_storage_error);
    HOST_TEST_RUN(language_page_exposes_localized_options_and_actions);
    HOST_TEST_RUN(long_press_discards_an_unconfirmed_language_selection);
    HOST_TEST_RUN(unconfigured_wifi_page_offers_local_provisioning_without_demo_credentials);
    HOST_TEST_RUN(unconfigured_wifi_short_press_starts_a_local_provisioning_session);
    HOST_TEST_RUN(physical_short_press_shows_softap_starting_before_credentials_are_ready);
    HOST_TEST_RUN(softap_start_failure_is_visible_without_exposing_unusable_credentials);
    HOST_TEST_RUN(provisioning_wifi_page_exposes_session_credentials_and_fixed_setup_url);
    HOST_TEST_RUN(long_press_cancels_starting_ready_and_failed_provisioning);
    HOST_TEST_RUN(connected_wifi_page_shows_the_actual_station_ssid_and_ip);
    HOST_TEST_RUN(wifi_page_refreshes_from_connecting_to_connected_without_input);
    HOST_TEST_RUN(failed_wifi_page_keeps_the_attempted_ssid_and_offers_reprovisioning);
    HOST_TEST_RUN(connected_reprovisioning_requires_a_second_confirming_short_press);
    HOST_TEST_RUN(disconnect_during_reprovision_confirmation_cancels_the_pending_confirmation);
    HOST_TEST_RUN(failed_wifi_short_press_starts_provisioning_without_connected_confirmation);
    HOST_TEST_RUN(connecting_wifi_short_press_starts_provisioning_without_connected_confirmation);
    HOST_TEST_RUN(info_page_uses_real_identity_and_marks_ip_unavailable_without_network);
    HOST_TEST_RUN(info_page_shows_the_connected_network_ip);
    HOST_TEST_RUN(info_short_press_returns_to_the_selected_settings_item);
    HOST_TEST_RUN(safety_page_exposes_the_warning_and_acknowledgement_action);
    HOST_TEST_RUN(safety_acknowledgement_returns_to_the_selected_settings_item);
    HOST_TEST_RUN(ota_page_exposes_the_prototype_demo_version_and_check_action);
    HOST_TEST_RUN(unpaired_scanning_device_starts_on_bind_page_with_real_advertisement);
    HOST_TEST_RUN(bind_rotation_selects_one_result_and_short_press_pairs_only_it);
    HOST_TEST_RUN(first_pairing_success_returns_home_without_changing_the_selection);
    HOST_TEST_RUN(settings_pairing_success_also_returns_home);
    HOST_TEST_RUN(first_boot_bind_long_press_returns_home_and_stops_scanning);
    HOST_TEST_RUN(connecting_bind_page_locks_rotation_and_repeat_pairing);
    HOST_TEST_RUN(bind_page_reflects_the_latest_snapshot_and_dynamic_action);
    HOST_TEST_RUN(bind_short_press_disconnects_and_reconnects_only_after_async_snapshots);
    HOST_TEST_RUN(connection_badge_uses_the_latest_snapshot_across_screens);
    HOST_TEST_RUN(syncing_view_advances_through_three_timed_stages_without_completing_early);
    HOST_TEST_RUN(failure_views_expose_the_latest_device_reason);
    HOST_TEST_RUN(preparing_long_press_aborts_playback_without_sending_stop);
    HOST_TEST_RUN(failed_start_short_press_recompares_without_retrying_start);
    HOST_TEST_RUN(controller_init_applies_the_persisted_language_to_immediate_view_data);

    return host_test_report("ui_controller");
}
