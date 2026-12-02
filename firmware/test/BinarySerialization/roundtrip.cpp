// Host self-check for BinarySerialization (no board needed):
//   g++ -std=c++17 -I lib/BinarySerialization test/BinarySerialization/roundtrip.cpp -o roundtrip && ./roundtrip
#include <cassert>
#include <cstdio>
#include <cstring>
#include "BinarySerialization.h"

using namespace BinarySerialization;

int main() {
    uint8_t b[TAM];
    char bits[TAM * 8 + 1];

    // Sensores: tipo in the top nibble, then controladorID straddling bytes 0-1
    Sensores s{};
    s.controladorID = 1;
    s.luz = 1023;
    s.objeto = 1;
    s.alarma = 1;
    s.ledAzul = 1;
    serialize(s, b);
    toBits(b, bits);
    assert(strlen(bits) == 128);
    assert(strncmp(bits, "0001" "00000001" "1111111111" "1001" "0001", 30) == 0);
    for (int i = 30; i < 128; i++) assert(bits[i] == '0');   // unused bits stay 0
    assert(packetType(b) == TIPO_SENSORES);

    Sensores sd;
    assert(deserialize(b, sd));
    assert(sd.controladorID == 1 && sd.luz == 1023 && sd.objeto == 1 && sd.oscuridad == 0);
    assert(sd.alarma == 1 && sd.ledAzul == 1 && sd.ledRojo == 0 && sd.buzzerPasivo == 0);

    Rfid wrong;
    assert(!deserialize(b, wrong));   // tipo mismatch is refused

    // Rfid: spaced UID as PuertaHf reports it
    Rfid r{};
    r.controladorID = 2;
    r.autorizado = 1;
    r.tarjeta = uidFromHex("ED 5A 19 06");
    serialize(r, b);
    Rfid rd;
    assert(packetType(b) == TIPO_RFID && deserialize(b, rd));
    char hex[9];
    uidToHex(rd.tarjeta, hex);
    assert(rd.controladorID == 2 && rd.autorizado == 1 && strcmp(hex, "ED5A1906") == 0);
    uidToHex(uidFromHex("72028dc3"), hex);
    assert(strcmp(hex, "72028DC3") == 0);

    // Inventario: max values survive
    Inventario v{};
    v.controladorID = 255;
    v.fase = 7;
    v.puertaAbierta = 1;
    v.alarma = 2;
    v.nBase = 32;
    v.nLeidos = 63;
    v.nAgregados = 1;
    v.nSacados = 31;
    serialize(v, b);
    Inventario vd;
    assert(packetType(b) == TIPO_INVENTARIO && deserialize(b, vd));
    assert(vd.controladorID == 255 && vd.fase == 7 && vd.puertaAbierta == 1 && vd.alarma == 2);
    assert(vd.nBase == 32 && vd.nLeidos == 63 && vd.nAgregados == 1 && vd.nSacados == 31);

    int campos = 0;
    forEachField(vd, [&](const char *, uint64_t, uint8_t) { campos++; });
    assert(campos == 8);

    std::puts("roundtrip OK");
}
