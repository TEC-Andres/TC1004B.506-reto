/*
#   jared helpers: pins, the HF reader/servo and the allowed-card list of the RFID node.
#   The access and servo logic lives in jared.cpp.
#
#   Copyright (C) Tecnólogico de Monterrey
#
#   Archivo: jared.h
*/
#pragma once
#include <Arduino.h>
#include <EEPROM.h>
#include <ESP8266WiFi.h>

#include "PuertaHf.h"
#include "Tarjetas.h"
#include "helperSQL.h"   // readCards (WiFi and DB credentials in secrets.h)

// ---------------- Conexiones del NodeMCU ----------------
//  MFRC522 (SPI)   SCK  -> D5      MISO -> D6      MOSI -> D7
//                  SDA  -> D8      RST  -> D0
//  Servo           senal -> RX (GPIO3)
const uint8_t SS_PIN = D8;
const uint8_t RST_PIN = D0;
const uint8_t SERVO_PIN = 3;    // pin "RX" de la placa (GPIO3)

PuertaHf puerta(SS_PIN, RST_PIN, SERVO_PIN);

// ---------------- TARJETAS AUTORIZADAS ----------------
// Read from the database over WiFi (no master needed). The last list is kept in flash,
// so the box still opens after a reboot without network.
// shortcut: no expiry, while the box is offline a revoked card keeps working

constexpr uint32_t EEPROM_MAGIA = 0x544E4532;     // "TNE2"
constexpr uint32_t CONSULTA_MS = 10000;           // how often the list is refreshed
constexpr uint32_t REINTENTO_MS = 30000;          // slower after a failure: each try blocks the box

struct Guardado {
    uint32_t magia;
    Tarjetas::Lista lista;
};

Tarjetas::Lista permitidas{};

// true: la lista sale de la base de datos por WiFi (y el nodo se mueve al canal del router).
// false: solo valen las tarjetas de TARJETAS_FIJAS, sin WiFi.
// Altas desde el dashboard (Usuarios > Agregar): llegan aqui en <= CONSULTA_MS, sin recompilar.
const bool USAR_BASE_DE_DATOS = true;

struct TarjetaFija {
    const char *uid;      // 8 digitos hex (RFID.tarjetaID)
    const char *nombre;   // maximo 16 caracteres (una linea de la LCD)
};
// Con base de datos solo se usan si la flash esta vacia (primer arranque sin red).
const TarjetaFija TARJETAS_FIJAS[] = {
    {"72028DC3", "Jared"},
    {"526B84C3", "Diego"}
};

void loadFixedCards() {
    permitidas = {};
    
    for (const TarjetaFija &f : TARJETAS_FIJAS) {
        Tarjetas::Tarjeta t{};
        if (!Tarjetas::desdeHex(f.uid, t) || permitidas.n >= Tarjetas::MAX_TARJETAS) {
            Serial.printf("Tarjeta fija invalida: %s\n", f.uid);
            continue;
        }
        strlcpy(t.nombre, f.nombre, sizeof t.nombre);
        permitidas.tarjetas[permitidas.n++] = t;
    }
    Serial.printf("Tarjetas fijas: %u\n", permitidas.n);
}

void loadCards() {
    static Guardado g;
    EEPROM.begin(sizeof g);
    EEPROM.get(0, g);
    if (g.magia != EEPROM_MAGIA || g.lista.n > Tarjetas::MAX_TARJETAS) {
        loadFixedCards();   // never read from the DB yet: at least the fixed cards open
        return;
    }
    permitidas = g.lista;
    Serial.printf("Tarjetas guardadas: %u\n", permitidas.n);
}

// ocupada: la puerta esta desbloqueada o abierta (la consulta bloquea la caja).
void refreshCards(uint8_t ctrl, bool ocupada) {
    static uint32_t ultima = 0, espera = 0;
    // The query blocks, so never while the door is unlocked.
    if (!USAR_BASE_DE_DATOS || ocupada || WiFi.status() != WL_CONNECTED || millis() - ultima < espera) return;

    static Tarjetas::Lista nueva;
    const bool ok = helperSQL::readCards(ctrl, nueva);
    ultima = millis();
    espera = ok ? CONSULTA_MS : REINTENTO_MS;
    if (!ok) {
        Serial.println("No se pudo leer la lista de tarjetas");
        return;
    }
    if (Tarjetas::iguales(nueva, permitidas)) return;   // write flash only on real changes (it wears out)

    permitidas = nueva;
    static Guardado g;
    g.magia = EEPROM_MAGIA;
    g.lista = permitidas;
    EEPROM.put(0, g);
    if (!EEPROM.commit()) Serial.println("No se pudo guardar la lista de tarjetas");
    Serial.printf("Lista de tarjetas actualizada: %u\n", permitidas.n);
}

const char *identify(const uint8_t *id, uint8_t len) { return Tarjetas::buscar(permitidas, id, len); }
