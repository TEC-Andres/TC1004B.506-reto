/*
#   ESP-NOW slave: counts every second and forwards SoftwareSerial lines to the master.
#   Same binary for every slave; each one names itself from its chip ID (e.g. "Node-1A2B3C").
#
#   Copyright (C) Tecnólogico de Monterrey
#
#   Archivo: slave.cpp
*/
#include <Arduino.h>
#include <ESP8266WiFi.h>
#include <espnow.h>
#include <SoftwareSerial.h>
#include <Schedule.h>

constexpr uint8_t  PINRX = D6;
constexpr uint8_t  PINTX = D5;
constexpr uint32_t SENSOR_BAUD = 9600;
constexpr uint8_t  CHANNEL = 1;   // must match master
// Broadcast so slaves don't need the master's MAC and all run the same code.
uint8_t BROADCAST[] = {0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF};

struct Packet {          // must match master.cpp; ESP-NOW payload max is 250 bytes
    char name[16];
    uint32_t count;
    char data[200];
};

SoftwareSerial sensor(PINRX, PINTX);
Packet pkt;
char line[sizeof pkt.data];
size_t len = 0;
bool ready = false;

void sendPacket(const char *data) {
    strlcpy(pkt.data, data, sizeof pkt.data);
    esp_now_send(BROADCAST, reinterpret_cast<uint8_t*>(&pkt), offsetof(Packet, data) + strlen(pkt.data) + 1);
    Serial.printf("TX %s count=%u %s\n", pkt.name, pkt.count, pkt.data);
}

// Task 1: count and send every second (also acts as the "I'm alive" signal for the master).
bool countTask() {
    pkt.count++;
    sendPacket("");
    return true;   // keep task alive
}

// Task 2: drain SoftwareSerial into a line buffer.
bool readTask() {
    while (!ready && sensor.available()) {
        char c = sensor.read();
        if (c == '\r') continue;
        if (c != '\n') line[len++] = c;
        if ((c == '\n' && len) || len == sizeof line - 1) {
            line[len] = '\0';
            ready = true;
        }
    }
    return true;
}

// Task 3: send a completed SoftwareSerial line.
bool sendTask() {
    if (!ready) return true;
    sendPacket(line);
    len = 0;
    ready = false;
    return true;
}

void setup() {
    Serial.begin(115200);
    sensor.begin(SENSOR_BAUD);
    snprintf(pkt.name, sizeof pkt.name, "Node-%06X", ESP.getChipId());

    WiFi.persistent(false);
    WiFi.mode(WIFI_STA);
    WiFi.disconnect();
    wifi_set_channel(CHANNEL);

    if (esp_now_init() != 0) {
        Serial.println("ESP-NOW init failed, restarting");
        delay(1000);
        ESP.restart();
    }
    esp_now_set_self_role(ESP_NOW_ROLE_CONTROLLER);
    esp_now_add_peer(BROADCAST, ESP_NOW_ROLE_SLAVE, CHANNEL, nullptr, 0);

    Serial.printf("%s (%s) ready\n", pkt.name, WiFi.macAddress().c_str());

    // shortcut: ESP8266 Arduino core has no FreeRTOS; these are the core's cooperative tasks. Use an ESP32 for real preemptive tasks.
    schedule_recurrent_function_us(countTask, 1000000);  // 1 s
    schedule_recurrent_function_us(readTask, 1000);      // 1 ms
    schedule_recurrent_function_us(sendTask, 10000);     // 10 ms
}

void loop() {}   // tasks run from the core scheduler after each loop()
