/*
#   Tarjetas: the list of cards allowed to open a box. The box reads it from the
#   database (helperSQL::leerTarjetas) and keeps the last one in flash.
#
#   Copyright (C) Tecnólogico de Monterrey
#
#   Archivo: Tarjetas.h
*/
#pragma once
#include <stddef.h>
#include <stdint.h>
#include <string.h>

namespace Tarjetas {

constexpr uint8_t MAX_ID = 12;         // 4 bytes HF UID, 12 bytes UHF EPC
constexpr uint8_t MAX_NOMBRE = 17;     // one LCD line + '\0'
constexpr uint8_t MAX_TARJETAS = 32;   // per box

struct Tarjeta {
    uint8_t len;
    uint8_t id[MAX_ID];
    char nombre[MAX_NOMBRE];
};

struct Lista {
    uint8_t n;
    Tarjeta tarjetas[MAX_TARJETAS];
};

// "ED5A1906" -> {ED 5A 19 06}. false if it isn't a whole 4 or 12 byte hex ID.
inline bool desdeHex(const char *hex, Tarjeta &t) {
    const size_t largo = strlen(hex);
    if (largo != 8 && largo != 2 * MAX_ID) return false;
    memset(t.id, 0, sizeof t.id);
    for (size_t i = 0; i < largo; i++) {
        const char c = hex[i] | 0x20;
        uint8_t d;
        if (hex[i] >= '0' && hex[i] <= '9') d = hex[i] - '0';
        else if (c >= 'a' && c <= 'f') d = c - 'a' + 10;
        else return false;
        t.id[i / 2] = t.id[i / 2] << 4 | d;
    }
    t.len = largo / 2;
    return true;
}

// Owner's name, or nullptr if the card is not on the list.
inline const char *buscar(const Lista &l, const uint8_t *id, uint8_t len) {
    for (uint8_t i = 0; i < l.n; i++)
        if (l.tarjetas[i].len == len && !memcmp(l.tarjetas[i].id, id, len)) return l.tarjetas[i].nombre;
    return nullptr;
}

inline bool iguales(const Lista &a, const Lista &b) {
    return a.n == b.n && !memcmp(a.tarjetas, b.tarjetas, a.n * sizeof(Tarjeta));
}

}  // namespace Tarjetas
