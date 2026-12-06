# ChangeLog

## 未发布 — 2026-12-06

### 新增

- MQTT mDNS/DNS-SD 异步发现：查询 `_mqtt._tcp.local`，首个完整 IPv4/SRV 端点就绪后连接；实例名筛选可选，默认不筛选。
- 最多四个候选端点、独立连接退避，以及 WiFi 断开、地址或端口变化时的候选与查询维护。
- 可独立启用 MQTT 用户名密码认证；手工地址与发现模式均支持匿名或认证，不自动降级认证或回退到手工地址。
- 主机行为测试、隔离编译/上传、固件体积测量和板端故障测试分析工具。

### 调整

- WiFi 初始连接、MQTT 发现、连接与重试改由主循环维护，移除原先 WiFi 等待循环及 MQTT 失败后的固定等待循环。
- LED 的 `toggleOnBoardLightState()`、`ledTo()`、`blink()` 和相关变量迁移为 `mqtt_runtime.h` 中的状态与 SDK Ticker 驱动。目标节奏为离线/发现/退避 1000ms 翻转，连接/订阅 300ms，在线 PWM 错误 30ms；在线正常时使用配置电平，离线提示优先。
- `toggleGpio()`、GPIO 初始化及原本注释的调用保留；`tacho_loop()` 及原本注释的调用保留。本次没有新增自动翻转继电器的行为。
- MQTT 状态、PWM、测速及 Home Assistant 发现的定时回调改为设置到期标志，由主循环发布；移除相应回调中的部分串口日志。

### 构建接口变化

`BUILDING.md` 被重写，Makefile 保留原有目标名称，但编译和上传改为调用 Python 脚本。这些构建工具调整用于配置隔离和重复测量，不是 mDNS 协议本身的要求。

| 项目 | 原行为 | 当前行为 |
| --- | --- | --- |
| 依赖 | Make、Arduino CLI 及库 | 额外需要 Python 3.9+ |
| 默认 FQBN | `esp8266:esp8266:generic` | `esp8266:esp8266:generic:eesz=1M64`；需按实际板卡覆盖 |
| 配置选择 | 直接使用 sketch 配置 | `CONFIG` 参数选择配置，复制到 `build/sketch/wake-up/`，不修改原件 |
| CLI 路径 | 命令中固定 `arduino-cli` | 支持 `ARDUINO_CLI` 参数；存在配套隔离配置时，编译和上传共用该配置 |
| 主固件位置 | `build/` 下 | `build/firmware/wake-up.ino.bin`，编译日志为 `build/compile.log` |
| 编译缓存 | CLI 原有行为 | 编译显式传入 `--clean`，中间文件放在 `build/objects/` |
| `make clean` | 删除构建目录全部内容 | 只删所选目录下的 sketch、中间文件、固件及编译日志，保留工具链和测量报告 |

原有 `FQBN`、`BUILD_DIR`、`PORT` 参数仍可使用。依赖、默认板卡配置及产物路径有变化，不能视为完全兼容原构建流程。

### 修复

- 未启用 PWM 时仍打印 PWM 库版本导致的编译失败；测速源码按 `TACHO_ENABLED` 条件编译。
- SRV 与地址更新错配、部分地址过期、同 IP 快速重连和快速连接失败导致的发现/LED 调度问题。
- 测速实体使用 `rpm` 配合 `device_class=speed` 被 Home Assistant 拒绝的问题；保留 `rpm`，移除不适用的设备类型。

### 验证与已知限制

- 主机测试通过；ESP8285 发现、认证、状态收发和约 30 分钟故障重连已有实机记录。真实 PWM 调速及 HA 三实体注册通过，详见 [板端报告](docs/mqtt-discovery-esp8285-acceptance.md)。
- WiFi 阶段实测出现 1835/1402ms LED 翻转间隔，尚未完全满足目标离线节奏；LED 迁移不等于精确时序全部达标。
- 超出四槽的候选不回填；PTR-only 发布者、PWM 开启后的长期重连及多小时稳定性仍有已记录的限制或待验收项，详见 [验证报告](docs/mqtt-discovery-validation.md)。
