# 智能家居设备模拟器与可视化调试平台

《Qt 应用程序开发》课程设计 · 2026 秋季学期 · 东莞理工学院

一个"两端 + 一条真实 TCP 链路"的物联网调试平台：**左端伪造设备，右端监控与下发命令**，全部报文走 `127.0.0.1:9527` 的行分隔 JSON 协议，不存在"界面里直接改控件"的捷径。

## 它解决什么问题

调试智能家居客户端时，真实设备不够用：想测 10 台灯同时上报、想测设备掉线、想测应答超时，都不好复现。
本项目把设备端做成可配置的模拟器，可以随时造设备、调上报周期、改数据规则、让设备"离线"或"假装收不到命令"，从而在没有硬件的情况下验证完整的通信链路。

## 工程结构

```
SmartHomeDeviceLab/
├── common/          两端共用的协议层
│   ├── protocol.*   报文结构、序列化、校验、错误码
│   ├── framer.*     行协议分帧器（处理粘包/半包）
│   └── applog.*     把 qDebug 落到日志文件
├── sim/             设备模拟器（可执行程序 1）
│   ├── simdevice.*     虚拟设备：状态、数据生成规则、命令应答行为
│   ├── devicemanager.* 设备池
│   ├── simserver.*     QTcpServer，注册广播与命令路由
│   └── simwindow.*     模拟器界面
├── monitor/         监控调试台（可执行程序 2）
│   ├── monitorclient.* 连接管理、自动重连
│   ├── devicemodel.*   设备列表 TableModel
│   ├── eventmodel.*    异常事件 Model
│   ├── dbmanager.*     SQLite 持久化与 CSV 导出
│   ├── chartwidget.*   Qt Charts 实时曲线
│   ├── floorplanwidget.* 户型看板（内置示意户型，卡片按房间落位）
│   ├── rulesengine.*   场景联动规则引擎（条件→动作、冷却、JSON 持久化）
│   └── monitorwindow.* 主界面
├── tests/proto_test.cpp  协议层单元测试（18 项断言）
├── tools/smoke_client.py 协议冒烟客户端
└── docs/                 协议文档与测试用例
```

## 支持的设备类型

一共十九类，全部由 `common/devicespec.cpp` 的设备规格表描述（名称、指标、量程、命令都在表里，加新类型只改一张表），
都可以在模拟器界面里现场新增、改上报周期与数据规则：

| 类型 | 代码标识 | 上报指标（画曲线用） | 支持命令 |
| --- | --- | --- | --- |
| 灯具 | `light` | 亮度 % | `switch`、`set_brightness` |
| 窗帘 | `curtain` | 开度 % | `set_position` |
| 空调 | `aircon` | 设定温度 ℃ | `switch`、`set_temperature` |
| 插座 | `plug` | 功率 W | `switch` |
| 风扇 | `fan` | 风速 % | `switch`、`set_speed` |
| 门锁 | `lock` | 电量 % | `set_lock` |
| 传感器 | `sensor` | 温度 ℃ | —（只上报） |
| 电视机 | `tv` | 音量 % | `switch`、`set_volume` |
| 音响 | `speaker` | 音量 % | `switch`、`set_volume` |
| 洗衣机 | `washer` | 进度 % | `switch`、`set_progress` |
| 饮水机 | `waterdispenser` | 水温 ℃ | `switch`、`set_temperature` |
| 空气净化器 | `airpurifier` | 风速 %（附 PM2.5） | `switch`、`set_speed` |
| 浴霸 | `heater` | 温度 ℃ | `switch`、`set_temperature` |
| 智能马桶 | `toilet` | 座圈温度 ℃ | `switch`、`set_temperature` |
| 咖啡机 | `coffee` | 水温 ℃ | `switch`、`set_temperature` |
| 洗碗机 | `dishwasher` | 进度 % | `switch`、`set_progress` |
| 电动晾衣架 | `dryingrack` | 位置 % | `set_position` |
| 净水器 | `purifier` | 出水 TDS | `switch` |
| 投影仪 | `projector` | 亮度 % | `switch`、`set_brightness` |

默认清单 37 台，按四室两厅两卫一厨一阳台铺：灯具 6、插座 6、窗帘 4、空调 2、传感器 2、门锁 2，
电视机/音响/投影仪/净化器/风扇/浴霸/马桶/净水器/洗碗机/饮水机/咖啡机/晾衣架/洗衣机各 1。

## 构建

环境：Qt 6.11.2 (mingw_64)、CMake 3.21+、MinGW 13.1。

**方式一：Qt Creator**
打开根目录的 `CMakeLists.txt`，选择 Qt 6.11.2 MinGW 套件，构建 `sim` 和 `monitor` 两个目标。

**方式二：命令行**

```powershell
cmake -S . -B build -G Ninja `
  -DCMAKE_BUILD_TYPE=Release `
  -DCMAKE_PREFIX_PATH=C:\Qt\6.11.2\mingw_64
cmake --build build
```

## 运行

1. 先启动 **sim.exe**，默认在 9527 端口监听，界面里已有 37 台示例设备（覆盖十九种类型）。
2. 再启动 **monitor.exe**，启动 1.2 秒后自动连 `127.0.0.1:9527`，设备列表会依次亮起。
3. 在监控端选中设备 → 「详情与控制」拖动亮度滑块 / 点开灯关灯 → 模拟器日志出现 `↓ 收到命令`、`↑ ack`，监控端显示往返时延。

演示异常场景的三个开关都在模拟器界面右侧：
- **应答模式设「不应答(测超时)」** → 监控端 3 秒后标记命令超时；
- **应答模式设「NAK」** → 收到失败应答与错误事件；
- **点「模拟断线」** → 客户端被踢下线，监控端 3 秒后自动重连。

## 数据与日志位置

| 内容 | 路径 |
| --- | --- |
| 遥测数据库 | `%APPDATA%\DGUT-SE-2024\SmartHomeMonitor\monitor.db` |
| 报文录制文件 | `%APPDATA%\DGUT-SE-2024\SmartHomeMonitor\records\rec-*.jsonl` |
| 场景联动规则 | `%APPDATA%\DGUT-SE-2024\SmartHomeMonitor\rules.json` |
| 告警阈值 | `%APPDATA%\DGUT-SE-2024\SmartHomeMonitor\alarms.json` |
| 运行日志 | `%APPDATA%\DGUT-SE-2024\SmartHomeXxx\logs\*.log` |

## 界面

两端联调时的实际界面（`--shot` 参数自动抓取，见下节）：

![模拟器](docs/screenshots/sim-window.png)

![监控端](docs/screenshots/monitor-window.png)

### 户型看板

监控端第 0 个页签是"户型看板"，用一张内置示意户型图把设备和位置对上号：

- 十一块房间矩形（客厅、餐厅、厨房、玄关、主卧、主卫、阳台、次卧、次卧二、书房、其他）按真实家庭格局排布，设备按上报的 `room` 字段自动落进对应房间，房间标题显示"房间 · N 台 / 在线 M"；
- 卡片在房间框内按列换行，列数与行高都按房间尺寸算，卡片不会越出所在房间；
- 卡片配色即状态：在线开机浅米色、在线关机奶白、离线灰底虚线，右上角圆点绿=在线，选中卡片描焦糖色边框；
- 看板顶部是一条客厅卡通横幅（沙发、落地灯、窗边晒太阳的橘猫），设备多的时候也不会显得像表格；
- 点卡片弹出该设备的状态卡片（ID / 名称 / 类型 / 房间 / 在线状态 / 最后上报 / 当前值 / 上报次数），可「打开详情」跳到控制页或「读取状态」下发 `get_state`；
- 取证：`monitor.exe --demo-popup light-01` 启动后直接弹出指定设备的状态卡片（给报告截图用，等价于在看板上点这台设备）。

![户型看板](docs/screenshots/floorplan.png)

![设备状态卡片](docs/screenshots/floorplan-popup.png)

### 场景联动

「场景联动」页签是一张规则表，把"设备状态"变成"自动动作"：

- 一条规则 = 一个或几个条件（设备 + 指标 + 比较符 + 阈值）全部成立 → 下发一组动作；
- 动作支持开机、关机、设定值（亮度/温度/风速/音量/进度…按设备能力生成）、上锁/开锁，走的还是同一条 `control` 通道与同一套超时重试；
- 每条规则带冷却时间（默认 120 秒），冷却内不重复触发，避免传感器抖动导致命令刷屏；
- 命中后写两条事件：`规则「X」条件成立` 与 `自动下发 <设备> <动作>`，在「事件与统计」里可查；
- 规则表直接编辑启用状态，增删即时写回 `rules.json`；首次启动内置三条示例（主卧过热开空调、主卧过冷关空调、大门上锁关客厅主灯），连上就能看到"上锁 → 关灯"自动生效。

![场景联动](docs/screenshots/rules.png)

### 告警中心

「告警中心」页签把"值超范围"从人眼盯表变成系统判定，并按严重程度分级：

- 每类设备一条告警区间（下限 / 上限 / 警告余量），默认值直接取 `common/devicespec.cpp` 里的量程，表格里改完即落盘到 `alarms.json`；
- 判定：超下限或超上限记 **ERROR**，落在两端"余量带"（默认 10%）内记 **WARN**，中间区间不报；
- 设备关机（`power=0`）时跳过判定，避免空调关机后温度掉到 5℃ 被误报；
- 同一设备同一级别 5 分钟内只报一次，且只允许 WARN 升级为 ERROR，不重复刷屏；
- 告警记录按级别配色（WARN 浅橙、ERROR 浅红），同时写入「事件与统计」（`level=WARN/ERROR`、`kind=阈值`），可随 CSV 一起导出；
- 记录上限 200 条，提供「清空告警记录」与「重置阈值」，页面底部实时显示 WARN / ERROR 计数；
- 没有告警时表格收起，换成一张打盹的猫和"暂无告警，家里一切安好"，空白页不再是"是不是没数据"。

![告警中心](docs/screenshots/alarms.png)

![无告警时的空状态](docs/screenshots/alarms-empty.png)

### 界面主题

界面统一走暖色「纸感」风格，避免默认蓝白配色像后台管理系统：

- `common/theme.cpp` 提供 `sh::warmStyleSheet()` 与 `sh::applyWarmTheme()`，两端启动时各调一次，QSS 覆盖主窗口、按钮（含 hover / pressed / checked / disabled）、输入框、页签、表格与表头、滚动条、滑块、状态栏、提示框、分割器与对话框；
- 主窗口底图是 `assets/ui/paper.jpg`（512×512，约 22KB，编译进 Qt 资源 `:/ui/paper.jpg` 后平铺），内容区透明让纹理透出来；
- 卡通素材两张：`home-banner.jpg`（1600×400，客厅横幅，看板与模拟器顶部按「铺满居中裁切」绘制）与 `empty-cat.png`（384×384 透明底，告警空状态），都用图像模型生成后压到 100KB 量级再打包；
- 户型看板、曲线图、设备卡片同步换成同一套色板（焦糖 `#c25b3a`、暖棕文字 `#7a6350`、浅米 `#fcf7ef`），曲线不再用默认蓝。

### 批量控制与分组

37 台设备逐个开关不现实，所以给了一个"圈定范围再统一执行"的入口（工具栏「批量控制」）：

- 范围四选一：全部设备 / 按房间 / 按类型 / 仅已选设备，房间与类型下拉由当前设备表自动生成；
- 勾选后统一开机或关机，不可开关的设备（窗帘、门锁、传感器等）勾选框直接禁用，列表里标注"不可开关"；
- 每条命令仍走 `control` 通道，`PendingCmd` 带 `batch` 标记，应答与超时都回填到进度条；
- 执行完给出成功 / 失败 / 超时 / 跳过四类计数，并在「事件与统计」留一条批量结果事件，失败或超时记 WARN；
- 取证：`monitor.exe --demo-batch --shot docs\screenshots\batch.png` 启动后自动按「客厅」分组统一开机并抓图。

![批量控制](docs/screenshots/batch.png)

## 测试

```powershell
ctest --test-dir build --output-on-failure
python tools\smoke_client.py     # 需要先启动 sim.exe
```

两个程序都支持 `--shot <png 路径>`：启动后延时把窗口渲染成 PNG，用于报告取证，不必依赖桌面截图。

```powershell
.\build\sim.exe --shot docs\screenshots\sim-window.png
```

## 已知限制

- 设备配置不落盘，模拟器重启后回到 37 台示例设备；
- 录制能力只做"录"，回放作为后续计划；
- 告警判定跑在监控端本地，不区分"已确认 / 未确认"，也没有邮件或系统通知出口；
- 未实现 MQTT 与串口接入，通信方式固定为 TCP。

## 协议

见 [docs/protocol.md](docs/protocol.md)。
