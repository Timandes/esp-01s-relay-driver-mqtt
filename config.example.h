/*
   Copyright 2025 Timandes White

   Licensed under the Apache License, Version 2.0 (the "License");
   you may not use this file except in compliance with the License.
   You may obtain a copy of the License at

       http://www.apache.org/licenses/LICENSE-2.0

   Unless required by applicable law or agreed to in writing, software
   distributed under the License is distributed on an "AS IS" BASIS,
   WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
   See the License for the specific language governing permissions and
   limitations under the License.
 */


#ifndef CONFIG_H
#define CONFIG_H

#include <Arduino.h>

// 热点配网默认关闭；开启后目标 WiFi 由网页配置，不写入固件。
//#define WIFI_PROVISIONING_ENABLED
#ifdef WIFI_PROVISIONING_ENABLED
const char *WIFI_CONFIG_AP_PASSWORD = ""; // 必填，8–63 个 ASCII 字符
const char *WIFI_CONFIG_MQTT_COMMAND_TOPIC = "devices/device001/wifi/cmd";
const uint32_t WIFI_CONFIG_OFFLINE_TIMEOUT_MS = 180000;
const uint32_t WIFI_CONFIG_PORTAL_TIMEOUT_MS = 600000;
const uint32_t WIFI_CONFIG_CONNECT_TIMEOUT_MS = 30000;
const uint32_t WIFI_CONFIG_STABLE_TIME_MS = 10000;
#else
const char *WIFI_SSID = "";
const char *WIFI_PASSWD = "";
#endif

// 手工地址模式：主机名/IP 与端口分开配置。
const char *MQTT_HOST = "192.168.1.2";
#define MQTT_PORT 1883

// 同一广播域内异步发现 _mqtt._tcp.local，默认关闭。
//#define MQTT_MDNS_DISCOVERY_ENABLED
// 留空接受首个完整候选；非空精确匹配服务实例名（不是主机名）。
const char *MQTT_MDNS_SERVICE_INSTANCE = "";

// 与地址模式独立；启用后允许显式空密码，不会降级为匿名。
//#define MQTT_AUTH_ENABLED
const char *MQTT_USERNAME = "";
const char *MQTT_PASSWORD = "";

const uint16_t MQTT_PAYLOAD_BUF_SIZE = 512;

// 命令订阅
const char *MQTT_COMMAND_TOPIC = "hello/esp8266/command";

// 状态发布
uint32_t TOPIC_STATUS_PUBLISH_INTERVAL_IN_MILLIS = 10000;
const char *MQTT_STATUS_TOPIC = "hello/esp8266/status";

const uint8_t CLOSE_STATE = LOW;
const uint8_t INITIAL_STATE = CLOSE_STATE;

const uint8_t ON_BOARD_LED_NORMAL_STATE = LOW;

const uint8_t OUTPUT_PIN = 0;

#define COMPUTER_ON_ENABLED
const unsigned long COMPUTER_ON_INTERVAL = 200;

//#define HOME_ASSISTANT_MQTT_DISCOVER_ENABLED
const char *HOME_ASSISTANT_TOPIC_PREFIX = "homeassistant";
const char *HOME_ASSISTANT_OBJECT_ID = "esp8266";
const char *HOME_ASSISTANT_NAME = "ESP8266";
uint32_t HOME_ASSISTANT_TOPIC_PUBLISH_INTERVAL_IN_MILLIS = 10000;
const char *HOME_ASSISTANT_DEVICE_IDENTIFIER = "hello";
const char *HOME_ASSISTANT_DEVICE_NAME = "Hello";

//#define PWM_ENABLED
const char *  PWM_MQTT_COMMAND_TOPIC = "hello/pwm/cmd";
uint32_t      PWM_TOPIC_STATUS_PUBLISH_INTERVAL_IN_MILLIS = 10000;
const char *  PWM_MQTT_STATUS_TOPIC = "hello/pwm/status";
const uint8_t PWM_OUTPUT_PIN = 3;
const char *  PWM_HOME_ASSISTANT_OBJECT_ID = "pwm";
const char *  PWM_HOME_ASSISTANT_NAME = "pwm";

//#define TACHO_ENABLED
const uint8_t TACHO_INPUT_PIN = 0; // D0引脚用于TACHO输入
uint32_t      TACHO_TOPIC_STATUS_PUBLISH_INTERVAL_IN_MILLIS = 10000;
const char*   TACHO_MQTT_COMMAND_TOPIC = "hello/tacho/cmd"; // 没有用处
const char *  TACHO_MQTT_STATUS_TOPIC = "hello/tacho/status";
const char *  TACHO_HOME_ASSISTANT_OBJECT_ID = "tacho";
const char *  TACHO_HOME_ASSISTANT_NAME = "tacho";

#endif
