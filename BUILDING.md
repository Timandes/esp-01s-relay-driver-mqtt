# ESP8266 构建与验证

需要 Python 3.9+、Make 和 Arduino CLI。建议使用本次已验证的版本，避免固件体积比较受版本变化影响：

```sh
arduino-cli core update-index --additional-urls https://arduino.esp8266.com/stable/package_esp8266com_index.json
arduino-cli core install esp8266:esp8266@3.1.2 --additional-urls https://arduino.esp8266.com/stable/package_esp8266com_index.json
arduino-cli lib install ArduinoJson@7.4.1 PubSubClient@2.8
# 仅启用 PWM 时需要：
arduino-cli lib install ESP8266_PWM@1.2.4
```

服务发现使用 Core 自带的 `ESP8266mDNS`，无需另装发现库。Apple Silicon 如果不能运行 Core 随附的 Intel 工具，可使用原生 ARM64 GCC 10.3；本次使用的具体工具链与哈希见[验证报告](docs/mqtt-discovery-validation.md)。工具链不同须重新测量固件体积。

## 编译

首次创建本地配置后填写 WiFi、主题等配置：

```sh
cp config.example.h config.h
make build
```

也可完全不修改本地配置，明确选择示例或其他配置：

```sh
make build CONFIG=config.example.h
make build CONFIG=config.h FQBN=esp8266:esp8266:generic:eesz=1M64
make build ARDUINO_CLI=/path/to/arduino-cli BUILD_DIR=build/custom
```

Makefile 调用 `scripts/build_firmware.py`，把根目录源码和指定配置复制到独立的 `build/sketch/wake-up/`，满足 Arduino 对 sketch 主文件命名的要求。不会读取未选中的 `config.h`，也不会修改配置原件。

输出：

- `build/firmware/wake-up.ino.bin`：主固件；同目录可能有 `.elf`、`.map` 等调试产物。
- `build/compile.log`：完整编译报告。
- `build/objects/`：编译中间文件；每次使用 `--clean`，不复用该次构建的旧对象。

单独使用脚本：

```sh
python3 scripts/build_firmware.py --cli arduino-cli --config config.h --output build
```

CLI 可执行文件上两级目录如存在 `arduino-cli.yaml`，编译和上传脚本共用该隔离配置；否则采用 Arduino CLI 的正常配置。默认 FQBN 为 `esp8266:esp8266:generic:eesz=1M64`，这是构建配置，不是自动测得的板卡容量；需按实际板卡调整。

## 测试及体积比较

```sh
bash tests/run_tests.sh
python3 scripts/measure_firmware.py --cli arduino-cli
```

主机测试需要支持 C++11 和 AddressSanitizer／UndefinedBehaviorSanitizer 的 `c++`。体积脚本固定虚拟配置，对修复后原始基线 A、手工匿名 B、发现匿名 C、发现认证 D 分别干净编译，并验证手工认证、全部可选功能和旧配置兼容。

测量输出在 `build/measurement/`，包括每组主 bin、日志、虚拟配置、SHA256 和 `report.json`。原始默认配置的最小 PWM 编译修复单独位于 `44c7f59`，不能把该修复解释为发现功能增量。[验证报告](docs/mqtt-discovery-validation.md)记录本次数据、MQTT 配置及板端待验收事项。

## 烧录与清理

连接实际板卡并确认串口与 FQBN 后：

```sh
make upload PORT=/dev/ttyUSB0
# 本机 macOS 的串口名称通常为 /dev/cu.*，请替换成实际设备。
```

`make clean` 清理所选 `BUILD_DIR` 下的 `objects/`、`sketch/`、`firmware/` 和 `compile.log`，保留独立工具链、测量报告及其他构建目录。所有 `build/` 输出和本地 `config.h` 均由 Git 忽略。
