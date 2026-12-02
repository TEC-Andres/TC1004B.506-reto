#include "InventarioUhf.h"

void InventarioUhf::Epc::hex(char out[2 * MAX_EPC + 1]) const {
    static const char kDigitos[] = "0123456789ABCDEF";
    for (uint8_t i = 0; i < len; i++) {
        out[2 * i] = kDigitos[bytes[i] >> 4];
        out[2 * i + 1] = kDigitos[bytes[i] & 0x0F];
    }
    out[2 * len] = '\0';
}

bool InventarioUhf::begin() {
    if (!_uhf.begin()) return false;
    Serial.printf("  Region US: %s\n", _uhf.setRegion(YRM100::Region::US) ? "ok" : "fallo");
    Serial.printf("  Potencia:  %s\n", _uhf.setTransmitPower(POTENCIA_DBM) ? "ok" : "fallo");
    Serial.printf("  Hopping:   %s\n", _uhf.setFrequencyHopping(true) ? "ok" : "fallo");
    _uhf.startContinuousRead();
    return true;
}

void InventarioUhf::update() {
    YRM100::Tag tag;
    while (_uhf.poll(tag)) {
        if (tag.rssi < RSSI_MIN) continue;

        Epc e;
        e.len = tag.epcLength < MAX_EPC ? tag.epcLength : MAX_EPC;
        memcpy(e.bytes, tag.epc, e.len);
        if (e.len == 0 || contiene(_leidos, _nLeidos, e)) continue;

        if (_nLeidos < MAX_TAGS) _leidos[_nLeidos++] = e;
        else Serial.println("[UHF] inventario lleno, tag ignorado");
    }
}

void InventarioUhf::fijarBase() {
    memcpy(_base, _leidos, sizeof(Epc) * _nLeidos);
    _nBase = _nLeidos;
}

bool InventarioUhf::contiene(const Epc *lista, uint8_t n, const Epc &e) {
    for (uint8_t i = 0; i < n; i++)
        if (lista[i] == e) return true;
    return false;
}

// Los de `a` que no estan en `b`. Devuelve cuantos hay (aunque solo copie `max`).
uint8_t InventarioUhf::diferencia(const Epc *a, uint8_t na, const Epc *b, uint8_t nb, Epc *out,
                                  uint8_t max) {
    uint8_t cuenta = 0;
    for (uint8_t i = 0; i < na; i++) {
        if (contiene(b, nb, a[i])) continue;
        if (cuenta < max) out[cuenta] = a[i];
        cuenta++;
    }
    return cuenta;
}
