# ADR 0003：UI/API → Actions → 设备能力抽象 → 设备实现，行为与协议分离

**状态**：已接受（2026-12-05）

## 背景

固件要长期演进：CRYSTAL 协议可能扩展（新寄存器、新命令），未来也可能支持其他型号磨豆机。若行为逻辑（播放流程、同步时序）直接调用 CRYSTAL 协议细节，任何协议变化都会穿透整个固件。

## 决定

固件严格分四层，依赖只允许向下：

0. **Controller（每种入口各一）**：三职责——① 把输入（手势/HTTP 请求）翻译为 Action 调用（可编排多个）；② 把 Action 结果与存储数据组装成该页面/响应专属的 **ViewData**；③ 决定跳转到哪个 View（ui_controller 持有页面栈：主页/编辑/播放/设置）或输出什么响应（http_controller 的状态码与错误体）。**View 只收 ViewData 纯渲染，不读 Actions、不读 Store，无任何判断**；数据单向流动：事件 → Controller → Actions → Controller 重组 ViewData → View。Controller 使 UI/API 与 Actions 各自可独立主机测试（给定状态+事件 → 断言 Action 调用、ViewData、跳转）。
1. **UI / API**：LVGL 界面与 HTTP 端点，只做呈现与输入，调用 Action。
2. **Actions**：行为与流程——数据验证、同步/启动/停止、Recipe Run 状态机、步骤交接、Gateway Busy 规则。不知道协议知识，也不知道 UI；被旋钮屏与 HTTP 共用。
3. **设备能力抽象**（`grinder_device.h`）：`get_snapshot / set_params / start / stop / on_event` 等抽象指令，函数指针表 + ctx；能力接口声明设备数值范围，Actions 按能力验证而不写死 CRYSTAL 数字。
4. **设备实现**（`crystal_device` + `grinder_session` + `crystal_proto` + `nimble_transport`）：只有这一层知道寄存器名、命令字和 UUID；封装固定写序、安全时序（ADR 0002）、配对连接与状态映射（0/1/其他 → idle/active/unknown）。

## 理由

- “固定写序、刀盘调整上下文、回读校验”是 CRYSTAL 无应用层应答、非事务导致的**协议知识**，不属于行为层；只抽象到“通用寄存器读写”会让这些规则泄漏进 Actions，分离失效。
- v1 编译期唯一实现（CRYSTAL）；`fake_device.c` 作为第二实现服务主机测试，Actions 的全部流程测试不依赖 NimBLE 和真实链路（TDD 接缝）。
- 不做插件注册、动态加载；新型号 = 新增实现文件 + 构建时选择。

## 后果

- 协议扩展（新寄存器/命令）只改 `crystal_device.c` 与 `crystal_proto`；能力接口必要时才扩展。
- 支持新型号磨豆机 = 新实现文件，Actions/UI/HTTP 不动。
- 代价是多一层间接与接口维护；接口变更影响所有模块，需经评审。
