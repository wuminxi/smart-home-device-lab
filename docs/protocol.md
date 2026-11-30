# 通信协议说明（SH-Line v1）

通信方式：TCP 长连接，默认 `127.0.0.1:9527`。
帧格式：**一行一条 JSON，以 `\n` 结束**。这样接收端用 `QTcpSocket::canReadLine()` 即可分帧，不需要自己处理粘包。

## 公共字段

| 字段 | 类型 | 说明 |
| --- | --- | --- |
| `v` | int | 协议版本，固定 1 |
| `type` | string | 报文类型：register / telemetry / heartbeat / control / ack / error |
| `device_id` | string | 设备标识，全局唯一 |
| `seq` | int64 | 序号，设备上行自增；下行由监控端分配 |
| `ts` | int64 | 毫秒时间戳 |
| `payload` | object | 业务载荷，结构随 type 变化 |

## 报文类型

### 1. register（设备 → 监控端）

设备注册/接入时发送，客户端连上后设备侧会把全部设备的注册信息推一遍。

```json
{"v":1,"type":"register","device_id":"light-01","seq":1,"ts":1732990000000,
 "payload":{"dev_type":"light","name":"客厅主灯","room":"客厅"}}
```

`dev_type` 取值共 19 种，完整清单与指标/量程见 `common/devicespec.cpp`：`light`（灯具）、`curtain`（窗帘）、`sensor`（温湿度传感器）、`aircon`（空调）、`plug`（插座）、`fan`（风扇）、`lock`（门锁）、`tv`（电视机）、`speaker`（音响）、`washer`（洗衣机）、`waterdispenser`（饮水机）、`airpurifier`（空气净化器）、`heater`（浴霸）、`toilet`（智能马桶）、`coffee`（咖啡机）、`dishwasher`（洗碗机）、`dryingrack`（电动晾衣架）、`purifier`（净水器）、`projector`（投影仪）。

### 2. telemetry（设备 → 监控端）

周期上报当前状态，周期 1–60 秒可配。

```json
{"v":1,"type":"telemetry","device_id":"light-01","seq":9,"ts":1732990016000,
 "payload":{"power":1,"brightness":58}}
```

各类型的 payload：

| dev_type | 字段 | 范围 |
| --- | --- | --- |
| light | `power`(0/1)、`brightness`(0–100) | |
| curtain | `position`(0–100)、`moving`(0/1) | |
| sensor | `temperature`(℃)、`humidity`(%) | 5–45 ℃、20–90 % |
| aircon | `power`(0/1)、`target_temp`(16–30)、`mode`(制冷/制热)、`room_temp`(℃) | |
| plug | `power`(0/1)、`watt`(0–3000) | 关机时 `watt=0` |
| fan | `power`(0/1)、`speed`(0–100) | 关机时 `speed=0` |
| lock | `locked`(0/1)、`battery`(0–100) | |
| tv / speaker | `power`(0/1)、`volume`(0–100) | 关机时 `volume=0` |
| washer / dishwasher | `power`(0/1)、`progress`(0–100) | 关机时 `progress=0` |
| waterdispenser | `power`(0/1)、`temperature`(40–100 ℃) | |
| airpurifier | `power`(0/1)、`speed`(0–100)、`pm25`(μg/m³) | 风速越高 PM2.5 越低 |
| heater / toilet / coffee | `power`(0/1)、`temperature` / `seat_temp`(℃) | 浴霸 25–45、马桶 30–40、咖啡机 80–96 |
| dryingrack | `position`(0–100)、`moving`(0/1) | |
| purifier | `power`(0/1)、`tds`(0–500) | 出水纯净度，越低越好 |
| projector | `power`(0/1)、`brightness`(0–100) | |

### 3. heartbeat（设备 → 监控端）

固定 3 秒一次，用于在线状态判定。

```json
{"v":1,"type":"heartbeat","device_id":"light-01","seq":10,"ts":1732990019000,
 "payload":{"uptime_ms":19000}}
```

监控端超过 **10 秒**没收到某设备的遥测或心跳，就把该设备标记为离线并记录一条事件。

### 4. control（监控端 → 设备）

```json
{"v":1,"type":"control","device_id":"light-01","seq":1001,"ts":1732990020000,
 "payload":{"command":"set_brightness","params":{"value":80}}}
```

支持的命令：

| command | 适用类型 | params |
| --- | --- | --- |
| `switch` | 除 lock/sensor/curtain/dryingrack 外的 15 类 | `{"on":1}` / `{"on":0}` |
| `set_brightness` | light / projector | `{"value":0..100}` |
| `set_position` | curtain / dryingrack | `{"value":0..100}` |
| `set_temperature` | aircon / waterdispenser / heater / toilet / coffee | `{"value":各自量程}` |
| `set_speed` | fan / airpurifier | `{"value":0..100}` |
| `set_volume` | tv / speaker | `{"value":0..100}` |
| `set_progress` | washer / dishwasher | `{"value":0..100}` |
| `set_lock` | lock | `{"locked":1}` 上锁 / `{"locked":0}` 开锁 |
| `get_state` | 全部 | `{}` |

默认清单 37 台（三/四个房间 + 厨房 + 阳台 + 玄关），同一类型下设备的 `device_id` 按 `<type>-NN` 编号，例如 `curtain-01..04`、`aircon-01..02`、`plug-01..06`。

### 5. ack（设备 → 监控端）

**必须回显 control 的 `seq`**，监控端靠它匹配在途命令并计算往返时延。

```json
{"v":1,"type":"ack","device_id":"light-01","seq":1001,"ts":1732990020300,
 "payload":{"code":0,"message":"执行成功","state":{"power":1,"brightness":80}}}
```

### 6. error（设备 → 监控端）

找不到设备、字段非法等场景，`seq` 尽量回显原命令序号（无法解析时为 0）。

```json
{"v":1,"type":"error","device_id":"ghost-99","seq":1003,"ts":1732990021000,
 "payload":{"code":6,"detail":"设备不存在"}}
```

## 错误码

| code | 含义 | 典型触发 |
| --- | --- | --- |
| 0 | 成功 | — |
| 1 | 非法字段 | 缺 `device_id` / 未知 `type` / 非 JSON |
| 2 | 设备忙 | 上一条命令执行中又收到命令 |
| 3 | 不支持的命令 | 例如向窗帘下发 `set_brightness` |
| 4 | 设备内部错误 | 模拟器配置为 NAK 时返回 |
| 5 | 命令超时 | 监控端本地判定，3 秒无应答 |
| 6 | 设备不存在 | 向未注册的 `device_id` 下发命令 |

## 异常处理约定

1. **分帧**：缓冲区超过 8 KB 仍无换行 → 判定对端不守协议，丢弃缓冲区。
2. **重复消息**：同一 `seq` 的 ack 只处理一次；先到的应答把在途表项移除，后到的视为迟到应答。
3. **超时**：监控端下发命令后启动 3 秒定时器，到期仍未收到该 `seq` 的 ack，写入 `code=5` 的命令记录并产生 ERROR 事件。
4. **断线**：socket 断开 → 全部设备置离线并记录事件 → 3 秒后自动重连 → 重连成功后设备重新 register。
5. **设备离线**：设备侧停止上报与心跳，监控端靠 10 秒超时判定，不依赖设备主动通知。
