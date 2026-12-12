# Bochoy Grinder — MD50ET 本地控制器

**语言 / Language：[English](README.en.md)**

VIEWE UEDX46460015-MD50ET 旋钮屏上的本地磨豆机控制器。当前仓库包含可烧录的 ESP-IDF 固件、默认真实 NimBLE BLE 后端、可选演示后端、纯 C 行为与协议模块，以及 macOS 主机测试。

> **当前边界：**正常固件默认使用真实 NimBLE Central，已实现扫描、人工配对、状态订阅/读取及本机参数同步、智能启动和停止。M2 已于 2026-12-08 通过模拟器联合验收；真实磨豆机控制**未经真机验证**。Wi-Fi 配网、HTTP、mDNS 与 BLE 发现广播已实现。2026-12-09 已完成一次实板配网和只读 LAN HTTP/mDNS 检查；当前源码已包含启动顺序修复和可选周期堆诊断，版本号仍为 0.9；2026-12-12 使用当时的修复诊断固件完成 200 秒 BLE、两次本机同步、Android 广播核对及 30 分钟联合运行。实际方案推送、整组覆盖及 400/413/503 均已验证并恢复原方案数据；其余配网异常路径验收仍未完成，OTA 尚未实现。详见[本轮验收记录](docs/acceptance-2026-12-12.md)。只有显式设置 `CONFIG_APP_USE_DEMO_DEVICE=y` 时才使用 `demo_device`。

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
- 本机开启 WPA2 SoftAP 配网，每次会话使用屏幕显示的随机 8 位数字密码；支持 captive portal 和网页扫描选择 2.4 GHz 网络。
- 局域网 HTTP 仅提供方案整组同步和只读状态；mDNS 为 `bochoy-gw.local:8080`。
- `BOCHOY-GW-XXXX` 不可连接 BLE 广播携带可选 IP/端口 Service Data，不开放网关 GATT 控制。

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
| `components/nimble_transport/` | NimBLE Central 扫描、GATT、事件队列、受控业务写及不可连接发现广播 |
| `components/wifi_manager/`、`components/esp_wifi_gateway/` | 凭据事务、SoftAP/STA 状态与 ESP-IDF Wi-Fi 适配 |
| `components/http_controller/`、`components/esp_http_gateway/` | 只读/方案同步 API、配网 JSON、扫描网页与 HTTP 服务生命周期 |
| `components/captive_dns/` | 配网会话内的有边界 DNS 应答与协作式服务生命周期 |
| `components/gateway_discovery/`、`components/esp_mdns_gateway/` | 29 字节发现负载编码与 `bochoy-gw.local` 服务 |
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
4. 正常固件默认使用真实 BLE；`demo_device` 只能由显式 `CONFIG_APP_USE_DEMO_DEVICE=y` 启用，不得把模拟快照描述为真实 BLE。M2 模拟器联合验收已完成，但真实磨豆机控制尚未验证；M3 已完成一次实板配网、只读 HTTP/mDNS、四项 Wi-Fi 布局验收，并在启动修复诊断固件上完成 200 秒 BLE、两次本机同步、Android 广播、30 分钟联合运行和只读 HTTP 时延复测。实际方案推送、整组覆盖、原数据恢复及 400/413/503 已验收；其余配网异常路径和视觉验收仍未完成。被其他 central 占用时提示断开，不自动抢连；GATT 写成功不等于机械完成。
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

## 配网与方案推送

在本机设置中主动打开配网，按屏幕显示的 SoftAP 名称和本次随机 8 位数字密码连接。手机可能弹出配网页；若未弹出，手动打开 `http://192.168.8.1`。网页自动扫描一次并可重新扫描，选择同名信号最强的 2.4 GHz 网络；也可手动输入隐藏网络。企业认证和 WEP 不支持，开放网络可留空密码。

配网提交后热点保持开启，密码错误或连接失败时可继续重试；只有候选网络取得 IP 后才保存新凭据，失败不会覆盖旧凭据。成功、取消或 10 分钟无操作后关闭 SoftAP、DHCP、DNS 和配网 HTTP，随后正常 LAN API 才可用。已联网时重新配网需要本机确认。

`recipes.json` 使用 `docs/api.md` 的整组格式，例如：

```json
{"recipes":[{"name":"示例","steps":[{"grindSetting":420,"motorValue":260,"feedValue":8}]}]}
```

在可信局域网中运行标准库参考工具：

```sh
python3 tools/push_recipes.py --host bochoy-gw.local recipes.json
# 或指定当前 IP
python3 tools/push_recipes.py --host 192.168.1.50 recipes.json
```

工具先校验状态接口身份，再覆盖持久方案组；HTTP 错误会非零退出，不自动重试，不扫描 BLE。网络接口没有启动、停止或磨豆机参数写入能力。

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

主机测试和固件构建通过不等于实板或真实磨豆机验证。M2 已于 2026-12-08 完成模拟器的绑定、两次参数同步、连续 200 秒和人为断开后自动重连验收；这些结果不属于新增网络功能。

2026-12-09 已完成一次实板配网，日志确认 SoftAP 启动、手机取得 DHCP 地址、STA 取得 IP 后保存凭据、关闭 SoftAP 并启动 LAN HTTP/mDNS。通过 LAN 地址和 `bochoy-gw.local:8080` 的只读状态请求均返回 HTTP 200；当时 100 次只读状态请求 100/100 成功，p95 = 288.258 ms，最大 1224.789 ms。2026-12-09 用户已实板验收通过四项 Wi-Fi 布局：已连接状态居中、重新配网确认提示放大并居中、热点信息字号调整、首次配网引导末行遮挡修复。

2026-12-12 使用 **v0.9 + 验收当时未提交的周期堆诊断与启动顺序修复**固件完成复测：独立 A1B2 上连续 200 秒保持同一连接和五个订阅，两次本机同步写序及 Idle 后回读正确且未自动启动，Android 实测广播名称、类型、UUID 和数据一致。随后以原有 E57C 完成 30 分钟 Wi-Fi STA + BLE + 广播联合运行；360 次周期只读请求全部成功，p95 = 435.061 ms，最大 1743.369 ms；100 次顺序请求全部成功，p95 = 308.631 ms，最大 523.984 ms。60/60 个完整堆样本中，基线与末段中位数变化均为 0%，没有 DMA 分配失败、`ESP_ERR_NO_MEM`、崩溃或看门狗硬失败。本轮断连重连未重复，沿用 2026-12-08 的单实例验收结果。后续经用户单独授权，实际推送 20 条验收方案完成整组覆盖，回读确认旧 ID 全部移除且自由方案不变；随后恢复原始 20 条，恢复文件与原始备份 SHA-256 完全一致，磨豆机快照未变化。畸形 JSON 和越界参数返回 400 `validation`，21 条方案返回 400 `too_many`，70,027 字节请求返回 413 `too_large`；“三明治”在第 2/3 步等待确认时推送返回 503 `gateway_busy`。所有拒绝路径回读均未改变方案组或自由方案，本机终止 Recipe Run 后恢复 `busy=false`。完整证据和范围见[验收记录](docs/acceptance-2026-12-12.md)。

**当前源码已包含上述修复，版本号保持 0.9；原始 v0.9 本地构建二进制不包含。其余实板网络验收仍未完成**：网页扫描/选择交互、captive 自动弹窗、失败重试、取消/超时及 STA 重连等配网路径仍未完成；M3-E 已完成，但不据此宣称整个 M3 网络验收通过。多 central 占用和真实机械启停仍**未经真机验证**，不得标记为已验收。

## 许可证

本项目的原创代码与文档采用 [MIT License](LICENSE)。

以下第三方内容保持各自许可证，根目录的 MIT 许可证不改变其授权条款：

- 字体源文件及 `components/ui_view/fonts/` 中的生成字库：SIL OFL 1.1；版权和许可声明见 `tools/font_generator/assets/`。
- `components/ui_view/icons/` 中的 Lucide 图标：ISC，声明保留在各 SVG 文件中。
- `components/captive_dns/` 中源自 ESP-IDF 示例的代码：保留源文件中的 Unlicense OR CC0-1.0 与 Espressif 版权声明。
- ESP-IDF、BSP 及其他依赖：遵循各自许可证。
