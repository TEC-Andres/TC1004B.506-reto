// Host self-check for BinarySerialization (no board needed):
//   g++ -std=c++17 -I lib/BinarySerialization test/BinarySerialization/roundtrip.cpp -o roundtrip && ./roundtrip
#include <cassert>
#include <cstdio>
#include <cstring>
#include "BinarySerialization.h"

using namespace BinarySerialization;

int main() {
    // UHF: full 96-bit EPC survives the trip
    EstadoNodo e{};
    e.controladorID = 1;
    e.luz = 1023;
    e.objeto = 1;
    e.alarma = 1;
    e.ledAzul = 1;
    e.origenUhf = 1;
    e.nombre = 3;
    ponerTarjeta(e, "e2806894000050aabbccddef");

    uint8_t b[TAM];
    serializar(e, b);
    // controladorID is the first byte; the EPC is the last 12 bytes, big-endian
    assert(b[0] == 1);
    assert(b[1] == 0xFF && (b[2] >> 6) == 3);   // luz 1023 = 10 ones
    const uint8_t epc[12] = {0xE2, 0x80, 0x68, 0x94, 0x00, 0x00, 0x50, 0xAA, 0xBB, 0xCC, 0xDD, 0xEF};
    assert(memcmp(b + 4, epc, 12) == 0);
    assert((b[3] & 0x0F) == 3);   // nombre sits right before the EPC

    EstadoNodo d = deserializar(b);
    assert(d.controladorID == 1 && d.luz == 1023);
    assert(d.objeto == 1 && d.oscuridad == 0 && d.alarma == 1 && d.ledAzul == 1 && d.ledRojo == 0);
    assert(d.origenUhf == 1 && d.autorizado == 0 && d.nombre == 3);
    char hex[25];
    tarjetaHex(d, hex);
    assert(strcmp(hex, "E2806894000050AABBCCDDEF") == 0);

    // HF: spaced UID as RfidDoor reports it
    EstadoNodo h{};
    h.autorizado = 1;
    ponerTarjeta(h, "ED 5A 19 06");
    serializar(h, b);
    EstadoNodo hd = deserializar(b);
    tarjetaHex(hd, hex);
    assert(hd.autorizado == 1 && hd.tarjetaAlta == 0 && strcmp(hex, "ED5A1906") == 0);

    char bits[TAM * 8 + 1];
    serializar(e, b);
    aBits(b, bits);
    assert(strlen(bits) == 128 && strncmp(bits, "00000001", 8) == 0);

    std::puts("roundtrip OK");
    std::puts(bits);
}
