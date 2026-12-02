/*
#   master helpers: receive queue, slave tracking and packet printing of the ESP-NOW master.
#
#   Copyright (C) Tecnólogico de Monterrey
#
#   Archivo: master.h
*/
#pragma once
#include <Arduino.h>

#include "BinarySerialization.h"
#include "CajaProtocolo.h"
#include "Tarjetas.h"    // used by helperSQL.h; PlatformIO only finds libs included from src/
#include "helperSQL.h"

constexpr uint8_t  QSIZE = 16;           // 3 slaves x 10 packets/s plus node-to-node traffic
constexpr uint8_t  MAX_SLAVES = 8;
constexpr uint32_t TIMEOUT_MS = 3000;    // slaves send every 0.1 s; 3 s of silence = offline

struct Packet {          // text packets from test/sendMessages/slave.cpp
    char name[16];
    uint32_t count;
    char data[200];
};

constexpr uint8_t BINARY_LEN = BinarySerialization::TAM;   // 128-bit packet of every slave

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
    uint8_t ultimo[BINARY_LEN];   // last 128-bit packet printed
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
        memset(s->ultimo, 0, sizeof s->ultimo);   // print the first packet after (re)connecting
        Serial.printf(">>> %s connected (%02X:%02X:%02X:%02X:%02X:%02X) | %u online\n",
                      s->name, m.mac[0], m.mac[1], m.mac[2], m.mac[3], m.mac[4], m.mac[5], onlineCount());
    }
    return s;
}

// Decodes one slave packet, stores it for the DB (RAM only; written every 3 s from loop())
// and prints it when it changed: 30 packets/s on Serial would starve the radio.
template <class T> void process(const Msg &m, const char *nodo) {
    T e;
    BinarySerialization::deserialize(m.raw, e);
    helperSQL::record(e);

    char name[16];
    snprintf(name, sizeof name, "%s-%u", nodo, (unsigned)e.controladorID);
    Slave *s = track(m, name);
    if (!s || !memcmp(s->ultimo, m.raw, BINARY_LEN)) return;
    memcpy(s->ultimo, m.raw, BINARY_LEN);

    char bits[BINARY_LEN * 8 + 1];
    BinarySerialization::toBits(m.raw, bits);
    Serial.printf("[%s] RX 128b: %s | %u online\n   ", s->name, bits, onlineCount());
    BinarySerialization::forEachField(e, [](const char *campo, uint64_t v, uint8_t bits) {
        if (bits == 32) Serial.printf(" %s=%08lX", campo, (unsigned long)v);   // card UID in hex
        else Serial.printf(" %s=%lu", campo, (unsigned long)v);
    });
    Serial.println();
}

void processBinary(const Msg &m) {
    switch (BinarySerialization::packetType(m.raw)) {
        case BinarySerialization::TIPO_SENSORES: process<BinarySerialization::Sensores>(m, "Sensores"); break;
        case BinarySerialization::TIPO_RFID: process<BinarySerialization::Rfid>(m, "RFID"); break;
        case BinarySerialization::TIPO_INVENTARIO: process<BinarySerialization::Inventario>(m, "Inv"); break;
        case BinarySerialization::TIPO_EVENTO_INVENTARIO: process<BinarySerialization::EventoInventario>(m, "Inv"); break;
        default: dropped++; break;   // unknown tipo
    }
}
