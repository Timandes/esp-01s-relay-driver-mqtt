# MQTT Service Discovery Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [x]`) syntax for tracking.

**Goal:** 在 ESP8266 上快速发现通用 MQTT 服务，并保留手工地址、两种认证方式及离线 LED 闪烁。

**Architecture:** Core 原生动态 mDNS 查询负责发现；固定容量候选表负责筛选和退避；主循环负责连接、订阅及发布。LED 使用现有 Ticker 的 SDK 软件定时器，网络回调和发布定时回调不直接进行 MQTT 操作。

**Tech Stack:** ESP8266 Arduino Core 3.1.2、ESP8266mDNS、PubSubClient 2.8、Ticker；复用本机 ArduinoJson 7.4.1、ESP8266_PWM 1.2.4；C++ 主机测试、Arduino CLI 1.3.1。

**Spec:** `docs/superpowers/specs/2026-12-05-mqtt-service-discovery-design.md`

## Global Constraints

- 同一广播域，IPv4，服务类型 `_mqtt._tcp.local`；不添加服务端配置或个人部署信息。
- 默认手工地址＋匿名；实例名默认空字符串，非空精确匹配；不回退到手工地址、不降级认证。
- 首个完整候选下一轮即可尝试，查询无结果期限 2000ms；退避 1、2、4、8s 至 30s，加入少量随机抖动。
- LED 翻转：离线 1000ms、连接及订阅 300ms、就绪恢复正常电平；PWM 不得覆盖离线提示。
- TCP 超时 1000ms、MQTT 应答超时 1s；同步调用期间仍需维持 LED 软件定时器。
- 不改继电器、ComputerOn、主题、payload、客户端 ID 及可选功能语义。
- 配置仅新增已确认的六项；保留旧 config.h 未新增 MQTT_PORT 时的 1883 默认值。
- 干净构建 A/B/C/D，报告主 bin 准确字节数及 SHA256、Flash、静态 RAM 和剩余应用空间。
- 没有板卡时明确列出 LED 电平、空闲堆、无线发现及长时间恢复的待实测项。

## Review Focus

- DNS-SD 分段、重复答案或删除后晚到地址：不能连接不完整、已删除或旧网络候选（Task 2/3）。
- 首选端点失败后其他实例上线：退避不能阻塞其他就绪端点，也不能抢占健康会话（Task 2/3）。
- millis 回绕、容量耗尽、最大长度实例名：不误触发重试、不越界、不截断后错误匹配（Task 2）。
- 用户名存在但密码为空、错误密码和订阅写入失败：必须保持所选认证和离线 LED（Task 3）。
- WiFi IP 改变、查询安装失败、记录失效及网络等待：清理句柄、重新发现，LED 闪烁不被 PWM 或连接等待覆盖（Task 3/4）。

---

### Task 1: 可重复编译与原始基线

**Files:** Create `scripts/build_firmware.py`; Modify `wake-up.ino`、`tacho.ino`（仅已证实的编译修复）；Test 原始及修复后的 Arduino CLI 编译。

**Interfaces:**
- Consumes: 根目录 `.ino/.h` 与明确指定的配置文件。
- Produces: `python3 scripts/build_firmware.py --cli PATH --config FILE --output DIR [--source DIR] [--fqbn FQBN]`，输出主固件及编译日志；目录内 staging sketch 固定命名 wake-up，不修改本地 config.h。

- [x] 用示例配置干净编译原始提交，保存失败或成功的实际日志。
- [x] 若失败，按错误定位最小修复，原始与修复后分别标记，不将修复增量当发现增量。
- [x] 实现 staging 构建脚本，不复制真实配置；允许明确提供 Arduino CLI 路径及 FQBN。
- [x] 运行 `python3 scripts/build_firmware.py --cli build/toolchain/bin/arduino-cli --config config.example.h --output build/baseline`。Expected: 原因已记录，修复后生成单独的 `wake-up.ino.bin`。
- [x] 提交：`fix: make example firmware build reproducibly`。

### Task 2: 有界候选选择与重试

**Files:** Create `mqtt_discovery_policy.h`、`tests/discovery_policy_test.cpp`、`tests/run_tests.sh`。

**Interfaces:**
- Consumes: 回调复制的实例全名、IPv4 uint32_t、端口、有效标志与当前 uint32_t 毫秒。
- Produces: `mqtt::Candidates`：`update(name, address, port, now)`、`remove(name)`、`clear()`、`next(now)`、`failed(index, now, jitter)`；`mqtt::Retry`：`ready(now)`、`fail(now,jitter)`、`reset()`。

- [x] 编写行为测试：完整端点即刻可用；空名筛选接受任意实例；精确名称过滤在适配层验证；缺地址/零端口不入表；重复更新保留退避；首选失败后选第二个；删除/clear 消除端点；更改 IP/端口可立即使用新端点；容量固定；回绕与 30s 上限。
- [x] 运行 `bash tests/run_tests.sh`。Expected: 缺少策略实现而失败。
- [x] 实现固定 4 个候选、完整实例名最大 255 字节、不截断、复制数据、更新同实例不增加槽；uint32_t 差值处理回绕。
- [x] 运行 `bash tests/run_tests.sh`。Expected: 全部策略测试通过。
- [x] 提交：`feat: add bounded mqtt discovery candidate scheduling`。

### Task 3: 固件发现、认证与 LED 集成

**Files:** Create `mqtt_runtime.h`、`tests/runtime_test.cpp`、必要的 `tests/fakes/*`；Modify `wake-up.ino`、`tacho.ino`、`config.example.h`。

**Interfaces:**
- Consumes: Task 2 的候选/重试、Core 动态查询、现有全局客户端。
- Produces: `mqttRuntimeBegin()`、`mqttRuntimeTick()`、`mqttRuntimeReady()`；主循环调用 tick 与原有 client.loop，再处理发布到期标志。

- [x] 写运行时集成测试，替换外部 WiFi/MDNS/GPIO/时钟，真实执行运行时：异步就绪不等 2s；精确名称；删除/端口变化；WiFi 断开及换 IP；查询超时和安装失败重试；四种地址认证组合（空密码保留）；认证/订阅失败不就绪且退避；健康连接不被新答案打断。
- [x] 运行 `bash tests/run_tests.sh`。Expected: 缺少 runtime 或行为而失败。
- [x] 实现 `mqtt_runtime.h`；发现部分编译开关隔离，旧配置默认 1883；MDNS 回调只维护候选，TCP/MQTT 连接及订阅在主循环执行。WiFi 使用自身自动恢复，Broker 失败不重新 WiFi.begin。
- [x] LED 初始化后立即启动轻量 Ticker；测试阻塞连接通过模拟 SDK tick 时保持 300ms 翻转、失败后 1000ms、PWM 错误仅就绪后生效；回调不做网络和日志。
- [x] 将发布 Ticker 改为到期标志，在线主循环消费，保留周期和业务消息格式。
- [x] 运行 `bash tests/run_tests.sh`。Expected: 策略与运行时测试全绿；编译 manual/mdns × anonymous/auth，加 PWM/HA/TACHO 组合。Expected: 全部编译成功。
- [x] 提交：`feat: integrate async mqtt discovery and connection status led`。

### Task 4: 固件体积、使用说明与完整验证

**Files:** Create `scripts/measure_firmware.py`、`docs/mqtt-discovery-validation.md`；Modify `BUILDING.md`、spec 状态。

**Interfaces:**
- Consumes: Task 1 构建脚本与 Task 3 全部模式；原始分支起点源码快照。
- Produces: A（修复后原始基线）、B（手工匿名）、C（发现匿名）、D（发现认证）可重复 JSON 测量和结果表。

- [x] 写脚本自检：用已知长度 bin 和编译日志验证 bin 字节/SHA256/Flash/RAM/容量提取；先看到失败再实现报告生成。
- [x] 固定虚拟 SSID、地址和凭据与全部开关，分别干净构建；另编译旧配置兼容和可选功能组合。
- [x] 运行 `python3 scripts/measure_firmware.py --cli build/toolchain/bin/arduino-cli`。Expected: A/B/C/D 精确数据，输出 B−A/C−B/D−C/D−A，附版本、FQBN 与哈希。
- [x] 文档说明配置、默认策略、日志时间点、构建和实机验收；明确物理 LED、真实广播域、堆和长时恢复尚未验证。更新 spec 为已实施待实机验证。
- [x] 运行 `bash tests/run_tests.sh`、`git diff --check`。Expected: 全绿，报告数据与实际镜像一致。
- [x] 提交：`docs: document mqtt discovery validation and firmware size`。
