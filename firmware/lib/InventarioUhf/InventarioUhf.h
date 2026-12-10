/*
#   InventarioUhf: junta los EPC que lee el YRM100 y compara dos inventarios
#   (el de referencia contra el ultimo escaneo) para saber que se agrego o se saco.
#
#   Uso: iniciarEscaneo() -> esperar unos segundos llamando update() -> comparar
#   con agregados()/sacados() -> fijarBase() para que este escaneo sea la referencia.
#
#   Archivo: InventarioUhf.h
*/
#pragma once
#include <Arduino.h>

#include "YRM100.h"

class InventarioUhf {
public:
    static constexpr uint8_t MAX_TAGS = 32;
    static constexpr uint8_t MAX_EPC = 12;  // 96 bits
    // Ignora tags mas debiles que esto (dBm): los de fuera de la caja. -127 = sin filtro.
    static constexpr int8_t RSSI_MIN = -127;
    static constexpr float POTENCIA_DBM = 26.0f;

    struct Epc {
        uint8_t len = 0;
        uint8_t bytes[MAX_EPC] = {};
        bool operator==(const Epc &o) const { return len == o.len && !memcmp(bytes, o.bytes, len); }
        void hex(char out[2 * MAX_EPC + 1]) const;  // "E2806894..." en mayusculas
    };

    explicit InventarioUhf(YRM100 &uhf) : _uhf(uhf) {}

    // Configura el YRM100 (region, potencia) y arranca la lectura continua.
    bool begin();
    // Vacia el buffer serial del YRM100: llamar en cada vuelta de loop().
    void update();

    void iniciarEscaneo() { _nLeidos = 0; }
    void fijarBase();  // lo leido pasa a ser la referencia
    // Saca de lo leido los tags que no se leen hace mas de `ms`: para sacados() ya no estan.
    void olvidarSinLeer(uint32_t ms);

    uint8_t nLeidos() const { return _nLeidos; }
    uint8_t nBase() const { return _nBase; }

    // Estan en el ultimo escaneo y no en la base / estan en la base y no en el escaneo.
    uint8_t agregados(Epc *out, uint8_t max) const { return diferencia(_leidos, _nLeidos, _base, _nBase, out, max); }
    uint8_t sacados(Epc *out, uint8_t max) const { return diferencia(_base, _nBase, _leidos, _nLeidos, out, max); }

private:
    static bool contiene(const Epc *lista, uint8_t n, const Epc &e);
    static uint8_t diferencia(const Epc *a, uint8_t na, const Epc *b, uint8_t nb, Epc *out, uint8_t max);

    YRM100 &_uhf;
    Epc _leidos[MAX_TAGS];
    uint32_t _vistoEn[MAX_TAGS] = {};  // millis() de la ultima lectura de cada _leidos[i]
    Epc _base[MAX_TAGS];
    uint8_t _nLeidos = 0;
    uint8_t _nBase = 0;
};
