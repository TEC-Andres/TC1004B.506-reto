#include "CajaProtocolo.h"

#include <Arduino.h>
#include <ESP8266WiFi.h>
#include <espnow.h>

namespace CajaProtocolo {

namespace {

uint8_t BROADCAST[] = {0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF};

// El callback solo copia; quien procesa es recibir(), desde loop().
constexpr uint8_t COLA = 6;
Mensaje cola[COLA];
volatile uint8_t head = 0, tail = 0;

void onRecv(uint8_t *, uint8_t *datos, uint8_t len) {
    if (len != TAM) return;  // los EstadoNodo de 16 bytes de los demas nodos no son para nosotros
    if (datos[0] != TIPO_ACCESO && datos[0] != TIPO_CAJA) return;
    const uint8_t next = (head + 1) % COLA;
    if (next == tail) return;  // cola llena
    memcpy(&cola[head], datos, TAM);
    cola[head].nombre[sizeof cola[head].nombre - 1] = '\0';
    head = next;
}

}  // namespace

Mensaje acceso(uint8_t seq, Acceso resultado, const char *nombre) {
    Mensaje m = {};
    m.tipo = TIPO_ACCESO;
    m.seq = seq;
    m.valor = resultado;
    strlcpy(m.nombre, nombre ? nombre : "", sizeof m.nombre);
    return m;
}

Mensaje caja(uint8_t seq, bool puertaAbierta, Alarma alarma) {
    Mensaje m = {};
    m.tipo = TIPO_CAJA;
    m.seq = seq;
    m.valor = puertaAbierta;
    m.alarma = alarma;
    return m;
}

bool begin() {
    esp_now_set_self_role(ESP_NOW_ROLE_COMBO);
    return esp_now_register_recv_cb(onRecv) == 0;
}

bool enviar(const Mensaje &m) {
    Mensaje copia = m;   // esp_now_send pide un puntero no const
    return esp_now_send(BROADCAST, reinterpret_cast<uint8_t *>(&copia), TAM) == 0;
}

bool recibir(Mensaje &m) {
    if (tail == head) return false;
    m = cola[tail];
    tail = (tail + 1) % COLA;
    return true;
}

}  // namespace CajaProtocolo
