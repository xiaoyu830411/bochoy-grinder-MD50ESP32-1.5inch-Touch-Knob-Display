# Bochoy Grinder — MD50ET 本地控制器

**语言 / Language：[English](README.en.md)**

VIEWE UEDX46460015-MD50ET 旋钮屏上的本地磨豆机控制器。当前仓库包含可烧录的 ESP-IDF 固件、默认真实 NimBLE BLE 后端、可选演示后端、纯 C 行为与协议模块，以及 macOS 主机测试。

> **当前边界：**正常固件默认使用真实 NimBLE Central，已实现扫描、人工配对、状态订阅/读取及本机参数同步、智能启动和停止；尚未完成模拟器联合验收，真实磨豆机控制**未经真机验证**。HTTP、Wi-Fi 配网和 OTA 尚未实现。只有显式设置 `CONFIG_APP_USE_DEMO_DEVICE=y` 时才使用 `demo_device`。

## 当前功能

- 20 条持久方案与 1 条自由研磨方案；每条方案 1–5 步。
- 多步骤播放时，后续步骤必须在本机短按确认。
- 首次启动由用户人工选择并配对一台磨豆机；仅保存一台，已配对设备后续可自动连接。
- 启动及后续步骤前重新比较最新设备快照；参数不一致时先同步，不自动启动。
- 参数写序为 `TF_ANGLE → BOOT_SIGN=5 → MT_RPM → XD_RPM`，串行写并回读校验；启动只写 `BOOT_SIGN=3`，停止只写 `BOOT_SIGN=4`。
- 未知、断连、忙碌状态禁止启动；启动失败后返回并重新比较。
- 仅演示后端中每一步 Active 5 秒后自动回到 Idle。
- 旋钮、短按、2 秒长按及触摸手势；底部 action 触摸等效短按，运行页触摸不会停止。
- 运行时中英文语言包，默认中文，语言选择写入 NVS。
- 固定长度数组和整组 NVS 持久化，不使用运行时方案链表。

## 硬件要求与修改入口

当前只以 **VIEWESMART UEDX46460015-MD50ET** 为参考硬件，不支持未经验证的通用 ESP32-S3 开发板。

完整型号、引脚、显示约束、分区以及“更换硬件应修改哪个模块”的对照表见：

- [硬件要求与适配指南](docs/hardware.md)

## 软件结构

| 模块 | 职责 |
|---|---|
| `components/ui_view/` | LVGL 视图绑定、布局、字体和图标，不决定业务状态 |
| `components/ui_controller/` | 页面、交互、ViewData 和编辑模型，纯 C 可测试 |
| `components/actions/` | 同步、播放、启停与 Gateway Busy 行为 |
| `components/grinder_device/` | 设备能力接口与快照，不包含具体 BLE 传输 |
| `components/grinder_session/` | 配对、连接初始化、重连及串行控制状态机，纯 C 可测试 |
| `components/crystal_device/` | 把真实 Session 包装成协议无关的设备能力 |
| `components/nimble_transport/` | NimBLE Central 扫描、GATT、事件队列与受控业务写 |
| `components/demo_device/` | 显式演示配置使用的后端及模拟时序 |
| `components/crystal_proto/` | CRYSTAL 协议纯 C 编解码 |
| `components/recipe_store/`、`components/settings_store/` | 方案与设置的版本化存储逻辑 |
| `components/i18n/` | 运行时语言包解析与查表 |
| `main/main.c` | NVS、BSP、输入队列、PSRAM 和主循环的目标端组装 |

网络永远不能控制磨豆机。同步采用无条件整组覆盖；Recipe Run 进行中同步请求必须拒绝。详见 `docs/adr/`、`docs/api.md` 和 `CONTEXT.md`。

## AI 开发辅助

使用其他 AI 编程工具时，可以把下面的提示词与具体任务一起提供。它是协作入口，不替代仓库中的权威文档：

```text
你正在协助开发 Bochoy Grinder MD50ET 本地控制器。开始修改前，先阅读 CLAUDE.md、CONTEXT.md、docs/adr/、docs/hardware.md、docs/PLAN.md，以及相关模块和测试；遵守项目规则，不只阅读本提示词。

1. 严格执行 TDD 红绿循环：先写一个会失败的断言测试，运行并亲眼看到断言失败；编译失败不算红。随后只写刚好通过的最小实现，再重构。禁止先实现后补测试，每次只验证一个行为。
2. 保持行为、设备能力和 CRYSTAL 协议分离。协议编解码、状态机和 UI 模型使用不依赖 ESP-IDF 的纯 C，并在 macOS 主机测试；LVGL View 只绑定 ViewData。
3. 网络永远不能启动、停止或写磨豆机参数。启动只写 BOOT_SIGN=3，停止只写 BOOT_SIGN=4，不称“紧急停止”。未知 SYS_STATE 不得当作空闲。同步是无条件整组覆盖，Recipe Run 进行中必须返回 503。
4. 正常固件默认使用真实 BLE；`demo_device` 只能由显式 `CONFIG_APP_USE_DEMO_DEVICE=y` 启用，不得把模拟快照描述为真实 BLE。模拟器和真实磨豆机验收尚未完成。被其他 central 占用时提示断开，不自动抢连；GATT 写成功不等于机械完成。
5. 所有界面文字使用 i18n key，中英文 key 集合保持一致；用户方案名原样显示。新增文案后重新生成并验证字库。
6. 不引入未经讨论的第三方依赖；不自行 commit、push；不擦除 NVS、不烧录、不整片回滚、不操作已有模拟器进程，除非用户明确授权该具体操作。
7. 修改前先说明涉及的模块、测试和验收方式。报告实际执行的命令与真实输出；未执行的测试或真机项目不得写成通过。需求或安全边界不清时先提问。
```

## 构建与测试

要求 ESP-IDF **5.5 或更高兼容版本**；当前锁定并实际构建的是 **5.5.4**，目标为 `esp32s3`。依赖版本由 `dependencies.lock` 固定。

```sh
# 纯 C 主机测试、文档/字体/图标/分区/UI 契约检查
tests/host/run_tests.sh

# 首次使用先进入自己的 ESP-IDF 环境
. "$HOME/esp/esp-idf/export.sh"

# 仅首次或切换目标时需要
idf.py set-target esp32s3
idf.py build
```

默认 `CONFIG_APP_USE_DEMO_DEVICE=n`，使用真实 BLE。仅在明确构建演示固件时通过 `menuconfig` 打开该选项；不要在正常固件中用演示快照代替真实连接。

`managed_components/`、`sdkconfig` 和构建目录由工具生成，不纳入版本控制。不要直接修改 `managed_components/` 中的代码；升级或更换 BSP 应通过 `main/idf_component.yml` 和项目自有适配代码完成。

只有重新生成字库才需要 Python Pillow。字体源文件、版权及 SIL OFL 1.1 许可证位于 `tools/font_generator/assets/`，生成的 LVGL 字库位于 `components/ui_view/fonts/`。

## 烧录前备份

烧录前必须为每块设备建立完整 16 MB Flash 备份。以下示例使用 macOS 设备路径，请将端口换成实际枚举值：

```sh
PORT=/dev/cu.usbmodemXXXX
BACKUP="backups/flash-16mb-$(date +%Y%m%d-%H%M%S).bin"
mkdir -p backups

python -m esptool --chip esp32s3 --port "$PORT" \
  read_flash 0 0x1000000 "$BACKUP"

# macOS：结果必须恰为 16,777,216 字节，并保存 SHA-256
stat -f "%z bytes" "$BACKUP"
shasum -a 256 "$BACKUP"
```

**备份读取或校验失败则不要烧录。**备份和 NVS dump 可能包含设备状态，已在 `.gitignore` 中排除，不得公开提交。

确认备份有效后：

```sh
idf.py -p "$PORT" flash
```

该命令写入 bootloader、应用和分区表，**不主动擦除 NVS**。不要默认执行 `erase-flash`；整片 Flash 回滚只应在明确要求回滚时进行。

## 验证边界

主机测试通过不等于真实磨豆机验证。当前协议、Session、Actions、存储、真实后端集成和 UI 逻辑由主机测试覆盖；显示与字体已按真机 review 结果迭代。模拟器联合验收尚未执行；多 central 占用、断链退避和真实机械启停**未经真机验证**，不得标记为已验收。HTTP 联机尚未实现。
