// Host self-check for the card list (no board needed):
//   g++ -std=c++17 -I lib/Tarjetas test/Tarjetas/lista.cpp -o lista && ./lista
#include <cassert>
#include <cstdio>
#include "Tarjetas.h"

using namespace Tarjetas;

int main() {
    Lista l{};
    Tarjeta &t = l.tarjetas[0];
    assert(desdeHex("ED5A1906", t) && t.len == 4 && t.id[0] == 0xED && t.id[3] == 0x06);
    Tarjeta u{};
    assert(desdeHex("e2806894000050aabbccddef", u) && u.len == 12 && u.id[11] == 0xEF);
    assert(!desdeHex("ED5A19", u) && !desdeHex("ED5A19ZZ", u));

    const uint8_t id[4] = {0xED, 0x5A, 0x19, 0x06}, otra[4] = {1, 2, 3, 4};
    assert(!buscar(l, id, 4));   // empty list opens for nobody
    l.n = 1;
    assert(buscar(l, id, 4) && !buscar(l, otra, 4) && !buscar(l, id, 12));

    Lista copia = l;
    assert(iguales(l, copia));
    copia.n = 0;
    assert(!iguales(l, copia));

    std::puts("lista OK");
}
