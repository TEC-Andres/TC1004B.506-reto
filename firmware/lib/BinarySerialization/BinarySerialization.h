/*
#   BinarySerialization: packs one controller's sensor/actuator states into 128 bits
#   and sends them to the master over ESP-NOW as 16 bytes.
#
#   Copyright (C) Tecnólogico de Monterrey
#
#   Archivo: BinarySerialization.h
*/
#pragma once
#include <stdint.h>
#include <stdio.h>
#include <string.h>

// Single field list (name, bits), MSB -> LSB. Struct, serializer and printers are all
// generated from it, so they can never get out of sync. Total must be exactly 128.
// No field may exceed 64 bits, so the 96-bit EPC is split in two.
#define ESTADO_CAMPOS(X)                                                             \
    X(controladorID,       8)  /* Controladores.identificador                    */ \
    X(luz,                10)  /* LDR analogRead 0-1023 (LecturasSensores)       */ \
    X(objeto,              1)  /* TCRT5000 detects an object                     */ \
    X(oscuridad,           1)  /* luz < umbral                                   */ \
    X(deteccionConfirmada, 1)  /* object held >= TIEMPO_DETECCION                */ \
    X(alarma,              1)  /* active buzzer on (estaActivaProtocoloDeAlarma) */ \
    X(buzzerPasivo,        1)  /* passive buzzer tone playing                    */ \
    X(ledRojo,             1)                                                        \
    X(ledVerde,            1)                                                        \
    X(ledAzul,             1)                                                        \
    /* caja RFID (jared.cpp); sensor nodes leave these at 0 */                       \
    X(origenUhf,           1)  /* 0 = HF card (MFRC522), 1 = UHF tag (YRM100)    */ \
    X(autorizado,          1)  /* door opened (Accesos.resultado)                */ \
    X(nombre,              4)  /* index into NOMBRES, 0 = unknown                */ \
    X(tarjetaAlta,        32)  /* top 32 bits of the 96-bit UHF EPC              */ \
    X(tarjetaBaja,        64)  /* low 64 bits of the EPC / the 32-bit HF UID     */

struct EstadoNodo {
#define X_CAMPO(nombre, bits) uint64_t nombre : bits;
    ESTADO_CAMPOS(X_CAMPO)
#undef X_CAMPO
};

#define X_SUMA(nombre, bits) + bits
static_assert(0 ESTADO_CAMPOS(X_SUMA) == 128, "ESTADO_CAMPOS must add up to 128 bits");
#undef X_SUMA
static_assert(sizeof(EstadoNodo) == 16, "EstadoNodo must be 128 bits");

// Registered card/tag names, sent as their index (nombre field). Must be identical on
// the box and the master; index 0 is "unknown". Add names at the end only.
static const char *const NOMBRES[] = {"Desconocida", "Tarjeta A", "Tarjeta B", "Tarjeta C"};
static_assert(sizeof(NOMBRES) / sizeof(NOMBRES[0]) <= 16, "nombre is 4 bits: at most 16 names");

namespace BinarySerialization {

constexpr uint8_t TAM = sizeof(EstadoNodo);   // 16 bytes on the wire

// Bit-by-bit into a big-endian byte array instead of memcpy of the bitfield: bitfield
// layout is compiler-defined, this order is not. ESP8266 has no 128-bit integer.
inline void serializar(const EstadoNodo &e, uint8_t out[TAM]) {
    memset(out, 0, TAM);
    uint8_t pos = 0;
#define X_PUT(nombre, bits) \
    for (int8_t i = bits - 1; i >= 0; i--, pos++) \
        if ((uint64_t(e.nombre) >> i) & 1) out[pos / 8] |= 0x80 >> (pos % 8);
    ESTADO_CAMPOS(X_PUT)
#undef X_PUT
}

inline EstadoNodo deserializar(const uint8_t in[TAM]) {
    EstadoNodo e{};
    uint8_t pos = 0;
    uint64_t v;
#define X_GET(nombre, bits) \
    v = 0; \
    for (uint8_t i = 0; i < bits; i++, pos++) v = (v << 1) | ((in[pos / 8] >> (7 - pos % 8)) & 1); \
    e.nombre = v;
    ESTADO_CAMPOS(X_GET)
#undef X_GET
    return e;
}

// "0101..." 128 chars + '\0'
inline void aBits(const uint8_t in[TAM], char out[TAM * 8 + 1]) {
    for (int i = 0; i < TAM * 8; i++) out[i] = (in[i / 8] >> (7 - i % 8)) & 1 ? '1' : '0';
    out[TAM * 8] = '\0';
}

// Reads a hex ID ("ED 5A 19 06" or a 24-digit EPC), skipping non-hex chars;
// keeps the last 24 digits (96 bits).
inline void ponerTarjeta(EstadoNodo &e, const char *hex) {
    uint32_t alta = 0;
    uint64_t baja = 0;
    for (; *hex; hex++) {
        char c = *hex | 0x20;   // lower case
        uint8_t d;
        if (*hex >= '0' && *hex <= '9') d = *hex - '0';
        else if (c >= 'a' && c <= 'f') d = c - 'a' + 10;
        else continue;
        alta = alta << 4 | uint32_t(baja >> 60);
        baja = baja << 4 | d;
    }
    e.tarjetaAlta = alta;
    e.tarjetaBaja = baja;
}

// Upper-case hex as the DB keys it: 24 digits for a UHF EPC (EtiquetasHerramienta.epc),
// 8 for an HF UID (RFID.tarjetaID).
inline void tarjetaHex(const EstadoNodo &e, char out[25]) {
    const unsigned long medio = uint32_t(e.tarjetaBaja >> 32), bajo = uint32_t(e.tarjetaBaja);
    if (e.origenUhf) snprintf(out, 25, "%08lX%08lX%08lX", (unsigned long)e.tarjetaAlta, medio, bajo);
    else snprintf(out, 25, "%08lX", bajo);
}

// ESP-NOW (Arduino only, in BinarySerialization.cpp)
bool begin(uint8_t channel);
bool enviar(const EstadoNodo &e);   // broadcasts the 16 bytes

}  // namespace BinarySerialization
