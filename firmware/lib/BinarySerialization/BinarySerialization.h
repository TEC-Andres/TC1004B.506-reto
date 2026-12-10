/*
#   BinarySerialization: one 128-bit packet per slave, sent to the master over ESP-NOW
#   as 16 bytes every 0.1 s.
#
#   Wire layout (MSB first): 4-bit tipo, then the slave's fields in list order, then
#   zeros up to 128 bits. The master reads tipo to know which struct it got.
#
#   Copyright (C) Tecnólogico de Monterrey
#
#   Archivo: BinarySerialization.h
*/
#pragma once
#include <stdint.h>
#include <stdio.h>
#include <string.h>

namespace BinarySerialization {

constexpr uint8_t TAM = 16;        // 128 bits on the wire, every packet
constexpr uint8_t BITS_TIPO = 4;

// Field lists (name, bits), MSB -> LSB. Struct, serializer and printer are generated
// from each list, so they can never get out of sync. No field may exceed 64 bits.

// dieguito.cpp: TCRT5000, LDR, buzzers, LED RGB. 30 of 128 bits used.
#define SENSORES_CAMPOS(X)                                                            \
    X(controladorID,       8)  /* Controladores.identificador                     */ \
    X(luz,                10)  /* LDR analogRead 0-1023 (LecturasSensores)        */ \
    X(objeto,              1)  /* TCRT5000 detects (door closed)                  */ \
    X(oscuridad,           1)  /* luz < umbral                                    */ \
    X(deteccionConfirmada, 1)  /* door open, debounced                            */ \
    X(alarma,              1)  /* active buzzer alarm (estaActivaProtocoloDeAlarma) */ \
    X(buzzerPasivo,        1)  /* passive buzzer tone playing                     */ \
    X(ledRojo,             1)                                                         \
    X(ledVerde,            1)                                                         \
    X(ledAzul,             1)

// jared.cpp: HF card reader + servo. 46 of 128 bits used.
#define RFID_CAMPOS(X)                                                                \
    X(controladorID,       8)                                                         \
    X(autorizado,          1)  /* door opened (Accesos.resultado)                 */ \
    X(tarjeta,            32)  /* HF UID (RFID.tarjetaID), 0 = no card this second */ \
    X(servoAbierto,        1)  /* box unlocked (Caja.estaBloqueada = 0)           */

// inventario.cpp: YRM100 inventory + LCD. 42 of 128 bits used.
#define INVENTARIO_CAMPOS(X)                                                          \
    X(controladorID,       8)                                                         \
    X(fase,                3)  /* inventario.cpp enum Fase                        */ \
    X(puertaAbierta,       1)                                                         \
    X(alarma,              2)  /* CajaProtocolo::Alarma                            */ \
    X(nBase,               6)  /* tags in the reference inventory (max 32)        */ \
    X(nLeidos,             6)  /* tags in the current scan                        */ \
    X(nAgregados,          6)  /* this/last opening: tags added                   */ \
    X(nSacados,            6)  /* this/last opening: tags removed                 */

// inventario.cpp, one per tool placed/taken. Sent instead of the state packet and repeated,
// so a lost frame doesn't lose the event; the master drops the repeats by seq. 121 of 128 bits.
#define EVENTO_INVENTARIO_CAMPOS(X)                                                   \
    X(controladorID,       8)                                                         \
    X(seq,                 8)  /* +1 per event                                    */ \
    X(entrada,             1)  /* 1 = placed in the box, 0 = taken out            */ \
    X(epcLen,              4)  /* EPC bytes (max 12)                              */ \
    X(epcAlta,            32)  /* top 32 bits of the 96-bit EPC                   */ \
    X(epcBaja,            64)  /* low 64 bits                                     */

enum Tipo : uint8_t { TIPO_NINGUNO = 0, TIPO_SENSORES = 1, TIPO_RFID = 2, TIPO_INVENTARIO = 3, TIPO_EVENTO_INVENTARIO = 4 };

inline void putBits(uint8_t out[TAM], uint8_t &pos, uint64_t v, uint8_t bits) {
    for (int8_t i = bits - 1; i >= 0; i--, pos++)
        if ((v >> i) & 1) out[pos / 8] |= 0x80 >> (pos % 8);
}

inline uint64_t takeBits(const uint8_t in[TAM], uint8_t &pos, uint8_t bits) {
    uint64_t v = 0;
    for (uint8_t i = 0; i < bits; i++, pos++) v = (v << 1) | ((in[pos / 8] >> (7 - pos % 8)) & 1);
    return v;
}

inline Tipo packetType(const uint8_t in[TAM]) { return Tipo(in[0] >> (8 - BITS_TIPO)); }

#define BS_CAMPO(nombre, bits) uint64_t nombre : bits;
#define BS_SUMA(nombre, bits) + bits
#define BS_PUT(nombre, bits) putBits(out, pos, e.nombre, bits);
#define BS_GET(nombre, bits) e.nombre = takeBits(in, pos, bits);
#define BS_VER(nombre, bits) f(#nombre, uint64_t(e.nombre), bits);

// Bit-by-bit into big-endian bytes instead of memcpy of the bitfield: bitfield layout
// is compiler-defined, this order is not.
#define BS_PAQUETE(Nombre, TIPO_, CAMPOS)                                                      \
    struct Nombre {                                                                            \
        static constexpr Tipo TIPO = TIPO_;                                                    \
        CAMPOS(BS_CAMPO)                                                                       \
    };                                                                                         \
    static_assert(BITS_TIPO CAMPOS(BS_SUMA) <= TAM * 8, #Nombre " must fit in 128 bits");      \
    inline void serialize(const Nombre &e, uint8_t out[TAM]) {                                \
        memset(out, 0, TAM);                                                                   \
        uint8_t pos = 0;                                                                       \
        putBits(out, pos, TIPO_, BITS_TIPO);                                                     \
        CAMPOS(BS_PUT)                                                                         \
    }                                                                                          \
    /* false if the bytes carry another tipo */                                                \
    inline bool deserialize(const uint8_t in[TAM], Nombre &e) {                               \
        e = Nombre{};                                                                          \
        uint8_t pos = BITS_TIPO;                                                               \
        if (packetType(in) != TIPO_) return false;                                                   \
        CAMPOS(BS_GET)                                                                         \
        return true;                                                                           \
    }                                                                                          \
    /* f(const char *nombre, uint64_t valor, uint8_t bits) for every field */                  \
    template <class F> void forEachField(const Nombre &e, F f) { CAMPOS(BS_VER) }

BS_PAQUETE(Sensores, TIPO_SENSORES, SENSORES_CAMPOS)
BS_PAQUETE(Rfid, TIPO_RFID, RFID_CAMPOS)
BS_PAQUETE(Inventario, TIPO_INVENTARIO, INVENTARIO_CAMPOS)
BS_PAQUETE(EventoInventario, TIPO_EVENTO_INVENTARIO, EVENTO_INVENTARIO_CAMPOS)

// "0101..." 128 chars + '\0'
inline void toBits(const uint8_t in[TAM], char out[TAM * 8 + 1]) {
    for (int i = 0; i < TAM * 8; i++) out[i] = (in[i / 8] >> (7 - i % 8)) & 1 ? '1' : '0';
    out[TAM * 8] = '\0';
}

// Hex UID ("ED 5A 19 06") to its low 32 bits, skipping non-hex chars.
inline uint32_t uidFromHex(const char *hex) {
    uint32_t v = 0;
    for (; *hex; hex++) {
        const char c = *hex | 0x20;   // lower case
        if (*hex >= '0' && *hex <= '9') v = v << 4 | (*hex - '0');
        else if (c >= 'a' && c <= 'f') v = v << 4 | (c - 'a' + 10);
    }
    return v;
}

// 8 upper-case hex digits, as RFID.tarjetaID keys it.
inline void uidToHex(uint32_t uid, char out[9]) { snprintf(out, 9, "%08lX", (unsigned long)uid); }

// EPC bytes (big-endian, max 12) into the packet.
inline void putEpc(EventoInventario &e, const uint8_t *bytes, uint8_t len) {
    if (len > 12) len = 12;
    uint32_t alta = 0;
    uint64_t baja = 0;
    for (uint8_t i = 0; i < len; i++) {
        alta = alta << 8 | uint32_t(baja >> 56);
        baja = baja << 8 | bytes[i];
    }
    e.epcLen = len;
    e.epcAlta = alta;
    e.epcBaja = baja;
}

// Upper-case hex, 2 digits per EPC byte, as EtiquetasHerramienta.epc keys it.
inline void epcToHex(const EventoInventario &e, char out[25]) {
    char todo[25];
    snprintf(todo, sizeof todo, "%08lX%08lX%08lX", (unsigned long)e.epcAlta,
             (unsigned long)uint32_t(e.epcBaja >> 32), (unsigned long)uint32_t(e.epcBaja));
    strcpy(out, todo + 24 - 2 * (e.epcLen > 12 ? 12 : e.epcLen));
}

// ESP-NOW (Arduino only, in BinarySerialization.cpp)
bool begin(uint8_t channel);
bool sendBytes(const uint8_t bytes[TAM]);   // broadcasts the 16 bytes

template <class T> bool send(const T &e) {
    uint8_t bytes[TAM];
    serialize(e, bytes);
    return sendBytes(bytes);
}

}  // namespace BinarySerialization
