# Bochoy Grinder Gateway — 项目规则

## 铁律：TDD 红绿规则

**写任何代码之前，必须先写测试，严格遵守红绿循环：**

1. **红**：先写一个会失败的测试，运行并**亲眼看到它失败**（编译失败不算红，必须是断言失败；新功能先写最小可编译的骨架让它能跑到断言）。
2. **绿**：写**刚好够让测试通过**的最少实现，运行并看到它通过。
3. **重构**：在测试保持绿色的前提下清理代码。

- 禁止先写实现后补测试；禁止一次写多个未测试的行为。
- 每个测试只断言一个行为；测试名描述行为而非方法名。
- 协议编解码、写队列、状态机、方案播放的测试必须先于实现；`../bochoy-grinder-emulator/docs/PROTOCOL.md` §13 测试向量逐条对应一个测试。
- UI 层：状态与逻辑下沉到可测试的模型层先行 TDD；LVGL 视图本体只做绑定。

## 权威文档

- `CONTEXT.md` — 领域词汇表（Gateway / Local Panel / Recipe / Step / Free Recipe / Recipe Run / Gateway Busy / Recipe Sync）
- `docs/adr/` — 重大决策记录
- `docs/api.md` — HTTP 契约（上游 Decaid 插件与 iOS App 按此实现推送方）
- `../bochoy-grinder-emulator/docs/PROTOCOL.md` — BLE 协议权威
- `../bochoy-grinder-ios/docs/DECISIONS.md` §4 — BLE 安全语义（本仓库整体继承，见 ADR 0002）

## 安全边界（不得削弱）

- 启动只写 `BOOT_SIGN=3`（智能），停止只写 `BOOT_SIGN=4`；任何地方不得称“紧急停止”。
- `SYS_STATE` 未定义值 = 未知/待确认，禁止按空闲处理。
- HTTP 只收方案与只读状态；**网络永远不能控制磨豆机**（ADR 0001）。
- 同步 = 无条件整组覆盖、一次性拷贝；Recipe Run 进行中一律 503。
- 被其他 central 占用：提示断开，不自动抢连。

## 多语言（i18n）

- **所有界面文字必须引用 i18n key，禁止硬编码任何界面字符串**（中英文都一样）。
- 语言包：运行时加载的 UTF-8 `key=value` 文件（`zh.txt` 默认 / `en.txt`），启动或切换语言时解析进 RAM 查表；渲染只查表，禁止在渲染循环里读文件或解析。
- key 用点号分层小写 ASCII：`home.ready`、`edit.field.grind`、`common.confirm`；构建时校验两个语言文件 key 集合一致。
- 缺 key 回退：当前语言 → 英文 → 显示 key 本身。
- 字库只含中文常用全集 + ASCII（约 3755 汉字，1–2MB Flash）；新增文案后重新生成字库。
- 默认中文；设置页可切英文；选择存 NVS。
- API 的 `error` 字段是英文机器码，不翻译；方案名等用户内容原样显示，不翻译。

## 工程约束

- ESP-IDF ≥5.5 + `viewesmart/bsp_knob_15_md50et` + LVGL 8 + NimBLE。
- 协议编解码与状态机写成不依赖 IDF 的纯 C，在 macOS 上跑单元测试。
- **验收以模拟器为准**（`../bochoy-grinder-emulator`）；真机“待厂家确认”项标注“未经真机验证”，不得写成已验证。
- 不引入未经讨论的第三方依赖；不自行 commit、push；不操作用户已有的模拟器进程。
- 报告结果时列出实际运行的命令与真实输出；未执行的验收不得写成通过。
