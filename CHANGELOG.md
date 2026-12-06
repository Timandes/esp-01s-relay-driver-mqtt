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

### 构建与文档

- Makefile 保持原版：继续直接调用 `arduino-cli`，保留原有目标、参数、默认 FQBN `esp8266:esp8266:generic`、`build/` 平铺产物及 `make clean` 行为。
- `BUILDING.md` 保留原章节和构建/上传命令，仅补充 Core 自带 mDNS 库及 MQTT 配置开关说明。
- Python 构建、上传与测量脚本作为可选验证工具保留，不再由 Makefile 调用；仅使用这些工具时需要 Python 3.9+，它们自己的隔离产物布局不影响原构建入口。

### 修复

- 未启用 PWM 时仍打印 PWM 库版本导致的编译失败；测速源码按 `TACHO_ENABLED` 条件编译。
- SRV 与地址更新错配、部分地址过期、同 IP 快速重连和快速连接失败导致的发现/LED 调度问题。
- 测速实体使用 `rpm` 配合 `device_class=speed` 被 Home Assistant 拒绝的问题；保留 `rpm`，移除不适用的设备类型。

### 验证与已知限制

- 当前完整 ESP8285 配置下，同一 LED 状态逻辑从主循环调用改为 SDK Ticker 调度，主固件从 325408 增至 325456 字节（+48），静态 RAM +56 字节，IRAM 不变。Ticker 已用于原项目其他定时任务；该数据不是整个库或全部 LED 重构的体积，详见 [测量说明](docs/mqtt-discovery-validation.md#sdk-ticker-led-调度增量)。

- 主机测试通过；ESP8285 发现、认证、状态收发和约 30 分钟故障重连已有实机记录。真实 PWM 调速及 HA 三实体注册通过，详见 [板端报告](docs/mqtt-discovery-esp8285-acceptance.md)。
- WiFi 阶段实测出现 1835/1402ms LED 翻转间隔，尚未完全满足目标离线节奏；LED 迁移不等于精确时序全部达标。
- 超出四槽的候选不回填；PTR-only 发布者、PWM 开启后的长期重连及多小时稳定性仍有已记录的限制或待验收项，详见 [验证报告](docs/mqtt-discovery-validation.md)。
