# MQTT 服务发现：实现与验证

2026-12-06。实现位于 `feature/mqtt-service-discovery`，尚未烧录。

## 要点

- 异步查询 `_mqtt._tcp.local`；首个完整 IPv4＋SRV 端口下一轮即可连接，不等待 2 秒查询窗口。实例筛选默认留空，可指定名称。
- 保留手工地址；两种地址模式都支持匿名或用户名密码认证，无自动地址回退或认证降级。
- WiFi／发现／退避时 LED 每 1000ms 翻转，连接／订阅时每 300ms 翻转，订阅成功提交后恢复正常电平。SDK Ticker 驱动，离线提示优先于 PWM。
- 干净构建及主机行为测试通过；发现增加 **25,328 字节**，认证再增 **16 字节**。物理 LED、真实无线发现时延与长期堆稳定性仍待板端验证。

## 配置

修改本地 `config.h`；可从 `config.example.h` 复制。配置文件和构建输出均不提交。

| 配置 | 示例 | 作用 |
| --- | --- | --- |
| `MQTT_MDNS_DISCOVERY_ENABLED` | `#define MQTT_MDNS_DISCOVERY_ENABLED` | 启用发现；默认注释，使用手工地址 |
| `MQTT_MDNS_SERVICE_INSTANCE` | `""` 或 `"My MQTT"` | 空值接受任意实例；非空精确匹配实例名，名称可含空格和点 |
| `MQTT_HOST` | `"192.0.2.10"` | 仅手工模式使用 IP／主机名，不附加端口 |
| `MQTT_PORT` | `#define MQTT_PORT 1883` | 手工端口；旧配置没有此宏时仍用 1883，发现模式使用 SRV 端口 |
| `MQTT_AUTH_ENABLED` | `#define MQTT_AUTH_ENABLED` | 启用用户名密码；默认注释，匿名 |
| `MQTT_USERNAME` | `"device"` | 本地配置认证用户名，不从 TXT 读取 |
| `MQTT_PASSWORD` | `"example-password"` 或 `""` | 显式空密码有效，不会因此改用匿名 |

`MQTT_PORT` 使用数值宏，更新旧配置时不要写成同名 `const`。新增项共六个，`MQTT_HOST` 为已有配置。认证与发现开关独立。

无筛选时，多 Broker 环境可能在不同启动中选择不同目标。候选失败进入独立退避，可立即尝试其他就绪候选；健康连接不被后来的答案或 goodbye 抢占。记录删除、地址／端口更新只影响未来重连；WiFi 断开或 IPv4 改变会释放旧查询并清空候选。

## 实现边界

- `mqtt_discovery_policy.h`：4 个候选槽，复制实例全名（最多 255 字节，不截断）、地址、端口；按完整端点到达顺序选择，重复通知保留退避。
- `mqtt_runtime.h`：每次最多一个 Core 动态查询；无完整候选 2000ms 后释放查询，按 1、2、4、8、16、30 秒退避重试，附加 0–200ms 抖动、总间隔封顶 30 秒。Core 内部 DNS 缓存仍由库管理，4 槽限制指应用候选表。
- 主循环在发现等待期间继续维护 WiFi、查询、重试和客户端；只有在线时消费发布到期标志。状态、PWM、TACHO、Home Assistant 的发布定时回调只置标志，不再直接操作 MQTT。
- PubSubClient 连接仍同步：TCP 超时 1000ms，MQTT 读取超时 1 秒；手工主机名解析也受 WiFiClient 超时限制。部分分段数据可能产生多次读取等待，因此不能把整个连接过程描述为严格 1 秒内结束或完全非阻塞。
- Core TCP 等待使用 `esp_delay`，`WiFiClient::available()` 在没有数据时调用 `optimistic_yield`，允许 SDK Ticker 运行。LED 回调只读状态、读写 GPIO；未增加硬件定时器。
- LED “在线”表示 MQTT 已连接且所需 SUBSCRIBE 已成功写出。PubSubClient 的 `subscribe()` 不提供 SUBACK 授权结果，业务权限仍需实际收发验证。

串口时间点依次为 `WiFi IPv4 ready`、`MQTT endpoint ready`、`connecting`、`connected`、`subscriptions submitted`，单位均为启动后毫秒。端点时间取完整答案进入缓存时，便于区分 DHCP、发现和连接耗时；失败只记录状态码，不打印认证凭据。

## 固件体积实测

所有 A/B/C/D 使用同一工具链、相同虚拟配置和镜像格式，各自 `--clean` 编译；ComputerOn 开启，PWM／TACHO／Home Assistant 关闭。SSID、密码、用户名等均为固定测试字符串，无真实凭据。

原始默认配置因未启用 PWM 却引用 `ESP8266_PWM_VERSION` 而无法构建，因此没有合法的“完全未修改原始固件”字节数。A 使用提交 `44c7f59`：只为该版本打印增加条件保护，不含发现或运行时改动；公共构建脚本不参与固件链接。

| 构建 | 主 bin 字节 | Flash 代码（IROM） | 静态 RAM | IRAM（含指令缓存） | 主 bin 距文件系统起点剩余 |
| --- | ---: | ---: | ---: | ---: | ---: |
| A 修复后基线 | 285504 | 250988 | 28932 | 60331 | 677056 |
| B 手工＋匿名 | 286320 | 251868 | 28784 | 60331 | 676240 |
| C 发现＋匿名 | 311648 | 275560 | 30228 | 60699 | 650912 |
| D 发现＋认证 | 311664 | 275576 | 30236 | 60699 | 650896 |

- B−A：**816 字节**（公共运行时变化）。
- C−B：**25,328 字节**（启用原生发现）。
- D−C：**16 字节**（启用认证，取决于凭据长度与链接优化；PubSubClient 已包含认证实现）。
- D−A：**26,160 字节**（完整变化）。

额外编译：手工＋认证 286336 字节；全部可选功能开启 324256 字节；旧配置直接使用新固件 286288 字节。旧配置测试仅保留原有配置项，WiFi 同样使用虚拟值。

SHA256、完整数值与版本见 [构建结果 JSON](mqtt-discovery-build-report.json)。本次参数：

- Arduino CLI 1.3.1；ESP8266 Core 3.1.2；PubSubClient 2.8、ArduinoJson 7.4.1、ESP8266_PWM 1.2.4。
- FQBN：`esp8266:esp8266:generic:eesz=1M64`，其他编译选项取该 Core 默认值。
- 编译器：ESPHome `10.3.0-esphome.4` 的原生 darwin_arm64 GCC 10.3；Core 自带 macOS Intel 工具不能在本机直接运行，所以在隔离工具目录中替换。编译器压缩包 SHA256 为 `b6e142375368b75cffaf2002f395442dacc7e34d6a6e9fd9836f69f8292dc432`。
- FQBN **配置** Flash 为 1 MiB、文件系统为 64 KiB，文件系统起点偏移 `0xEB000`；本次没有读取实物 Flash 容量。IROM 区域上限为 958448 字节；编译器打印的 1048576 分母不代表可用应用空间。
- “距文件系统起点剩余”是该偏移减主 bin 长度，不是物理芯片全盘空闲量或 OTA 可用空间。未生成文件系统镜像，本表只统计 `wake-up.ino.bin`。

可重复执行：

```sh
bash tests/run_tests.sh
python3 scripts/measure_firmware.py --cli arduino-cli
```

输出位于忽略的 `build/measurement/`：各配置、隔离 sketch、编译日志、镜像和 `report.json`；不会读取或覆盖本地 `config.h`。在不同工具链或配置下须重新测量，不直接套用以上字节数。

## 已验证与待板端验证

已运行主机测试：实际候选／运行时代码，外部 WiFi、Core 查询事件、客户端和 SDK 时钟使用替身。覆盖即时连接、精确筛选、含点实例名、分段与重复答案、端点更新／删除、旧回调失效、查询安装失败及无结果重试、多个候选、失败退避、计时回绕、容量／长度边界、四种地址认证组合、显式空密码、连接／订阅失败和 GPIO 调度优先级。主机 C++ 测试启用了 AddressSanitizer 与 UndefinedBehaviorSanitizer。

模拟时钟会在阻塞连接替身内推进 SDK 定时器，因此只能证明 LED 状态逻辑，不能证明实际芯片上的回调时序。以下全部尚未完成，验收时逐项记录：

1. 烧录后在同一广播域验证发现：无服务后上线、多个实例、指定／不指定名称、删除、地址和 SRV 端口变化，以及 WiFi／Broker 重启恢复。
2. 对手工／发现与匿名／认证四种组合实际收发既有命令和状态；测试错误密码、空密码、拒绝订阅和权限限制。先确认订阅业务可用，再执行继电器／ComputerOn／PWM 验证。
3. 用逻辑分析仪观察 WiFi 等待、无服务、退避、TCP 黑洞、TCP 已连但无 CONNACK、认证拒绝和订阅失败时的完整 LED 电平；PWM 开启时重复。若 SDK 回调不能持续运行，应调整等待或客户端适配，不能把缩短超时当作验收通过。
4. 分别记录获 IP→端点就绪、端点就绪→开始连接、连接和订阅提交的时延，不能把主机查到服务当作板端成功。
5. 记录启动／在线／反复断网后的空闲堆、最小堆及复位原因；长时间循环发现／重连，确认无持续下降、看门狗复位或查询／定时器累积。

技术依据：[Core 3.1.2](https://github.com/esp8266/Arduino/tree/3.1.2)、[PubSubClient 2.8](https://github.com/knolleary/pubsubclient/tree/v2.8)、[ESPHome 原生工具链](https://github.com/esphome-libs/xtensa-lx106-elf-toolchain/releases/tag/10.3.0-esphome.4)。
