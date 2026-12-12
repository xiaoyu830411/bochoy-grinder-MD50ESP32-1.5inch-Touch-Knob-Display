# 实现计划 · Bochoy Gateway v1

共识见对话记录与 `CONTEXT.md`；规则见 `CLAUDE.md`。**全程 TDD 红绿：先写测试并看到断言失败，再写最小实现。**

## 当前状态

- BLE-A/B 的真实 NimBLE Central、配对 Session、参数同步、智能启动和停止已实现，并有纯 C 主机测试和 ESP-IDF 构建覆盖。
- 正常固件默认真实 BLE；`demo_device` 只在显式 `CONFIG_APP_USE_DEMO_DEVICE=y` 时使用。
- 模拟器联合验收已通过（2026-12-08）：绑定、两轮参数同步、连续 200 秒和人为断开后的自动重连均符合预期；真实磨豆机控制仍未经真机验证。
- M3 的 Wi-Fi、HTTP、mDNS、发现广播与参考推送工具已实现，并有主机契约测试和 ESP-IDF 构建覆盖。2026-12-09 完成一次实板配网与只读 HTTP/mDNS 检查；2026-12-12 使用 **v0.9 + 验收当时未提交的诊断与启动顺序修复**固件完成 200 秒 BLE、两次本机同步、Android 广播核对及 30 分钟 Wi-Fi STA + BLE E57C + 广播联合运行，360 次周期请求 p95=435.061 ms，100 次顺序请求 p95=308.631 ms，60/60 堆样本无持续下降。详见[验收记录](acceptance-2026-12-12.md)。
- 当前源码已包含上述修复，版本号保持 0.9；原始 v0.9 本地构建二进制不包含这些修复。M3-E 的实际推送、整组覆盖、400/413/503 与联合验收已完成，并已恢复原方案数据；其余配网异常路径仍待验收，OTA 尚未实现。

## 架构（ADR 0003：依赖只向下；每种入口各有 Controller）

```
LVGL View（纯绘制零逻辑）                HTTP 请求/响应
      ▲ ui_controller                        │ http_controller
      │ 手势→Action；状态→视图模型           │ 路由/JSON→Action；结果→状态码/错误体
      └──────────────► Actions ◄─────────────┘
                  （行为：验证、同步/启动/停止、Recipe Run、忙拒；不知输入来源）
                          │ 只调抽象指令，不见寄存器名/命令字/UUID
                  grinder_device.h（能力：snapshot/set_params/start/stop/on_event）
                          │ 函数指针表 + ctx，编译期选定实现
                  crystal_device.c（能力适配、事件发布）
                    + grinder_session（配对/连接/串行控制纯 C 状态机）
                    + nimble_transport（NimBLE 事件队列与 GATT 传输）
                    + crystal_proto（纯函数编解码）
                  fake_device.c / demo_device.c（测试接缝与显式演示后端）

存储：recipe_store（NVS：20 持久 + 1 自由 + 选中项 + 凭据/绑定）
网络：esp_wifi_gateway + esp_http_gateway + esp_mdns_gateway
发现：gateway_discovery + nimble_transport（不可连接 legacy 广播 + Service Data IP）
```

## 模块与 TDD 顺序

| # | 模块 | 内容 | 测试（macOS 主机，纯 C） |
|---|---|---|---|
| 1 | `crystal_proto` | 6 个 UUID、uint16 大端编解码、范围校验、命令常量 | 协议 §13 测试向量逐条；错误长度/越界 |
| 2 | `grinder_device` + `fake_device` | 能力接口（snapshot/set_params/start/stop/on_event、范围声明）与内存模拟实现 | fake 行为契约：事件、忙碌、断连注入 |
| 3 | `recipe_store` | Recipe/Step 模型、校验（1–5 步、名称长度、数值范围）、NVS 读写、选中项恢复、整组覆盖 | 校验矩阵；覆盖语义；重启恢复；自由预设 |
| 4 | `actions`（含 playback） | 同步/启动/停止、Recipe Run 状态机、步骤交接、忙拒、选中/停稳比较 | 状态机全迁移表（基于 fake_device）；刀盘调整 vs 研磨；503 规则 |
| 5 | `crystal_device` + `grinder_session` + `nimble_transport` | CRYSTAL 能力适配、人工配对、串行参数写与启停、状态映射、NimBLE Central 传输、退避重连 | 编解码、状态机、写序和 runtime 集成主机测试；NimBLE 链路与占用行为用模拟器验收 |
| 6 | `i18n` | key=value 语言包加载（zh/en）、RAM 查表、缺 key 回退、`{n}` 占位替换、字库生成脚本 | 解析（注释/空行/坏行/转义）、回退链、占位替换、key 一致性校验 |
| 7 | `http_controller` | 路由、JSON 解析、结果→状态码/错误体（`status` / `recipes` / `recipes/temporary`） | 契约测试（fake Actions）：schema、503/400、覆盖语义、steps 1–5 |
| 8 | `esp_wifi_gateway` + `esp_http_gateway` + `esp_mdns_gateway` + `gateway_discovery` | SoftAP 配网（小页面）、HTTP、mDNS、IP 变化更新不可连接广播 | Controller/编码器主机测试、目标契约检查；实板联调验收 |
| 9 | `ui_controller` + LVGL View | 手势→Action、状态→视图模型；主页（颜色环）、编辑页（增删步骤 ≤5）、播放页、设置页（语言切换）；View 纯绘制 | Controller 主机测试（fake Actions）；View 真机手动验收 |
| 10 | OTA | `esp_https_ota` 或 HTTP 上传 | v1 末尾 |

## 模拟器验收（`../bochoy-grinder-emulator`，已构建）

基线：`bash Scripts/build.sh debug && bash Scripts/run.sh --web 127.0.0.1:8080`。

- `default.json`：连接初始化、全量读取、同步、智能启动/停止、单步与三明治播放。周期断连对照要求连续 3 分钟无既往约 32 秒一次的 `0x0213`，完成两次参数同步，并人为断开一次检查整个自动重连窗口的呈现与短按锁定。
- `delayed-apply.json`：刀盘调整 2 秒延迟下，“同步中/调整中”不计为研磨，等待真实回 0、回 0 后重新读取三项参数且全部一致才就绪。
- `notification-lab.json`：通知丢弃/重复/延迟下，6 秒未收到回 0 后主动读取 `SYS_STATE`，Active/Unknown 时每秒重读；最终回读兜底、不误判。
- `required-notify-off.json`：必需订阅失败 → 连接失败路径。
- `optional-notify-off.json`：可选订阅失败 → 降级继续。
- `stop-on-session-end.json` / 手动断开：断连提示、退避重连、重连后不自动写。
- `power off`：断连 UI；关机时 HTTP 同步仍可收。
- 503 规则：播放中推送被拒；非播放中（含磨豆机忙碌、断连、编辑中）推送成功。
- M3 网络：SoftAP 配网入口为 `http://192.168.8.1`；HTTP schema、覆盖、400/413/503、错误凭据保留和 STA 重连必须实测。BLE 已连接且广播开启时执行 100 次状态请求，目标 p95 < 500 ms，并完成 30 分钟 Wi-Fi + BLE + 广播联合运行；未执行不得写成通过。

## 里程碑

0. **M0 开发环境（先行）**：安装 ESP-IDF v5.5.4 + 工具链；构建并烧录厂商示例 `examples/ESP-IDF/UEDX46460015-MD50E-IDF`，验证屏/旋钮/触摸/BLE 与 BSP 拉取；建立本工程骨架（CMake、sdkconfig、分区表）。环境下载期间并行写 M1 主机测试（不依赖 IDF）。
1. **M1 协议+能力接口+存储+Actions+i18n**：模块 1–4、6 主机测试全绿（Actions 基于 fake_device）。
2. **M2 链路**：模块 5 的实现、主机测试、目标构建及本轮模拟器联合验收已完成；真实磨豆机控制仍未经真机验证。
3. **M3 网络**：模块 7–8、`tools/push_recipes.py` 推方案 + curl 验收。2026-12-12 已完成启动修复后的 BLE/广播/30 分钟联合运行、只读 HTTP 时延复测、实际方案推送、整组覆盖、原数据恢复及 400/413/503，M3-E 已完成；其余配网异常路径仍按本节清单待验收。
4. **M4 UI**：模块 9，真机屏幕与旋钮/触摸验收（中英双语各过一遍）。
5. **M5 OTA + 收尾**：模块 10；文档核对（真机未验证项保持标注）。

## 上游交付（不属本仓库实现，但本仓库提供契约）

- Decaid 新插件：读 KV `crystalGrinder/recipes` → mDNS/配置 IP → 整组推送，处理 503。
- iOS App：多步方案编辑 + 扫描发现 + 推送。
- 本仓库提供：`docs/api.md`、`tools/push_recipes.py`（参考实现 + 验收工具）。

## 环境准备（一次性）

安装 ESP-IDF ≥5.5（EIM 或手动），`idf.py set-target esp32s3`；首次构建拉取 BSP 与 LVGL；字库用 Node 字体转换工具生成（中文常用全集 + ASCII，新增文案后重新生成）。
