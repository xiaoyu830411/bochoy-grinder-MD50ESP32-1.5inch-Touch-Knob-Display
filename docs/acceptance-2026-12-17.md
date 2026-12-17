# 2026-12-17 数值编辑旋转频闪实板验收记录

## 1. 范围与固件身份

本轮验收的是 VIEWE UEDX46460015-MD50ET 实板上的 **v0.9 + 验收当时未提交的 Reference Dose、旋转加速与数值编辑频闪修复补丁**。基线提交为 `41fd457`，`version.txt` 和固件应用版本仍为 `0.9`。

烧录和实板 review 发生时，这些补丁尚未提交或发布。本记录只确认数值编辑页旋转调值的频闪问题，不表示同工作树中的其他功能均已通过实板验收。

验收固件为 `build/bochoy_grinder_gateway.bin`：

| 项目 | 结果 |
|---|---|
| 大小 | 8,723,072 字节（`0x851a80`） |
| SHA-256 | `dfeb32106d3fdd74fdaa8d8be9792ad86dfb645f7d85061a86aff5ba74fe082e` |
| 分区余量 | `0x3ae580` 字节（31%） |

## 2. 主机回归与目标构建

实际执行：

```sh
tests/host/run_tests.sh
```

完整脚本退出码为 0。其中包括：

```text
PASS ui_controller: 1350 assertions
PASS ui_view: 23 assertions
PASS i18n: 269 assertions
PASS check_i18n: fixtures and runtime packs
```

`check_i18n` 输出中的语言 key 集合不同和英文包格式错误来自负例 fixture；脚本最终通过，不是本轮回归失败。

实际执行：

```sh
. "$HOME/esp/esp-idf/export.sh" && idf.py build
```

结果为 `Project build complete.`，生成上述固件。`git diff --check` 退出码为 0。

## 3. 完整备份与烧录

原串口 `/dev/cu.usbmodem1101` 已不存在。重新枚举后，唯一 USB 串口为 `/dev/cu.usbmodem21101`；`flash_id` 确认设备为 ESP32-S3，Flash 为 16 MB。

烧录前重新执行完整备份：

```sh
python -m esptool --chip esp32s3 \
  --port /dev/cu.usbmodem21101 --baud 921600 \
  read_flash 0 0x1000000 \
  backups/flash-16mb-20261217-143529.bin
```

读取退出码为 0：

```text
Read 16777216 bytes at 0x00000000 in 215.6 seconds (622.4 kbit/s)...
Hard resetting via RTS pin...
```

备份校验：

| 项目 | 结果 |
|---|---|
| 备份 | `backups/flash-16mb-20261217-143529.bin` |
| 大小 | 16,777,216 字节 |
| SHA-256 | `b37b85d33e26b71bd6cdc971635f40b2d2503b958077cf7063b2158d01315297` |
| 校验文件 | `backups/flash-16mb-20261217-143529.bin.sha256` |
| 二次校验 | `shasum -a 256 -c` 输出 `OK` |

备份成功并校验后才实际执行：

```sh
idf.py -p /dev/cu.usbmodem21101 flash
```

Bootloader、应用和分区表均输出 `Hash of data verified`，随后输出 `Hard resetting via RTS pin...` 和 `Done`。没有整片擦除 Flash，没有主动擦除 NVS。

## 4. 实板 review 结果

用户在本次烧录后的实板 review 中确认数值编辑旋转频闪问题通过，并同意只把实际检查过的项目记为通过。

因此，本轮通过范围仅为：

- 数值编辑页旋转调值时的数字显示与频闪主观交互 review。

主机测试另外覆盖了旋转后稳定显示 1 秒、从可见相位恢复 500 ms 闪烁、连续旋转重新计时、边界钳位旋转、退出重进状态清理，以及数值和联动字段变化时的 Label 原位更新；这些主机断言不冒充实板仪器时序测量或帧率测量。

## 5. 未覆盖项目

以下项目不得由本次 review 推断为通过：

- 旋转加速各档位的实板手感，以及队列积压下双时间路由的实板表现。
- NVS 旧配方格式升级到 v2 时的实板重播和 Wi-Fi、语言、配对设置保留。
- HTTP `referenceDoseGrams` 的 0.1 g 网格与错误请求的实板联合验证。
- 全部页面的视觉、动画、输入反馈、帧率和中英双语完整验收。
- 真实磨豆机的机械启停、刀盘调整和多 central 占用行为。

## 6. 本地证据索引

构建和备份目录不纳入版本控制；以下路径是本轮本机证据，不表示已发布：

- `build/log/idf_py_stdout_output_83213`
- `build/log/idf_py_stdout_output_17657`
- `backups/flash-16mb-20261217-143529.bin`
- `backups/flash-16mb-20261217-143529.bin.sha256`
