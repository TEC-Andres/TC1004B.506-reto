/*
#   inventario helpers: pins and drivers of the display/inventory node (YRM100 + LCD).
#   The phase state machine lives in inventario.cpp.
#
#   Copyright (C) Tecnólogico de Monterrey
#
#   Archivo: inventario.h
*/
#pragma once
#include <Arduino.h>
#include <LiquidCrystal_I2C.h>
#include <SoftwareSerial.h>
#include <Wire.h>

#include "InventarioUhf.h"
#include "YRM100.h"

// ---------------- Conexiones del NodeMCU ----------------
//  LCD I2C         SDA  -> D2      SCL  -> D1
//  YRM100          TXD  -> D4      RXD  -> D3      EN -> 3.3V
const uint8_t LCD_SDA_PIN = D2;
const uint8_t LCD_SCL_PIN = D1;
const uint8_t UHF_RX_PIN = D4;  // el NodeMCU recibe del TXD del YRM100
const uint8_t UHF_TX_PIN = D3;  // el NodeMCU manda al RXD del YRM100

const uint32_t UHF_BAUD_FABRICA = 115200;  // velocidad con la que viene el YRM100
const uint32_t UHF_BAUD = 38400;           // mas lenta: el WiFi no corrompe el SoftwareSerial
const int UHF_RX_BUFFER = 512;             // grande, para no perder bytes mientras se escribe la LCD

SoftwareSerial uhfSerial;
YRM100 uhf(uhfSerial);
InventarioUhf inventario(uhf);
LiquidCrystal_I2C lcd(0x27, 16, 2);

// ---------------- YRM100 ----------------

void openUhfSerial(uint32_t baud) {
    static bool abierto = false;
    if (abierto) uhfSerial.end();
    abierto = true;
    uhfSerial.begin(baud, SWSERIAL_8N1, UHF_RX_PIN, UHF_TX_PIN, false, UHF_RX_BUFFER);
}

// Deja el YRM100 trabajando a UHF_BAUD. Se hace con el WiFi apagado.
void beginUhfSerial() {
    openUhfSerial(UHF_BAUD);
    if (uhf.begin()) return;

    openUhfSerial(UHF_BAUD_FABRICA);
    if (!uhf.begin()) {
        Serial.println("YRM100 no responde a ninguna velocidad");
        return;
    }

    uhf.setBaudRate(UHF_BAUD);
    delay(100);
    openUhfSerial(UHF_BAUD);
    if (!uhf.begin()) {
        openUhfSerial(UHF_BAUD_FABRICA);  // no acepto el cambio: se queda a 115200
        Serial.println("YRM100 sigue a 115200");
    }
}

// ---------------- LCD ----------------

char lcdLineas[2][17] = {};

// Reescribe solo las lineas que cambiaron (sin lcd.clear(), para que no parpadee
// y para no tardar en el I2C mientras llegan datos del UHF).
void lcdShow(const char *l0, const char *l1) {
    const char *lineas[2] = {l0, l1};
    for (uint8_t fila = 0; fila < 2; fila++) {
        char relleno[17];
        snprintf(relleno, sizeof relleno, "%-16.16s", lineas[fila]);
        if (strcmp(relleno, lcdLineas[fila]) != 0) {
            lcd.setCursor(0, fila);
            lcd.print(relleno);
            strcpy(lcdLineas[fila], relleno);
        }
    }
}

void printList(const char *titulo, const InventarioUhf::Epc *lista, uint8_t n, uint8_t total) {
    Serial.printf("  %s: %u\n", titulo, total);
    for (uint8_t i = 0; i < n; i++) {
        char hex[2 * InventarioUhf::MAX_EPC + 1];
        lista[i].hex(hex);
        Serial.printf("    %s\n", hex);
    }
}
