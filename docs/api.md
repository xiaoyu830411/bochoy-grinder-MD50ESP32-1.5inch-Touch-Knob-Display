# Bochoy Gateway HTTP API · v1

网关是 HTTP 服务端；App / Decaid 插件是客户端。**无鉴权、明文 HTTP、短连接，仅限可信局域网**（ADR 0001）。所有端点前缀 `/api/v1`，JSON 均为 `Content-Type: application/json; charset=utf-8`。

## 发现

1. BLE 扫描：广播名 `BOCHOY-GW-XXXX`（XXXX = MAC 后 4 位大写 hex）。
2. 不可连接的 `ADV_NONCONN_IND` 广播包含 **Service Data**：16-bit 私有实验 UUID `0xFCB0`，携带 IPv4 地址 4 字节（网络序）+ 端口 2 字节（大端）。未配网/未连 WiFi 时省略该字段。
3. `GET /api/v1/status` 校验身份：`device == "bochoy-gw"` 且 `protocolVersion == 1`。
4. 绑定：存扫描框架的设备标识（Android = MAC；iOS = peripheral UUID）+ 当前 IP。IP 可能随 DHCP 变化，失效时重新扫描。
5. Decaid 等固定主机可用 mDNS：`http://bochoy-gw.local:8080`，或手动配置 IP。

## 数据模型

**Recipe**

| 字段 | 类型 | 约束 |
|---|---|---|
| `id` | string | 可选；客户端提供则原样保留，否则网关生成 |
| `source` | string | 可选；如 `"decaid"` / `"app"`，仅用于分组显示 |
| `name` | string | 必填，1–32 个 UTF-8 字符 |
| `steps` | Step[] | 必填，1–5 步，有序 |

**Step**

| 字段 | 类型 | 约束 |
|---|---|---|
| `label` | string | 可选，≤32 字符，如 `"细粉"` |
| `grindSetting` | int | 必填，0–1500（设备原生刻度） |
| `motorValue` | int | 必填，0–1500 |
| `feedValue` | int | 必填，0–150 |
| `referenceDoseGrams` | number | 可选，0.1–200.0 g，0.1 g 步进；未设置时省略 |

`referenceDoseGrams` 仅用于显示，不参与控制。接受数值等价的 `18`、`18.0`、`18.00`；只接受 0.1 g 整数倍。`16.55`、零、负数、超过 200.0、字符串、`null` 等均返回 400 `validation`，且不改变原方案。未设置时响应省略该字段，不发送 0。

容量：**持久组最多 20 个 Recipe + 1 个自由预设**。持久组与自由预设均持久化；重启后恢复全部方案与上次选中项。

## 端点

### `GET /api/v1/status`

200，完整快照：

```json
{
  "device": "bochoy-gw",
  "name": "BOCHOY-GW-E57C",
  "protocolVersion": 1,
  "firmware": "0.9",
  "busy": false,
  "activity": null,
  "grinder": {
    "connected": true,
    "name": "CRYSTAL-E57C",
    "address": "AA:BB:CC:DD:E5:7C",
    "sysState": 0,
    "servoAngle": 830,
    "tfAngle": 830,
    "mtRpm": 800,
    "xdRpm": 20
  },
  "recipes": { "persistentCount": 12, "maxPersistent": 20, "hasFree": true },
  "playback": null
}
```

播放中：`busy=true, activity="playback"`，`playback` 为 `{ "recipe": "三明治", "step": 2, "steps": 3, "phase": "running" | "await-next" | "syncing" }`。`grinder.connected=false` 时 `grinder` 内其余字段可为 null。`sysState` 非 0/1 原样上报（客户端不得按空闲处理）。

### `GET /api/v1/recipes`

200：`{ "recipes": [Recipe…], "free": Recipe | null }`。

### `PUT /api/v1/recipes`

**整组覆盖持久组**（无条件替换，无合并、无优先级）。Body：`{ "recipes": [Recipe…] }`，0–20 个（空数组 = 清空持久组）。

- 200：`{ "ok": true, "count": 12 }`
- 400：`{ "error": "validation", "details": "…" }`（字段缺失/越界/类型或精度不符）
- 400：`{ "error": "too_many", "max": 20 }`
- 503：`{ "error": "gateway_busy", "activity": "playback", "recipe": "三明治", "step": 2, "steps": 3 }`

### `PUT /api/v1/recipes/temporary`

覆盖**自由预设**（单个 Recipe，无数组包装）。成功/失败响应同上（`count` 恒为 1）。自由预设与其他预设地位相同：可选中、可编辑、可播放。

## 语义规则

- **同步永不触碰磨豆机**：成功路径只写本地存储，立刻响应；没有等待、没有事务、没有回滚。
- **503 的唯一条件是 Recipe Run 进行中**（从本机启动到完成/终止，含等待下一步；单步运行也算）。磨豆机忙、外部物理运行、BLE 断连、本机编辑中都**不影响**同步。
- 同步是一次性拷贝：之后网关与客户端的方案各自独立演化，互不追踪。
- 客户端应把 503 当作“稍后再试”，可自行退避重推；不要反复无间隔重试。
- 服务最多 2 个并发短连接，单请求 10 秒超时，JSON 请求体上限 64 KiB（65536 字节）。超限返回 413：`{ "error": "too_large", "maxBytes": 65536 }`。

## 参考推送工具

仓库提供仅使用 Python 标准库的 `tools/push_recipes.py`。输入文件是 UTF-8 JSON 对象，结构同 `PUT /api/v1/recipes` 的 Body：

```sh
python3 tools/push_recipes.py --host bochoy-gw.local recipes.json
# 也可使用手动配置的地址：
python3 tools/push_recipes.py --host 192.168.1.50 recipes.json
```

工具先请求 `/api/v1/status`，确认 `device == "bochoy-gw"` 且 `protocolVersion == 1`，再执行整组覆盖。HTTP 或网络错误会输出响应并非零退出，**不自动重试**；工具不扫描 BLE，也不提供任何磨豆机控制入口。

## 非目标（v1）

无控制端点（无 start/stop/参数写入）、无 SSE/WebSocket、无鉴权、无 HTTPS。
