# 2026-12-17 研磨度旋转步进实板验收记录

## 1. 范围与固件身份

本轮验收的是 VIEWE UEDX46460015-MD50ET 实板上的**研磨度旋转步进修改**。数值编辑态下，研磨度基础步进由 10 改为 1；既有旋转加速分别应用 1×、2×、5×、10×，因此目标调节量为每个 detent 1、2、5、10。

验收代码位于 `feat/numeric-edit-improvements` 分支，基线为 `main` 的 `41fd457`，此前已有 5 个本地提交，最新为 `4886963`。本次研磨度代码和测试在烧录、review 时尚未提交；`version.txt` 和固件应用版本仍为 `0.9`。

验收固件为 `build/bochoy_grinder_gateway.bin`：

| 项目 | 结果 |
|---|---|
| 大小 | 8,723,056 字节（`0x851a70`） |
| SHA-256 | `75f454d49dcc9d46d0b092fd959e19b7d9464a8fe8766b96134875ff143cef02` |
| 分区余量 | `0x3ae590` 字节（31%） |

## 2. 主机回归与目标构建

烧录前实际执行：

```sh
tests/host/run_tests.sh
```

完整脚本退出码为 0。其中包括：

```text
PASS app_runtime: 101 assertions
PASS ui_controller: 1361 assertions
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

主机测试验证了研磨度 1/2/5/10 的旋转调节量、边界钳位、倍率重置、累积 delta 不重复放大，以及既有闪烁、保存和导航行为。这些断言不是实板仪器测量，也不代替人工 review。

## 3. 完整备份与烧录

只读检查确认串口为 `/dev/cu.usbmodem21101`，没有进程占用；`flash_id` 确认设备为 ESP32-S3，Flash 为 16 MB，MAC 为 `3c:dc:75:62:01:ac`。

烧录前重新执行完整备份：

```sh
python -m esptool --chip esp32s3 \
  --port /dev/cu.usbmodem21101 --baud 921600 \
  read_flash 0 0x1000000 \
  backups/flash-16mb-20261217-181347.bin
```

读取退出码为 0：

```text
Read 16777216 bytes at 0x00000000 in 216.7 seconds (619.5 kbit/s)...
Hard resetting via RTS pin...
```

备份校验：

| 项目 | 结果 |
|---|---|
| 备份 | `backups/flash-16mb-20261217-181347.bin` |
| 大小 | 16,777,216 字节 |
| SHA-256 | `7662a9bf97481fdb27ef556e27b26e6f411a806a9d9c29195a212708fc9def6d` |
| 校验文件 | `backups/flash-16mb-20261217-181347.bin.sha256` |
| 二次校验 | `shasum -a 256 -c` 输出 `OK` |

备份成功并校验后才实际执行：

```sh
idf.py -p /dev/cu.usbmodem21101 flash
```

Bootloader、应用和分区表均输出 `Hash of data verified`，随后输出 `Hard resetting via RTS pin...` 和 `Done`。没有整片擦除 Flash，没有主动擦除 NVS。

## 4. 实板 review 结果

用户在本次烧录后的实板 review 中通过 `/grill-me` 明确输入“review 通过”，随后指示提交。

本轮通过范围仅为：

- **本次研磨度旋转步进修改的实板主观交互 review。**

该结论不表示用户逐档进行了仪器测量，也不把主机测试断言冒充为实板测量结果。

## 5. 未覆盖项目

以下项目不得由本次 review 推断为通过：

- 转数、下豆和 Reference Dose 的新一轮实板逐项验收。
- 研磨度边界、换向、连续旋转、保存和导航等未单独记录项目的实板逐项验收。
- NVS 配方格式升级、HTTP 0.1 g 契约、BLE 和 Gateway Busy 的实板联合验证。
- 全部页面的视觉、动画、输入反馈、帧率和中英双语完整验收。
- 真实磨豆机的机械启停、刀盘调整和多 central 占用行为。

## 6. 本地证据索引

构建和备份目录不纳入版本控制；以下路径是本轮本机证据，不表示已发布：

- `build/bochoy_grinder_gateway.bin`
- `backups/flash-16mb-20261217-181347.bin`
- `backups/flash-16mb-20261217-181347.bin.sha256`
