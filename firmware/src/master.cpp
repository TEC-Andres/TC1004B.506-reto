/*
#   ESP-NOW master: receives packets from every slave, prints who sent them
#   and how many slaves are online.
#
#   Copyright (C) Tecnólogico de Monterrey
#
#   Archivo: master.cpp
*/
#include <Arduino.h>
#include <ESP8266WiFi.h>
#include <espnow.h>
#include <Schedule.h>

#include "helpers/master.h"

constexpr uint8_t  CHANNEL = 1;          // must match slaves (and the router's channel when WiFi is up)

// Task: print received data, detect disconnects, heartbeat.
bool printTask() {
    while (tail != head) {
        const Msg &m = queue[tail];
        if (m.len == BINARY_LEN) {
            processBinary(m);
        } else if (Slave *s = track(m, m.pkt.name)) {
            if (m.pkt.data[0])
                Serial.printf("[%s] count=%u data=\"%s\" | %u online\n", s->name, m.pkt.count, m.pkt.data, onlineCount());
            else
                Serial.printf("[%s] count=%u | %u online\n", s->name, m.pkt.count, onlineCount());
        }
        tail = (tail + 1) % QSIZE;
    }

    for (uint8_t i = 0; i < slaveCount; i++) {
        Slave &s = slaves[i];
        if (s.online && millis() - s.lastSeen > TIMEOUT_MS) {
            s.online = false;
            Serial.printf("<<< %s disconnected | %u online\n", s.name, onlineCount());
        }
    }

    static uint32_t lastBeat = 0;
    if (millis() - lastBeat >= 5000) {   // heartbeat so a quiet master doesn't look frozen
        lastBeat = millis();
        Serial.printf("[master] %u slave(s) online, %u seen total\n", onlineCount(), slaveCount);
    }
    if (dropped) {
        Serial.printf("Dropped %u packets\n", dropped);
        dropped = 0;
    }
    return true;
}

void setup() {
    Serial.begin(115200);

    helperSQL::connectWiFi(CHANNEL);   // falls back to CHANNEL without WiFi

    if (esp_now_init() != 0) {
        Serial.println("ESP-NOW init failed, restarting");
        delay(1000);
        ESP.restart();
    }
    esp_now_set_self_role(ESP_NOW_ROLE_SLAVE);
    esp_now_register_recv_cb(onRecv);

    Serial.printf("Master %s ready on channel %u\n", WiFi.macAddress().c_str(), wifi_get_channel());

    // shortcut: ESP8266 Arduino core has no FreeRTOS; this is the core's cooperative scheduler. Use an ESP32 for real preemptive tasks.
    schedule_recurrent_function_us(printTask, 5000);   // 5 ms
}

void loop() {
    helperSQL::flush();   // blocks on the network every 5 s, so it can't be a recurrent task
}
