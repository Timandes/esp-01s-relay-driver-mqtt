# WiFi 配网实施计划

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** 为 ESP8266/ESP8285 增加 WiFiManager 热点配网、独立 MQTT 主动入口及验证后保存/失败回退，同时保留现有控制功能。

**Architecture:** 纯 C++ 策略管理门户、候选连接和超时；LittleFS 独立管理有效凭据双槽；Core/WiFiManager 适配层在主循环执行网络和存储操作。现有 MQTT 运行时继续管理发现、认证和 LED，配网入口不经过 GPIO/PWM 命令分支。

**Tech Stack:** ESP8266 Arduino Core 3.1.2、WiFiManager 2.0.17、LittleFS、PubSubClient、ArduinoJson、现有 Ticker/PWM 定时器；Arduino CLI、C++11 主机测试与 Python unittest。

**Spec:** [WiFi 配网设计](../specs/2026-12-06-wifi-provisioning-design.md)。已按用户选择在当前会话逐项实施；软件验证已完成，未烧录设备或修改私有配置。

## Global Constraints

- `WIFI_PROVISIONING_ENABLED` 默认不定义；关闭时保持旧配置和原连接方式，不引入配网实现。
- 仅热点 WPA2 密码认证：`WIFI_CONFIG_AP_PASSWORD` 必填、8–63 个 ASCII 字符；无网页二次口令、无开放热点降级。
- 连续失联 `180000ms`；主动门户等待提交 `600000ms`；候选和回退各等待 IPv4 `30000ms`；候选稳定 `10000ms`。
- 首次和恢复门户不限时；重复命令不延长窗口、不打断候选；主动提交失败后重新提供一个等待窗口。
- 配网命令仅使用 `WIFI_CONFIG_MQTT_COMMAND_TOPIC`，纯文本 `WiFiConfig`，发布端 `retain=false`。
- 候选仅在 RAM，连接时 `WiFi.persistent(false)`；有效 WiFi 双槽记录由 LittleFS 管理，不导入 SDK/固件旧凭据。
- 非空文件系统挂载失败不格式化；保持现有 ESP8285 1 MiB / 64 KiB FS 布局，实际链接结果必须复核。
- 固定 WiFiManager 2.0.17，库编译单元全局 `-DWM_NODEBUG`；不修改全局库源码。
- HTTP 仅设备热点地址和热点客户端可访问；关闭门户时关闭 HTTP/DNS；凭据不进入 URL、MQTT、日志或提交记录。
- 未连接 MQTT 保持现有离线/连接中 LED 闪烁；不改 GPIO/PWM 输出、不产生 ComputerOn 脉冲、不自行重启。
- 不做 PWM 持久化，不导入外部 Arduino 副本；不改变 MQTT 发现/认证和既有主题语义。
- 保留 Makefile、BUILDING.md 原结构，只补功能必要内容；不修改真实设备配置，不在本计划阶段烧录。

## Review Focus

- 改同名 SSID 的密码时旧 STA/IP 仍存在：必须验证新一轮连接，不能误判候选成功（Task 1/4）。
- 记录部分写入、重命名前后断电及非空坏 FS：保留可恢复记录，不自动格式化（Task 2）。
- 配网主题收到 `ON`、PWM 主题收到 `WiFiConfig`：均不得误动作（Task 5）。
- 手机重试提交、连续开启命令及 `millis()` 回绕：不覆盖候选、不延长主动门户期限（Task 1/3）。
- 开热点时原 STA 在线、试连后恢复相同 IP：门户不能提前关闭，MQTT/mDNS 旧状态仍须作废（Task 3/4）。

---

## 文件与职责

| 文件 | 处理 |
| --- | --- |
| `wifi_credentials.h` | 新增：定长凭据类型与输入校验；与 Arduino 解耦 |
| `wifi_provisioning_policy.h` | 新增：纯 C++ 门户/连接/回退状态机 |
| `wifi_credential_store.h` | 新增：双槽记录编码、校验、选择与提交，文件系统通过模板注入 |
| `wifi_provisioning_runtime.h` | 新增：Core WiFi、Flash 挂载、WiFiManager 路由及主循环适配 |
| `wake-up.ino`、`mqtt_runtime.h` | 最小集成：初始化、调度、命令分流、HA 按钮与网络代际失效 |
| `config.example.h`、`Makefile`、`BUILDING.md`、`CHANGELOG.md` | 配置、全局编译选项、必要说明及用户可见变更 |
| `tests/wifi_*_test.cpp`、`tests/fakes/*`、`tests/run_tests.sh` | 新增有行为断言的策略、存储和适配测试，复用原运行入口 |
| `scripts/build_firmware.py`、`tests/test_build_firmware.py` | 仅增加可选编译参数/库路径传递，默认调用不变 |
| `scripts/measure_wifi_provisioning.py`、`docs/wifi-provisioning-validation.md` | 同配置编译对照与验收报告；复用已有体积解析函数 |

## 执行准备

- [x] 读取 `superpowers:using-git-worktrees`，在隔离分支 `codex/feature/wifi-provisioning` 实施；创建位置遵循宿主约束，沙箱拒绝时停止申请提权，不另找路径绕过。先保留本 spec/plan，勿丢弃已有文件。
- [x] 确认 README 的现有状态仅为 CRLF 规范化显示差异，不将其混入提交；提交只显式列出本次文件。
- [x] 运行 `bash tests/run_tests.sh`，保存基线结果；确认 `build/toolchain/bin/arduino-cli` 的配置与 Core 版本。
- [x] 仅在实施工作区准备固定 WiFiManager 依赖；可复用已下载的官方 2.0.17 测量副本，核对版本，不修改全局安装。

### Task 1: 配置边界与纯状态机

**Files:** Create `wifi_credentials.h`、`wifi_provisioning_policy.h`、`tests/wifi_policy_test.cpp`；Modify `config.example.h`、`tests/run_tests.sh`。

**Interfaces:**
- `namespace provisioning`：`Credentials { char ssid[33]; char password[65]; }`；`bool validCredentials(const Credentials&)`，接受隐藏网络手填 SSID、空密码开放网络以及 SDK 支持的密码格式，拒绝超长/非法输入。
- `Settings { uint32_t offlineMs, portalMs, connectMs, stableMs; }`；`NetworkState { bool connected, matchesAttempt; uint32_t ipv4; }`。
- `ConnectTarget { None, Saved, Candidate }`；`Effects { bool openPortal, closePortal, saveCandidate; ConnectTarget connect; }`，每项动作仅发出一次。
- `Policy(const Settings&)`；`void begin(bool hasSaved, uint32_t now)`；`bool requestPortal(uint32_t now)`；`SubmitResult submit(const Credentials&, uint32_t now)`；`Effects tick(uint32_t now, const NetworkState&)`；`void completeSave(bool ok, uint32_t now)`；只读 `bool portalOpen() const`、`const Credentials& candidate() const`。
- `SubmitResult { Accepted, Busy, Invalid, Unavailable }`；策略不访问 WiFi、MQTT、GPIO 或文件系统。

- [x] **写失败测试**：无记录第一次 tick 请求开门户；有记录先连旧网；179999ms 不开、180000ms 开；MQTT 单独故障无输入影响。候选 30000ms 无 IP 回退；取得匹配候选的 IP 后 9999ms 不保存、10000ms 只请求保存一次；旧 STA 的 `matchesAttempt=false` 不能成功。
- [x] **确认红灯**：将该测试按现有 C++11/ASan/UBSan 方式加入 `tests/run_tests.sh`，运行后应因缺少接口或行为断言失败。
- [x] **实现最小策略与配置**：加入 spec 中七个新增开关/常量；旧 `WIFI_SSID/WIFI_PASSWD` 置于关闭配网的分支。主动门户超时、试连失败后新窗口、旧网恢复关闭恢复门户、30s 后台重试间隔均由策略管理。
- [x] **补边界断言并跑绿**：提交忙时候选不变；重复打开不重置 600000ms 窗口；跨 `0xffffffff` 行为一致；失败存储触发回退；无旧记录则留门户。Run `bash tests/run_tests.sh`，Expected: 新旧测试全部成功，退出码 0。
- [x] **提交**：`feat: add wifi provisioning policy and configuration`，仅显式暂存本任务文件，不加 Co-Authored-By。

### Task 2: LittleFS 有效凭据双槽

**Files:** Create `wifi_credential_store.h`、`tests/wifi_store_test.cpp`、`tests/fakes/credential_filesystem.h`；Modify `tests/run_tests.sh`。

**Interfaces:**
- Consumes: Task 1 的 `Credentials` 与校验函数。
- Produces: `template<class FS> class CredentialStore`，`explicit CredentialStore(FS&)`、`LoadResult load(Credentials&)`、`bool saveConfirmed(const Credentials&)`；`LoadResult { Found, Missing, Corrupt, IoError }`。FS 是已挂载 LittleFS 或同接口的故障注入假对象，不由该类挂载/格式化。
- 文件内部固定为 `/wifi-0.bin`、`/wifi-1.bin`、`/wifi-new.tmp`；明确逐字段编码，含 magic、格式版本、uint64 序号、长度、凭据与 CRC32，不把带 padding 的结构体直接写盘。

- [x] **写失败测试**：两槽无记录返回 Missing；选择校验有效且序号最大的槽；忽略 tmp、截断、未知版本、CRC 错误和非法凭据；读取短数据不越界。
- [x] **运行确认失败**：`bash tests/run_tests.sh`；Expected: 缺少存储接口/行为而失败。
- [x] **实现提交**：只改非活动槽；临时文件精确写入、同步关闭、读回校验后 rename，检查所有可返回状态；失败不删上一个有效槽，不记录额外活动指针，不输出密码。
- [x] **故障注入跑绿**：在写入/关闭/rename 各边界模拟中断并重新创建 Store，恢复结果必须为完整旧记录或完整新记录，绝不选部分数据；连续多次保存保留最新前一条完整记录。原槽两条都坏时返回 Corrupt，不触发格式化。Run `bash tests/run_tests.sh`，Expected: 全部成功。
- [x] **提交**：`feat: persist validated wifi credentials in dual slots`。

### Task 3: 受限 WiFiManager 门户与编译参数

**Files:** Create `wifi_provisioning_runtime.h`、`tests/wifi_portal_test.cpp` 及必要 `tests/fakes/*`；Modify `Makefile`、`scripts/build_firmware.py`、`tests/test_build_firmware.py`、`tests/run_tests.sh`。

**Interfaces:**
- Runtime 对外统一 `void provisioningBegin()`、`void provisioningProcess()`、`void provisioningRequestPortal()`；实现位于 `#ifdef WIFI_PROVISIONING_ENABLED`，关闭时不得引用库或配网配置。
- 完整头文件顺序：`wifi_credentials.h` 不依赖其他新模块，policy 和 store 只依赖 credentials，runtime 依赖三者；`wake-up.ino` 在全局 WiFi/MQTT 客户端和 MQTT runtime 定义就绪后引入配网 runtime，之前需要的入口用声明解决，不形成循环 include。
- 内部 `SubmitResult provisioningSubmit(const Credentials&)` 将 HTTP 候选交给 Task 1；`bool provisioningPortalClientAllowed()` 同时检查本地热点接口及关联热点客户端来源。
- 构建脚本保持 `build(...)` 原参数及返回值，增加尾部可选 `build_properties=()`、`libraries=()`；CLI 增加可重复 `--build-property`、`--library`，用参数列表传递，默认命令不变。

- [x] **写失败测试**：未提供有效热点口令不得启动开放 AP；只开门户不得断开已在线旧 STA；在门户开放时旧 STA 在线不能被 WiFiManager 原生 process 判为“提交成功”并自动关闭。HTTP 非热点来源拒绝；GET 保存拒绝；POST 只入 RAM；重复提交 Busy。
- [x] **运行确认失败**：`bash tests/run_tests.sh`；Expected: 缺少门户行为/新构建参数支持而失败。
- [x] **实现门户适配**：固定库版本，用 `setWebServerCallback()` 绑定 AP 地址，并在原路由前注册访问守卫和 `/wifisave` 的 HTTP_ANY 接管；只允许必要页面/扫描及应用的保存、取消、状态入口。逐项查库注册路由并阻断重启/擦除/上传等所有方法的旁路；不调用原生保存/连接路径，不仅隐藏菜单。
- [x] **补测试并跑绿**：未知/危险路由拒绝；配网关闭后 HTTP/DNS 不再处理；WiFi/热点密码不进入 URL/响应/日志；状态 API 不回填凭据；成功关闭而不承诺最终提示必送达。核对 fake 与固定版本真实 API 的编译接口，不以 fake 单测替代 Core 编译。
- [x] **补最小构建参数并提交**：Makefile 仅增加传递 `compiler.cpp.extra_flags=-DWM_NODEBUG` 的必要改动，保留直接 Arduino CLI 构建。构建脚本测试断言每个选项是独立 argv，staging 不带真实 config。Run `bash tests/run_tests.sh`，Expected: 全绿；提交 `feat: add restricted wifimanager provisioning portal`。

### Task 4: WiFi 事务、回退及 MQTT 网络切换集成

**Files:** Modify `wifi_provisioning_runtime.h`、`wake-up.ino`、`mqtt_runtime.h`、`tests/fakes/runtime_environment.h`、`tests/runtime_regression_test.cpp`；Create `tests/wifi_runtime_test.cpp`。

**Interfaces:**
- Consumes: Task 1 Policy/Effects，Task 2 CredentialStore，Task 3 runtime 公共入口。
- Produces: 新增 `void mqttRuntimeNetworkChanged()`，使会话与旧发现状态失效；与现有断线处理复用清理路径，既支持同 IP 重连也支持 IPv4 改变。
- 网络适配持有连接代际：提交前清理旧连接，只有本次连接代际的连接/IP 事件及候选 SSID匹配才生成 `NetworkState.matchesAttempt=true`，旧事件不得完成候选。

- [x] **写失败测试**：新网络旧 IP/旧事件不可保存；同 SSID 改密码仍需新连接；稳定期断线回退；保存失败回退；没有旧网或回退 30000ms 失败保持门户；候选切网期间旧 mDNS 答案不被使用。
- [x] **运行确认失败**：`bash tests/run_tests.sh`；Expected: 新 runtime 或网络失效行为缺失而失败。
- [x] **实现启动与执行动作**：在 `initWifiSta()` 中按编译开关选择旧路径或 provisioningBegin；loop 每轮调用 provisioningProcess。显式关闭 LittleFS 默认自动格式化，先无损挂载；失败后仅读 FS 区域确认全为空白才格式化初始化，非空失败保持错误状态。试连/回退连接只在 persistent=false 下执行，期间独占 SDK 自动重连。
- [x] **实现和验证所有网络动作**：有可用旧记录时启动连接，无记录立即门户；候选有效才保存，成功关闭 HTTP/DNS/AP，恢复原 STA 模式/自动重连；失败释放 RAM 候选并按旧记录恢复。每次网络代际变化通知 MQTT；回调不写文件、不连 Broker、不操作控制 GPIO。
- [x] **跑绿及提交**：增加失败重连期间 LED tick 继续运行、GPIO/PWM 不变、MQTT 单独故障不开门户的断言；`bash tests/run_tests.sh` 全绿后提交 `feat: integrate transactional wifi connection and rollback`。物理 SDK 延迟仍留实机验收，不声称 fake 测试证明实际 LED 时序。

### Task 5: 独立 MQTT 命令与 HA 配网按钮

**Files:** Modify `wake-up.ino`、`wifi_provisioning_runtime.h`；Create `tests/wifi_command_test.cpp`；必要时为测试扩展现有 fake，不重构无关 GPIO/PWM 实现。

**Interfaces:**
- `bool provisioningHandleMqttCommand(const char* topic, const byte* payload, unsigned int length)`：配网主题的所有消息返回 true 并停止业务分发；其他主题上精确 `WiFiConfig` 也消费但不动作，避免 toFloat 变 0；其他内容返回 false。
- `void provisioningPublishHomeAssistantButton()`：只在两个相关功能开关均启用且 MQTT 就绪时公告；按钮归属原 device，unique_id 使用设备标识加 `_wifi_config`，name 为 `修改 WiFi`，command_topic 为独立主题，payload_press 为 `WiFiConfig`，retain 为 false。

- [x] **写失败测试**：独立主题精确 WiFiConfig 只请求开门户；其 `ON`/`OFF`/`ComputerOn`/数值/无效大小写/额外换行均不触发控制；原 GPIO 与 PWM 正常命令行为不变，其他主题 WiFiConfig 不配网也不改 PWM。
- [x] **运行确认失败**：`bash tests/run_tests.sh`；Expected: 缺少独立分流或 HA 公告而失败。
- [x] **实现分流与订阅**：在原消息处理最前面调用 handler；连接后订阅独立主题，重连恢复，订阅失败不宣告 MQTT 就绪；配置时检查主题非空、无通配符且不与启用的业务命令主题重合。
- [x] **实现 HA 按钮并跑绿**：复用现有 HA 周期公告和设备标识，无新状态主题；断言序列化 JSON 的 device、name、unique_id、command_topic、payload_press、retain，公告不含凭据且不超过 MQTT 缓冲区；配网关闭不增加订阅或公告。Run `bash tests/run_tests.sh`，Expected: 全绿。
- [x] **提交**：`feat: expose wifi provisioning through a dedicated mqtt topic`。

### Task 6: 干净编译、体积对照与验收交付

**Files:** Create `scripts/measure_wifi_provisioning.py`、`tests/test_measure_wifi_provisioning.py`、`docs/wifi-provisioning-validation.md`；Modify `BUILDING.md`、已有 ChangeLog；必要时补测试入口。

**Interfaces:**
- 测量复用 `scripts/measure_firmware.py` 的 `read_report`，CLI 为 `python3 scripts/measure_wifi_provisioning.py --cli build/toolchain/bin/arduino-cli --output build/wifi-provisioning-final`。基线为 `v0.5.0` 对应提交 `0b204c0e272cd5e7046de7f9779f448e95685c53`，通过现有源码导出方法取得，不切换或还原工作目录。
- 合成配置、不读私有设备配置；A = v0.5.0 同功能基线，B = 新代码配网关闭，C = 配网开启且库编译 WM_NODEBUG；报告 C−B、B−A、C−A 主 bin 准确字节、SHA256、静态 RAM、IRAM、FS 起点及剩余应用空间。旧原型 +57904 字节不作最终数值。

- [x] **先测报告行为**：构造已知字节大小 bin 和日志，断言差值和元数据；配置含无关真实 config 时 staging 仍只用合成值。运行 `python3 -m unittest discover -s tests -p 'test_measure_wifi_provisioning.py'`，确认失败，再实现并跑绿。
- [x] **干净编译矩阵**：配网开/关 × MQTT 手工/发现 × 匿名/认证；至少包含旧配置、开启配网且无 WIFI_SSID/WIFI_PASSWD、PWM/测速/HA 全开与 HA 关闭。使用明确相同 Core 3.1.2 / FQBN `esp8266:esp8266:generic:eesz=1M64`，验证非法配置不能静默降级。
- [x] **测量**：运行上述脚本，报告每组真实 bin 字节与 SHA256；核对 WiFiManager 编译日志存在全局 `-DWM_NODEBUG`，链接布局不变，不覆写 FS、不烧录。
- [x] **文档与变更记录**：BUILDING.md 只增加固定依赖安装、全局宏和新配置说明；ChangeLog 记录用户可见配网/回退/HA 按钮，不加“构建与文档”流水账。验收报告按 spec 列出四流程、错误配置、存储/断电/升级、AP 访问、主题隔离、LED/PWM/测速和长时堆稳定性，逐项区分已测与待实机。
- [x] **完成软件验证并提交**：`bash tests/run_tests.sh` 及矩阵均通过后提交 `feat: document and validate wifi provisioning support`。实机部署作为后续明确步骤，凭据和烧录参数另行提供，不自动修改 `fan_002.h` 或操作现有设备。

## 自审与完成标准

- 配置、四流程、验证回退、存储升级、路由访问、独立主题/HA、LED/控制输出和体积分别由 Task 1、1/4、1/4、2/4、3、5、4/6、6 覆盖。
- Tasks 3–5 的同名 runtime 接口在同一头文件中实现；不再引入第二套连接状态机，纯策略是唯一流程权威。
- 代码完成后执行所选工作流的最终复核，记录真实测试与编译结果；未实测项目明确保留待验收，尤其是 SDK 引起的 LED 拉长与长时堆稳定性。
- 不在本计划阶段提交、推送、开 PR、烧录或执行服务端修改；执行阶段的提交使用英文 Conventional Commits，禁止 Co-Authored-By。
