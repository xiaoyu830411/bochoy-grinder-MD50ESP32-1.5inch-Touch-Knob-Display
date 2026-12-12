# 2026-12-12 启动修复与联合验收记录

## 1. 范围与固件身份

本轮验证的是 VIEWE UEDX46460015-MD50ET 实板上的 **v0.9 + 验收当时未提交的周期堆诊断补丁 + 验收当时未提交的显示启动顺序修复**。基线提交为 `2e30efbd56218f6067395fdf22413f45300736f8`，`version.txt` 和固件应用版本仍为 `0.9`。

这不是原始 v0.9 本地构建二进制，也不表示修复在验收当时已经提交或发布。本轮验收没有提交、推送、打标签或创建 GitHub Release，没有整片擦除 Flash，没有主动擦除 NVS。

所有磨豆机交互均使用模拟器。GATT 写入和回读成功只证明协议链路行为，不证明真实磨豆机的机械启动、停止或刀盘动作；真实磨豆机控制仍未经真机验证。

## 2. 启动 DMA 失败、修复与烧录

### 首次诊断固件：不通过

首次 0.9 诊断固件在启动约 3.1 秒时各出现 8 次：

```text
Failed to allocate priv TX buffer
Draw bitmap failed: ESP_ERR_NO_MEM
```

根据预先约定的硬失败标准，该轮不通过，未开始 30 分钟计时。证据为 `build/acceptance/serial-joint-20261211-1804.log`，SHA-256：

```text
70ddc7790f6b18853c0c6b636357363d3be257a143cfe03c118efeaace687a95
```

源码核对得到的根因：首次全屏为 472×466，BSP 默认 LVGL 缓冲高度为 60 行，因此分为 8 个刷新区域；每个 60 行 PSRAM 缓冲为 56,640 字节，SPI 首块需要 32,768 字节连续内部 DMA RAM，而 BLE/Wi-Fi 初始化后最大连续块只有 31,744 字节。

按 TDD 红绿规则先新增启动顺序契约，看到断言失败 `7243 not less than 5160`，再将 BSP 与 staging 初始化移到 NimBLE/Wi-Fi 之前。未修改 `managed_components/`。完整主机回归随后通过。

### 新备份与修复固件

烧录前重新完成完整备份：

| 项目 | 结果 |
|---|---|
| 备份 | `backups/flash-16mb-20261211-201622.bin` |
| 大小 | 16,777,216 字节 |
| SHA-256 | `a2304a907f7c15a0bb054f9bc4f554f931b20cba522ecf37a73f0a60a9114399` |
| 读取输出 | `Read 16777216 bytes ... in 1474.3 seconds` |

烧录 `build/acceptance-startup-fix` 后，bootloader、分区表和应用三部分均输出 `Hash of data verified`。应用为 `build/acceptance-startup-fix/bochoy_grinder_gateway.bin`：

| 项目 | 结果 |
|---|---|
| 大小 | 8,722,880 字节（`0x8519c0`） |
| SHA-256 | `c5da7253a3684cfe4bc837af4e3692272e40488658df2d3de572a7e5fa553e3d` |
| 分区余量 | 31% |

修复后的实板启动日志：

```text
boot_before_staging: free=158867 largest=90112 minimum=145043
boot_after_staging: free=158867 largest=90112 minimum=145043
sta ip: 192.168.5.90
```

最大连续内部 DMA 块由失败时的 31,744 字节提升到 90,112 字节，原来的 8 次分配错误没有再出现。BLE、Wi-Fi、HTTP、mDNS 和 30 秒周期堆日志均启动。

## 3. BLE、同步与广播

### 连续 200 秒：通过

目标为独立启动的 `CRYSTAL-A1B2`，窗口为 `2026-12-12T02:47:57Z–02:51:17Z`。起止快照保持同一个 central `recordID=CF23C842-9B80-443E-B19A-C5BE6658C14B`，`MT_RPM`、`XD_RPM`、`SYS_STATE`、`SERVO_ANGLE`、`TF_ANGLE` 五个订阅均保留，窗口内没有断连或重新订阅事件。

证据：

- `build/acceptance-startup-fix/ble-200s-start.json`
- `build/acceptance-startup-fix/ble-200s-end.json`

### 两次本机参数同步：通过

用户在 Local Panel 发起同步，A1B2 日志记录：

| 次序 | 写序与值 | Idle 后回读 |
|---|---|---|
| 第一次 | `TF_ANGLE=800 → BOOT_SIGN=5 → MT_RPM=260 → XD_RPM=8` | `SERVO_ANGLE=800 / MT_RPM=260 / XD_RPM=8` |
| 第二次 | `TF_ANGLE=680 → BOOT_SIGN=5 → MT_RPM=800 → XD_RPM=20` | `SERVO_ANGLE=680 / MT_RPM=800 / XD_RPM=20` |

该日志中的 `BOOT_SIGN` 写值只有两次 `5`，没有 `3`，因此同步后没有自动启动。这里只验收模拟器协议行为，未启动真实磨豆机。

证据：`../bochoy-grinder-emulator/Logs/joint-acceptance-20261211-201622.jsonl`。

### Android 广播核对：通过

用户用 Android 实测并确认一致：

- 名称：`BOCHOY-GW-01AC`
- 类型：`ADV_NONCONN_IND`
- Service Data UUID：`0xFCB0`
- Service Data：`C0 A8 05 5A 1F 90`

完整 29 字节广播负载：

```text
02 01 06 0F 09 42 4F 43 48 4F 59 2D 47 57 2D 30 31 41 43 09 16 B0 FC C0 A8 05 5A 1F 90
```

### 断连重连：本轮不重复判定

本轮曾关闭 A1B2，但两个模拟器实例在同一台 Mac 上共用 BLE 地址，长时间关闭后网关读到了原有 `CRYSTAL-E57C` 的参数。该跨实例结果不计为新的重连通过，也不据此判定固件失败。

用户明确说明此前已经验证且本轮无需重复。故本轮沿用 2026-12-08 单实例 E57C、约 7 秒断电恢复的重连验收结果；没有操作或停止用户原有 E57C 进程。

## 4. 30 分钟 Wi-Fi STA + BLE + 广播联合运行：通过

实际目标为用户原有 `CRYSTAL-E57C`，不是 A1B2。轮询开始标记为 `2026-12-12T03:35:55Z`，首末样本分别为 `03:35:56.036914Z` 和 `04:05:50.801738Z`。

起止 E57C 快照保持同一 central `recordID=F1B6462C-3328-4B63-96B4-FAEAB7C2F9EA`，五个订阅均保留。运行期间 BLE 连接、只读 LAN HTTP 和发现广播同时工作。

实际执行：

```sh
python3 tools/poll_status.py \
  --host 192.168.5.90 --interval 5 --duration 1800 \
  > build/acceptance-startup-fix/http-30min-20261212.jsonl
```

结果：

```text
requests=360 ok=360 errors=0 connected=360
min=50.947 median=199.134 p95=435.061 max=1743.369 mean=248.510561
```

p95 使用 nearest-rank，达到本项 p95 < 500 ms 的目标；最大尾延迟 1,743.369 ms 如实保留。

### 100 次顺序只读请求：通过

实际执行：

```sh
python3 tools/poll_status.py \
  --host 192.168.5.90 --count 100 \
  > build/acceptance-startup-fix/http-100-sequential-20261212.jsonl
```

结果：

```text
requests=100 ok=100 errors=0 connected=100
min=95.247 median=192.432 p95=308.631 max=523.984 mean=196.176740
```

两次测量均只发送 `GET /api/v1/status`，没有 HTTP 方案覆盖或磨豆机控制请求。

### 堆趋势与硬失败检查

周期日志以相邻的 `free/largest/minimum` 行和紧随其后的 `internal_free/psram_free` 行配对，允许两行时间戳相差少量毫秒；不能要求两个时间戳完全相等。30 分钟窗口内得到 **60/60** 个完整样本，没有超过 35 秒的采样间隔。前 5 分钟预热，比较 5–10 分钟与 25–30 分钟各 10 个样本的中位数：

| 指标 | 基线中位数 | 末段中位数 | 变化 | 窗口最小值 |
|---|---:|---:|---:|---:|
| DMA free | 66,831 | 66,831 | 0.000% | 65,043 |
| internal free | 74,619 | 74,619 | 0.000% | 72,767 |
| PSRAM free | 8,133,384 | 8,133,384 | 0.000% | 8,133,384 |

uptime `54155055` 出现一次 DMA free 65,043、internal free 72,767 的瞬时值，下一周期恢复，PSRAM 不变；它不是持续下降。最终串口日志中 `Failed to allocate priv TX buffer`、`ESP_ERR_NO_MEM`、崩溃/看门狗匹配均为 0。

最终串口证据为 `build/acceptance-startup-fix/serial-startup-fix.log`，SHA-256：

```text
70c3533bb0176cd79bd11863bffd618f4d9931426aaacd563724612b54e763d9
```

## 5. 未覆盖项目

以下项目不得由上述结果推断为通过：

- 真实磨豆机的机械启停、刀盘调整和多 central 占用行为。
- 网页扫描/选择交互、captive 自动弹窗差异、失败重试、取消/超时和 STA 重连的完整验收。
- 全部页面的视觉、动画、输入反馈与帧率验收。
- OTA。

第 7、8 节记录的 M3-E 实际推送、整组覆盖、400/413/503 与联合运行均有实测结果；这些结果不扩大为整个 M3 网络、全部 UI 或真实机械验证完成。

## 6. 本地证据索引

构建目录和备份目录不纳入版本控制；以下路径是本轮本机证据，不表示已发布：

- `build/acceptance-startup-fix/serial-startup-fix.log`
- `build/acceptance-startup-fix/joint-30min-start.txt`
- `build/acceptance-startup-fix/joint-30min-ble-start.json`
- `build/acceptance-startup-fix/joint-30min-ble-end.json`
- `build/acceptance-startup-fix/http-30min-20261212.jsonl`
- `build/acceptance-startup-fix/http-100-sequential-20261212.jsonl`
- `build/acceptance-startup-fix/ble-200s-start.json`
- `build/acceptance-startup-fix/ble-200s-end.json`
- `backups/flash-16mb-20261211-201622.bin`
- `backups/flash-16mb-20261211-201622.bin.sha256`
- `backups/flash-16mb-20261211-201622.read.log`

## 7. M3-E 实际方案推送、整组覆盖与恢复

后续获得用户对这一次“20 条替换 20 条、验证后恢复”的明确授权。测试前只读保存 `build/m3e-20261212/recipes-before.json`：20 条均为项目播种的 `prototype` 示例，自由方案为“自由研磨”。原始文件 SHA-256：

```text
1f0978aeedb7a3f2b37572796000df01455e06c86f1ae1eee5e39bcf288c0d16
```

为保持本机选中索引有效，验收组仍为 20 条；只替换每条的 `id/source/name`，保留原步骤参数。选中项按索引保存的实现见 `components/recipe_store/recipe_store.c`。实际执行参考工具：

```sh
python3 tools/push_recipes.py \
  --host 192.168.5.90 build/m3e-20261212/recipes-m3e-test.json
```

真实输出：

```text
{"ok":true,"count":20}
```

回读 `GET /api/v1/recipes` 的结果：

```text
count=20
exact_group=True
all_acceptance_ids=True
old_ids_absent=True
free_unchanged=True
```

这证明持久组被整组替换而非合并，自由方案未改变。随后使用只含原始 `recipes` 数组的 `recipes-restore.json` 再次运行参考工具，真实输出同样为 `{"ok":true,"count":20}`。恢复后的检查：

```text
original_group=True
original_free=True
persistent_count=20
grinder_snapshot_unchanged=True
busy=False activity=None
```

`recipes-after-restore.json` 与 `recipes-before.json` 的 SHA-256 完全相同；恢复前后状态快照文件的 SHA-256 也完全相同：

```text
1f0978aeedb7a3f2b37572796000df01455e06c86f1ae1eee5e39bcf288c0d16  recipes-before.json / recipes-after-restore.json
d99ce2753621f71fe9e0c7029b97ea06c2efdd97e95ec5abc90deda7a6cc09c9  status-before.json / status-after-restore.json
```

本项只证明 HTTP Recipe Sync 和本地持久组行为，不控制磨豆机。400/413/503 异常路径结果见第 8 节。

## 8. M3-E 400/413/503 异常路径

### 400 与 413：通过

通过本会话 `!` 前缀直接执行本地验收脚本：

```sh
python3 build/m3e-20261212/run_negative_acceptance.py
```

脚本只发送预期被拒绝的请求，真实输出为：

```text
too_large_request_bytes=70027
malformed: curl_exit=0 http=400
malformed: body={"error": "validation", "details": "expected a recipes array"}
invalid-range: curl_exit=0 http=400
invalid-range: body={"error": "validation", "details": "recipe validation failed"}
too-many: curl_exit=0 http=400
too-many: body={"error": "too_many", "max": 20}
too-large: curl_exit=0 http=413
too-large: body={"error": "too_large", "maxBytes": 65536}
readback: curl_exit=0
group_and_free_unchanged=True
RESULT=PASS
```

覆盖了畸形 JSON、越界参数、21 条持久方案和 70,027 字节请求体。拒绝后回读证明持久组和自由方案均未改变。

### Recipe Run 中 503：通过

用户在本机选择“三明治”，完成同步并启动第一步；进入下一步等待确认后执行带状态守卫的脚本：

```sh
python3 build/m3e-20261212/run_busy_acceptance.py
```

脚本只有检测到 `busy=true、activity=playback、phase=await-next` 才发送一次 PUT，否则不写。真实输出：

```text
before: busy=True activity=playback phase=await-next recipe='三明治' step=2/3
busy_push: curl_exit=0 http=503
busy_push: body={"error": "gateway_busy", "activity": "playback", "recipe": "三明治", "step": 2, "steps": 3}
group_and_free_unchanged=True
RESULT=PASS
```

这证明 Recipe Run 等待后续步骤时仍拒绝整组覆盖，且拒绝请求没有改变持久组或自由方案。随后用户在本机长按终止 Recipe Run，只读状态确认为 `busy=false、activity=null、playback=null`。启动和终止均来自 Local Panel，不是 HTTP 控制；运行目标仍为模拟器，不属于真实机械验收。

证据位于 `build/m3e-20261212/`，包括各请求/响应 JSON、前后方案快照、`status-before-503.json`、`status-after-503.json`、`status-after-run-end.json`、`recipes-final.json` 和两份验收脚本。最终 `recipes-final.json` 与原始备份 SHA-256 相同，`status-after-run-end.json` 记录 `busy=false、activity=null、playback=null`。至此，本记录范围内的 M3-E 推送、整组覆盖、400/413/503 与联合运行均已完成；第 5 节未覆盖项目仍保持待办。

## 9. 最终回归

实际执行：

```sh
tests/host/run_tests.sh
git diff --check
```

主机全量回归最终通过，包括 `actions: 406 assertions`、`http_controller: 295 assertions`、`provisioning_controller: 118 assertions`、`app_runtime: 75 assertions`、`ui_controller: 1173 assertions`、`i18n: 269 assertions` 和 `PASS check_i18n: fixtures and runtime packs`。`git diff --check` 无输出、退出码为 0。未再次烧录、提交或推送。
