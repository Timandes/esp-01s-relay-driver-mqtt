/*
   Copyright 2025 Timandes White

   Licensed under the Apache License, Version 2.0 (the "License");
   you may not use this file except in compliance with the License.
   You may obtain a copy of the License at

       http://www.apache.org/licenses/LICENSE-2.0

   Unless required by applicable law or agreed to in writing, software
   distributed under the License is distributed on an "AS IS" BASIS,
   WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
   See the License for the specific language governing perm:\Arduino\Projects\wake-up\config.hmissions and
   limitations under the License.
 */


#include<ArduinoJson.h>
#include<ESP8266WiFi.h>
#include<PubSubClient.h>
#include<Ticker.h>
#include"config.h"

#define FIRMWARE_VERSION "0.5.0"

#ifdef HOME_ASSISTANT_MQTT_DISCOVER_ENABLED

void mqttTimeUp();

Ticker timer4MqttDiscovery;
#endif

void mqttStatusPubTimeUp();
Ticker timer4MqttStatusPub;

#ifdef TACHO_ENABLED
#include"tacho.h"
#endif

#ifdef PWM_ENABLED
#define USING_MICROS_RESOLUTION       true

#include <ESP8266_PWM.h>

#define HW_TIMER_INTERVAL_US      20L

volatile uint32_t pwm_start_micro = 0;

// Init ESP8266Timer
ESP8266Timer pwm_timer;

// Init ESP8266_pwm_control
ESP8266_PWM pwm_control;

void pwm_mqtt_status_pub_time_up();
Ticker pwm_status_pub_timer;

// PWM相关全局变量
float pwm_current_value = 0;
int pwm_channel_no = -1;

// PWM函数声明
void pwm_init();
void pwm_set(float value);
String pwm_read_status_string();
void pwm_pub_status();
void pwm_mqtt_status_pub_time_up();
void pwm_init_home_assistant_device();
#endif

#define GPIO OUTPUT_PIN

// 定义板载LED的管脚
#ifdef D9
#define ON_BOARD_LED D9
#endif
#ifdef LED_BUILTIN
#define ON_BOARD_LED LED_BUILTIN
#endif

#define LOOP_INTERVAL 10

// 定义开关状态值
#define OFF_STATE CLOSE_STATE
#define ON_STATE !OFF_STATE

WiFiClient wiFiClient;
PubSubClient client(wiFiClient);


void provisioningBegin();
void provisioningProcess();

void initWifiSta() {
#ifdef WIFI_PROVISIONING_ENABLED
  provisioningBegin();
#else
  WiFi.persistent(false);
  WiFi.mode(WIFI_STA);
  WiFi.setAutoReconnect(true);
  WiFi.begin(WIFI_SSID, WIFI_PASSWD);
  Serial.println("Preparing Wi-Fi");
#endif
}

String toString(byte *c, unsigned int len) {
  String retval;
  for (int i=0; i<len; ++i) {
    retval += (char)c[i];
  }
  return retval;
}

void turnOn() {
  digitalWrite(GPIO, ON_STATE);
  Serial.print("GPIO ");
  Serial.print(GPIO);
  Serial.print(" ");
  Serial.println(ON_STATE);
  pubStatus();
}

void turnOff() {
  digitalWrite(GPIO, OFF_STATE);
  Serial.print("GPIO ");
  Serial.print(GPIO);
  Serial.print(" ");
  Serial.println(OFF_STATE);
  pubStatus();
}

void switchOnComputer() {
  Serial.print("Switching on computer(");
  Serial.print(ON_STATE);
  Serial.print(" -> ");
  Serial.print(OFF_STATE);
  Serial.print(")...");

  turnOn();
  delay(200);
  turnOff();

  Serial.println("DONE");
}

#ifdef WIFI_PROVISIONING_ENABLED
bool provisioningHandleMqttCommand(const char*,const byte*,unsigned int);
#endif
void mqttMessageArrived(char *topic, byte *payload, unsigned int payloadLen) {
#ifdef WIFI_PROVISIONING_ENABLED
  if (provisioningHandleMqttCommand(topic, payload, payloadLen)) return;
#endif
  String message = toString(payload, payloadLen);
  Serial.print("Got message: ");
  Serial.println(message);

  if (message == "ON" || message == "on") {
    turnOn();
  } else if (message == "OFF" || message == "off") {
    turnOff();
  } else if (message == "ComputerOn") {
#ifdef COMPUTER_ON_ENABLED
    switchOnComputer();
#endif
#ifdef PWM_ENABLED
  } else if (strcmp(topic, PWM_MQTT_COMMAND_TOPIC) == 0) {
    // 处理 PWM 命令
    float value = message.toFloat();
    pwm_set(value);
#endif
  }
}

String macToStr(const uint8_t* mac){
  String result;
  for (int i = 0; i < 6; ++i) {
    result += String(mac[i], 16);
    if (i < 5)
      result += ':';
  }
  return result;
}

void initMqtt() {
  client.setBufferSize(MQTT_PAYLOAD_BUF_SIZE);
  client.setCallback(mqttMessageArrived);
}

String composeClientId() {
  uint8_t mac[6];
  WiFi.macAddress(mac);
  String clientId;
  clientId += "esp-";
  clientId += macToStr(mac);
  return clientId;
}

bool subscribeMqttTopic() {
  if (!client.subscribe(MQTT_COMMAND_TOPIC)) return false;
#ifdef WIFI_PROVISIONING_ENABLED
  if (!client.subscribe(WIFI_CONFIG_MQTT_COMMAND_TOPIC)) return false;
#endif
#ifdef PWM_ENABLED
  if (!client.subscribe(PWM_MQTT_COMMAND_TOPIC)) return false;
#endif
  return true;
}

#include "mqtt_runtime.h"
#include "wifi_provisioning_runtime.h"

void toggleGpio() {
  Serial.println("Toggling GPIO...");
  digitalWrite(GPIO, !digitalRead(GPIO));
}

void initGpio() {
  pinMode(GPIO, OUTPUT);
  digitalWrite(GPIO, INITIAL_STATE);
  //ticker.attach(1, toggleGpio);
}

void initLed(uint8_t pin) {
  pinMode(pin, OUTPUT);
  digitalWrite(pin, HIGH);
}

#ifdef HOME_ASSISTANT_MQTT_DISCOVER_ENABLED
void initHomeAssistantDevice() {
  String topic = HOME_ASSISTANT_TOPIC_PREFIX;
  topic += "/switch/";
  topic += HOME_ASSISTANT_OBJECT_ID;
  topic += "/config";

  Serial.print("Publishing to Topic: ");
  Serial.println(topic);

  DynamicJsonDocument doc(1024);
  doc["name"] = HOME_ASSISTANT_NAME;
  doc["device_class"] = "switch";
  doc["state_topic"] = MQTT_STATUS_TOPIC;
  doc["command_topic"] = MQTT_COMMAND_TOPIC;
  doc["object_id"] = HOME_ASSISTANT_OBJECT_ID;
  doc["unique_id"] = HOME_ASSISTANT_OBJECT_ID;
  doc["device"]["identifiers"][0] = HOME_ASSISTANT_DEVICE_IDENTIFIER;
  doc["device"]["name"] = HOME_ASSISTANT_DEVICE_NAME;
  doc["device"]["manufacturer"] = "Timandes White";

  String payload = "";
  serializeJson(doc, payload);
  boolean r = client.publish_P(topic.c_str(), payload.c_str(), false);
  if (r) {
    Serial.print("Message published: ");
  } else {
    Serial.print("Message publishing failed: ");
  }
  Serial.println(payload);
  Serial.print("payload.len=");
  Serial.println(payload.length());
}
#endif

String readStatusString() {
  int status = digitalRead(GPIO);
  if (status == ON_STATE) {
    return "ON";
  } else {
    return "OFF";
  }
}

void pubStatus() {
  Serial.print("Publishing to Topic: ");
  Serial.println(MQTT_STATUS_TOPIC);

  String payload = readStatusString();
  boolean r = client.publish_P(MQTT_STATUS_TOPIC, payload.c_str(), false);
  if (r) {
    Serial.print("Message published: ");
  } else {
    Serial.print("Message publishing failed: ");
  }
  Serial.println(payload);
  Serial.print("payload.len=");
  Serial.println(payload.length());
}

#ifdef PWM_ENABLED
void IRAM_ATTR pwm_timer_handler()
{
    pwm_control.run();
}

void pwm_init() {
    // Interval in microsecs
    if (pwm_timer.attachInterruptInterval(HW_TIMER_INTERVAL_US, pwm_timer_handler))
    {
        pwm_start_micro = micros();
        Serial.print(F("Starting pwm_timer OK, micros() = ")); Serial.println(pwm_start_micro);
    }
    else {
        Serial.println(F("Can't set pwm_timer. Select another freq. or timer"));
    }

    pwm_set(45.0);
}

void pwm_set(float value) {
    if (pwm_channel_no >= 0) {
        pwm_control.deleteChannel((uint8_t) pwm_channel_no);
    }
    uint32_t freq = 500;
    // You can use this with PWM_Freq in Hz
    pwm_channel_no = pwm_control.setPWM(PWM_OUTPUT_PIN, freq, value);
    mqttLedSetPwmError(pwm_channel_no < 0);
    pwm_current_value = value;

    pwm_pub_status();
}

String pwm_read_status_string() {
    return String(pwm_current_value);
}

void pwm_pub_status() {
    Serial.print("Publishing to PWM Topic: ");
    Serial.println(PWM_MQTT_STATUS_TOPIC);

    String payload = pwm_read_status_string();
    boolean r = client.publish_P(PWM_MQTT_STATUS_TOPIC, payload.c_str(), false);
    if (r) {
        Serial.print("PWM Message published: ");
    } else {
        Serial.print("PWM Message publishing failed: ");
    }
    Serial.println(payload);
    Serial.print("payload.len=");
    Serial.println(payload.length());
}

volatile bool pwmStatusDue = false;
void pwm_mqtt_status_pub_time_up() {
    pwmStatusDue = true;
}

#ifdef HOME_ASSISTANT_MQTT_DISCOVER_ENABLED
void pwm_init_home_assistant_device() {
    String topic = HOME_ASSISTANT_TOPIC_PREFIX;
    topic += "/number/";
    topic += PWM_HOME_ASSISTANT_OBJECT_ID;
    topic += "/config";

    Serial.print("Publishing to PWM Topic: ");
    Serial.println(topic);

    DynamicJsonDocument doc(1024);
    doc["name"] = PWM_HOME_ASSISTANT_NAME;
    doc["state_topic"] = PWM_MQTT_STATUS_TOPIC;
    doc["command_topic"] = PWM_MQTT_COMMAND_TOPIC;
    doc["object_id"] = PWM_HOME_ASSISTANT_OBJECT_ID;
    doc["unique_id"] = PWM_HOME_ASSISTANT_OBJECT_ID;
    doc["device"]["identifiers"][0] = HOME_ASSISTANT_DEVICE_IDENTIFIER;
    doc["device"]["name"] = HOME_ASSISTANT_DEVICE_NAME;
    doc["device"]["manufacturer"] = "Timandes White";
    doc["min"] = 0.0;
    doc["max"] = 100.0;
    doc["step"] = 1;
    doc["mode"] = "slider";

    String payload = "";
    serializeJson(doc, payload);
    boolean r = client.publish_P(topic.c_str(), payload.c_str(), false);
    if (r) {
        Serial.print("PWM Message published: ");
    } else {
        Serial.print("PWM Message publishing failed: ");
    }
    Serial.println(payload);
    Serial.print("payload.len=");
    Serial.println(payload.length());
}
#endif
#endif

volatile bool homeAssistantDue = false;
volatile bool mqttStatusDue = false;
void mqttTimeUp() { homeAssistantDue = true; }
void mqttStatusPubTimeUp() { mqttStatusDue = true; }

void publishDueStatus() {
#ifdef HOME_ASSISTANT_MQTT_DISCOVER_ENABLED
  if (homeAssistantDue) {
    homeAssistantDue = false;
    initHomeAssistantDevice();
#ifdef WIFI_PROVISIONING_ENABLED
    provisioningPublishHomeAssistantButton();
#endif
#ifdef PWM_ENABLED
    pwm_init_home_assistant_device();
#endif
#ifdef TACHO_ENABLED
    tacho_init_home_assistant_device();
#endif
  }
#endif
  if (mqttStatusDue) { mqttStatusDue = false; pubStatus(); }
#ifdef PWM_ENABLED
  if (pwmStatusDue) { pwmStatusDue = false; pwm_pub_status(); }
#endif
#ifdef TACHO_ENABLED
  if (tachoStatusDue) { tachoStatusDue = false; tacho_pub_status(); }
#endif
}

void setup() {
  Serial.begin(115200);
  Serial.println("");

  Serial.print(F("\nStarting wake-up on ")); Serial.println(ARDUINO_BOARD);
  Serial.print(F("Firmware version = ")); Serial.println(F(FIRMWARE_VERSION));
#ifdef PWM_ENABLED
  Serial.println(ESP8266_PWM_VERSION);
#endif
  Serial.print(F("CPU Frequency = ")); Serial.print(F_CPU / 1000000); Serial.println(F(" MHz"));

#ifdef ON_BOARD_LED
  initLed(ON_BOARD_LED);
  mqttLedBegin();
#endif
  initGpio();
#ifdef PWM_ENABLED
  pwm_init();
#endif
  initMqtt();
  mqttRuntimeBegin();
  initWifiSta();

#ifdef HOME_ASSISTANT_MQTT_DISCOVER_ENABLED
  timer4MqttDiscovery.attach_ms(HOME_ASSISTANT_TOPIC_PUBLISH_INTERVAL_IN_MILLIS, mqttTimeUp);
#endif
  timer4MqttStatusPub.attach_ms(TOPIC_STATUS_PUBLISH_INTERVAL_IN_MILLIS, mqttStatusPubTimeUp);

#ifdef PWM_ENABLED
  pwm_status_pub_timer.attach_ms(PWM_TOPIC_STATUS_PUBLISH_INTERVAL_IN_MILLIS, pwm_mqtt_status_pub_time_up);
#endif

#ifdef TACHO_ENABLED
  tacho_init(TACHO_INPUT_PIN);
#endif
}

void loop() {
#ifdef WIFI_PROVISIONING_ENABLED
  provisioningProcess();
#endif
  mqttRuntimeTick();
  if (mqttRuntimeReady()) {
    client.loop();
    if (mqttRuntimeReady()) publishDueStatus();
  }

  //tacho_loop();// REMOVEME:
  delay(LOOP_INTERVAL);
}
