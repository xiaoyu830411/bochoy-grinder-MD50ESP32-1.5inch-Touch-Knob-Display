# 硬件要求与适配指南

本文适用于 **VIEWESMART UEDX46460015-MD50ET**。正常固件默认使用真实 NimBLE Central；`demo_device` 只在显式 `CONFIG_APP_USE_DEMO_DEVICE=y` 时启用。真实 BLE 控机尚未完成模拟器联合验收，且**未经真机验证**；文中“硬件支持”不代表磨豆机、电气或机械功能已经验收。

## 1. 当前参考硬件

| 项目 | 当前要求 | 依据与状态 |
|---|---|---|
| 开发板 | VIEWESMART UEDX46460015-MD50ET | 厂商资料及当前 BSP；其他板型未经真机验证 |
| SoC | ESP32-S3-R8，双核 LX7，240 MHz | 厂商资料；`sdkconfig.defaults.esp32s3` |
| Flash | **16 MB** | 当前配置及整片备份均按 16 MB |
| PSRAM | **8 MB Octal PSRAM，80 MHz** | 当前启用 `SPIRAM_USE_MALLOC`；运行时在 `main/main.c:109-110` 分配 PSRAM |
| 显示屏 | 1.5 英寸圆形 AMOLED，可视设计 **466×466** | 厂商资料；`components/ui_view/ui_view.c` 按 466 设计 |
| 显示驱动 | CO5300AF-42，QSPI，RGB565 | 厂商资料及锁定驱动 |
| 触摸 | CST820 电容触摸，I²C | 厂商资料、BSP 与原理图 |
| 旋钮 | 两相旋转编码器，PHA/PHB | BSP 与原理图 |
| 按键 | 旋钮按键，GPIO0，与 BOOT 共用 | BSP 与原理图 |
| USB | USB-C，5 V 供电、原生 USB 烧录与调试 | 厂商资料与原理图；D+/D− 为 GPIO20/GPIO19 |
| 无线 | 芯片具备 Wi-Fi 与 BLE 5 | 当前固件启用 NimBLE Central；Wi-Fi 配网和 HTTP 尚未实现 |

当前不是“任意 ESP32-S3 + 任意圆屏”的通用固件。更换任一显示、触摸、输入或存储关键硬件都需要按下文适配并重新验证。

### 尚未核实的硬件数值

外形尺寸、安装孔、重量、功耗及**供电电流**尚未从可渲染的规格书核实，本文不提供猜测值。产品规格书、原理图和 2D 图纸索引见第 9 节。USB-C 的 5 V 供电不代表已取得整机电流裕量验证。

## 2. 已核实的引脚

下表以当前锁定的 **BSP 1.0.3** 头文件和厂商原理图交叉核对。BSP 文件在依赖恢复后位于：

`managed_components/viewesmart__bsp_knob_15_md50et/include/bsp_knob_15_md50et_board.h`

原理图：`schematic/UEDX46460015-MD50ET SCH.V2.0_00.png`（厂商仓库内路径）。

| 功能 | 引脚 |
|---|---|
| LCD CS / PCLK | GPIO12 / GPIO10 |
| LCD D0 / D1 / D2 / D3 | GPIO13 / GPIO11 / GPIO14 / GPIO9 |
| LCD RESET | GPIO8 |
| Touch SCL / SDA | GPIO3 / GPIO1 |
| Touch RST / INT | GPIO2 / GPIO4 |
| Encoder PHA / PHB | GPIO6 / GPIO5 |
| Knob Button / BOOT | GPIO0 |
| USB D+ / D− | GPIO20 / GPIO19 |

**资料差异：**厂商顶层 README 的触摸引脚表与 BSP、原理图不一致。当前文档采用原理图和实际构建所用 BSP 的一致值；不要复制厂商顶层 README 中相互冲突的触摸表。

`managed_components/` 是生成目录，不应直接修改其中的头文件作为项目补丁。需要不同引脚或 BSP 时，应更换明确版本的依赖或增加项目自有适配层。

## 3. 显示与输入的硬约束

- BSP 的驱动/LVGL 缓冲宽度为 **472×466**，UI 可视设计为 **466×466**。不要擅自调用 `esp_lcd_panel_set_gap()` 补偿；错误配置可能出现左侧留白或右侧绿线。
- 当前 `sdkconfig.defaults` 设置 16 位颜色和 `CONFIG_LV_COLOR_16_SWAP=y`。更换显示控制器后必须重新确认 RGB565 字节顺序。
- 亮度应通过 BSP API 控制，不在 QSPI 通信路径中裸写显示命令。
- `main/main.c` 使用 BSP 初始化显示、触摸、编码器和按键；输入回调只投递队列，LVGL 渲染由 BSP lock/unlock 保护。
- 主循环 tick 为 20 ms。改驱动后必须检查帧率、触摸方向、旋钮方向和按键手感，不能仅依据编译成功验收。

## 4. 固件平台与锁定版本

| 组件 | 当前版本或约束 | 配置位置 |
|---|---|---|
| ESP-IDF | 要求 ≥5.5；实际使用 **ESP-IDF 5.5.4** | `main/idf_component.yml`、`dependencies.lock` |
| BSP | `viewesmart/bsp_knob_15_md50et`；锁定 **BSP 1.0.3** | `main/idf_component.yml`、`dependencies.lock` |
| LVGL | 锁定 **LVGL 8.4.0** | `main/idf_component.yml`、`dependencies.lock` |
| LVGL adapter | `esp_lvgl_adapter` 0.6.4 | `dependencies.lock` |
| 显示驱动 | `esp_lcd_co5300` 2.2.0 | `dependencies.lock` |
| 触摸驱动 | `esp_lcd_touch_cst820` 1.0.3 | `dependencies.lock` |
| 旋钮/按键 | `espressif/knob` 1.1.0、`espressif/button` 4.2.3 | `dependencies.lock` |

升级依赖后应更新锁文件并重新执行全部测试、构建和真机验证。不要手工编辑 `dependencies.lock` 冒充已验证升级。

## 5. Flash 与分区要求

当前 `partitions.csv`：

| 分区 | 偏移 | 大小 |
|---|---:|---:|
| NVS | `0x9000` | `0xF000`（60 KB） |
| phy_init | `0x18000` | `0x1000` |
| factory 应用 | `0x20000` | `8M` |

当前**无 OTA** 分区。8 MB factory 是本项目的字库和应用布局，不是厂商示例分区的直接复制。改小 Flash 或应用分区可能导致构建失败；改 NVS 地址或大小可能破坏已有方案与设置。

烧录前必须读取并校验完整 16 MB Flash。默认不擦除 NVS，不把 `erase-flash` 当作修复手段。任何整片回滚、NVS 擦除或分区迁移都应作为独立操作明确授权和验证。

## 6. 硬件改动 → 模块修改对照表

| 要修改的硬件或能力 | 需要修改/检查的位置 | 不应被绕过的边界 |
|---|---|---|
| 更换同功能 BSP 版本 | `main/idf_component.yml`；由 IDF 更新 `dependencies.lock`；核对 BSP 引脚和 API | 不直接修改生成目录 `managed_components/` |
| 更换显示控制器或 QSPI 接线 | BSP/驱动依赖与项目自有显示适配；`main/main.c` 的 BSP 初始化；`sdkconfig.defaults` 的颜色格式 | 协议、Actions 和 Recipe Store 不应包含显示寄存器逻辑 |
| 改分辨率、圆屏尺寸或安全区 | `components/ui_view/` 中的尺寸、布局和字体绑定；更新 `tools/test_ui_view.py` | 不让 LVGL View 自行推导业务状态 |
| 更换触摸控制器 | BSP/触摸驱动及 `main/main.c` 初始化；检查触摸坐标方向 | 只有手势分类或交互规则变化时才改 `components/input_mapper/` |
| 改旋钮/按键引脚或输入器件 | BSP 引脚和输入驱动；必要时调整 `main/main.c` 回调接线 | `components/input_mapper/` 负责输入语义，不应写入 GPIO 寄存器 |
| 改短按、长按或手势规则 | `components/input_mapper/` 和对应主机测试；页面行为在 `components/ui_controller/` | 运行页触摸仍不能停止，安全长按规则不能被视图绕过 |
| 改 Flash 容量或 PSRAM 类型 | `sdkconfig.defaults.esp32s3`、`sdkconfig.defaults`；检查 `main/main.c` 的 PSRAM 分配 | 未验证的容量不得写成支持；必须重新备份和真机验证 |
| 改 Flash 分区或 NVS 布局 | `partitions.csv`、`tools/test_partitions.py`；必要时设计显式数据迁移 | 不自动擦除 NVS，不用整组覆盖伪装迁移 |
| 切换真实 BLE / 演示后端 | 能力入口为 `components/grinder_device/include/grinder_device.h`；正常路径由 `components/nimble_transport/`、`components/grinder_session/`、`components/crystal_device/` 和 `components/app_runtime/` 组成；仅显式演示配置使用 `components/demo_device/` | `components/actions/` 的安全语义不变；UI 不直接发 GATT 写；GATT 写成功不等于机械完成 |
| 修改 CRYSTAL 帧编解码 | `components/crystal_proto/` 及协议测试向量 | 保持纯 C、无 IDF 依赖；未知 `SYS_STATE` 不得当作空闲 |
| 改页面行为但硬件不变 | `components/ui_controller/`、`components/actions/` 及主机测试 | `components/ui_view/` 只绑定 ViewData |
| 新增界面语言或文案 | `components/i18n/lang/zh.txt`、`en.txt` 和字库生成输入 | 双语 key 集合必须一致；渲染不读取文件 |

换屏或换输入器件通常不应需要修改 `components/actions/`、`components/ui_controller/` 的业务规则或 `components/crystal_proto/`。如果必须修改，应先说明硬件差异为什么会改变领域行为，而不是把底层适配混入这些模块。

## 7. 磨豆机与网络边界

- 正常 `app_runtime` 构造真实 `grinder_session` + `crystal_device` + NimBLE Central；只有显式演示配置才构造 `demo_device` 和 5 秒 Active 时序。
- 真实 BLE 已实现扫描、人工配对、GATT 发现、通知、主动读取及受控业务写；模拟器联合验收和真实磨豆机控制尚未执行，均不得写成已验证。
- 真实后端必须先通过模拟器验收，再安排真实磨豆机验证。被其他 central 占用时提示断开，不自动抢连。
- 启动只允许协议规定的智能启动写值，停止只允许协议规定的停止写值；停止不得称为急停。
- HTTP 只接收方案和提供只读状态，网络永远不能启动、停止或写磨豆机参数。
- Recipe Run 进行中整组同步必须拒绝；同步语义是无条件整组覆盖、一次性拷贝。

## 8. 验证状态

| 项目 | 当前状态 |
|---|---|
| 纯 C 协议、设备行为、存储、UI Controller | 有 macOS 主机测试；通过不等于真实磨豆机验证 |
| 当前圆屏 UI、交互和 Source Han Sans/JetBrains Mono 字库 | 已在 VIEWE 设备上迭代并完成本轮真机 review |
| 多步骤保存、所有手势和所有页面的完整组合 | 未单独执行的项目仍标为未经真机验证 |
| 真实 BLE、多 central、断链和真实机械启停 | 已有实现与主机测试；模拟器联合验收未执行，未经真机验证 |
| HTTP 方案推送和只读状态联机 | 未实现、未经真机验证 |
| 外形尺寸、安装孔、功耗、供电电流 | 规格书数值尚未核读，不声称已验证 |

## 9. 厂商权威资料索引

厂商仓库：

`https://gitee.com/VIEWESMART/UEDX46460015-MD50ESP32-1.5inch-Touch-Knob-Display`

需要进一步确认机械或电气参数时，使用该仓库中的原始资料：

- `datasheet/UEDX46460015-MD50ET V2.0 SPEC.pdf`：产品规格书。
- `schematic/UEDX46460015-MD50ET SCH.V2.0_00.png`：原理图。
- `2D drawings/UEDX46460015-MD50E.dwg`：2D 图纸。
- `datasheet/` 中的 CO5300、CST820、编码器和轻触开关数据手册。

厂商仓库提供 Arduino/PlatformIO 示例，但本项目使用 ESP-IDF + BSP + LVGL 8，不把另一套软件栈的依赖或验证结果混入本项目。
