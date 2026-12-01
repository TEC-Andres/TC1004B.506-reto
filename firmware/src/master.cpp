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
#include "BinarySerialization.h"
#include "CajaProtocolo.h"
#include "Tarjetas.h"
#include "helperSQL.h"

constexpr uint8_t  CHANNEL = 1;          // must match slaves (and the router's channel when WiFi is up)
constexpr uint8_t  QSIZE = 8;
constexpr uint8_t  MAX_SLAVES = 8;
constexpr uint32_t TIMEOUT_MS = 3000;    // slaves send every 1 s; 3 missed = offline

struct Packet {          // must match slave.cpp
    char name[16];
    uint32_t count;
    char data[200];
};

constexpr uint8_t BINARY_LEN = BinarySerialization::TAM;   // 128-bit EstadoNodo from BinarySerialization senders

struct Msg {
    uint8_t mac[6];
    uint8_t len;
    union {               // union keeps raw aligned for the Packet cast
        Packet pkt;
        uint8_t raw[sizeof(Packet)];
    };
};

struct Slave {
    uint8_t mac[6];
    char name[16];
    uint32_t lastSeen;
    bool online;
};

// Ring buffer: the receive callback only copies, the print task does the slow Serial work.
// ESP8266 WiFi callbacks don't preempt loop/scheduled tasks, so plain indices are enough.
Msg queue[QSIZE];
volatile uint8_t head = 0, tail = 0;
volatile uint32_t dropped = 0;

Slave slaves[MAX_SLAVES];
uint8_t slaveCount = 0;

void onRecv(uint8_t *mac, uint8_t *data, uint8_t len) {
    if (len == CajaProtocolo::TAM) return;   // mensajes directos entre nodos (no son para la base de datos)
    uint8_t next = (head + 1) % QSIZE;
    bool textPacket = len > offsetof(Packet, data) && len <= sizeof(Packet);
    if ((len != BINARY_LEN && !textPacket) || next == tail) {
        dropped++;   // malformed packet or queue full
        return;
    }
    Msg &m = queue[head];
    memcpy(m.mac, mac, 6);
    m.len = len;
    memcpy(m.raw, data, len);
    if (textPacket) {   // never trust the sender's terminators
        m.pkt.name[sizeof m.pkt.name - 1] = '\0';
        m.raw[len - 1] = '\0';
    }
    head = next;
}

uint8_t onlineCount() {
    uint8_t n = 0;
    for (uint8_t i = 0; i < slaveCount; i++) n += slaves[i].online;
    return n;
}

// Finds or registers the sender and marks it online.
Slave *track(const Msg &m, const char *name) {
    Slave *s = nullptr;
    for (uint8_t i = 0; i < slaveCount && !s; i++)
        if (!memcmp(slaves[i].mac, m.mac, 6)) s = &slaves[i];
    if (!s) {
        if (slaveCount == MAX_SLAVES) return nullptr;
        s = &slaves[slaveCount++];
        memcpy(s->mac, m.mac, 6);
        s->online = false;
    }
    strlcpy(s->name, name, sizeof s->name);
    s->lastSeen = millis();
    if (!s->online) {
        s->online = true;
        Serial.printf(">>> %s connected (%02X:%02X:%02X:%02X:%02X:%02X) | %u online\n",
                      s->name, m.mac[0], m.mac[1], m.mac[2], m.mac[3], m.mac[4], m.mac[5], onlineCount());
    }
    return s;
}

// Task: print received data, detect disconnects, heartbeat.
bool printTask() {
    while (tail != head) {
        const Msg &m = queue[tail];
        if (m.len == BINARY_LEN) {
            EstadoNodo e = BinarySerialization::deserializar(m.raw);
            helperSQL::registrar(e);   // RAM only; written to the DB every 5 s from loop()
            char name[16], bits[BINARY_LEN * 8 + 1];
            snprintf(name, sizeof name, "Ctrl-%u", (unsigned)e.controladorID);
            BinarySerialization::aBits(m.raw, bits);
            if (Slave *s = track(m, name)) {
                Serial.printf("[%s] RX 128b: %s | %u online\n", s->name, bits, onlineCount());
                Serial.print("   ");
                // the 32/64-bit tarjeta halves are printed as hex below (ESP8266 printf has no reliable %llu)
#define X_PRINT(nombre, bits) if (bits <= 10) Serial.printf(" " #nombre "=%u", (unsigned)e.nombre);
                ESTADO_CAMPOS(X_PRINT)
#undef X_PRINT
                if (e.tarjetaAlta || e.tarjetaBaja) {   // only the RFID box fills tarjeta
                    char hex[25];
                    BinarySerialization::tarjetaHex(e, hex);
                    Serial.printf(" tarjeta=%s -> %s", hex, e.autorizado ? "autorizado" : "denegado");
                }
                Serial.println();
            }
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

    helperSQL::conectarWiFi(CHANNEL);   // falls back to CHANNEL without WiFi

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
    helperSQL::enviar();   // blocks on the network every 5 s, so it can't be a recurrent task
}
