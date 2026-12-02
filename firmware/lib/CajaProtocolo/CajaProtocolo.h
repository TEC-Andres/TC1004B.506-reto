/*
#   CajaProtocolo: mensajes DIRECTOS entre los nodos de una caja (RFID, sensores e
#   inventario) por ESP-NOW broadcast. Es lo que no se guarda en la base de datos:
#   acceso valido/denegado, puerta abierta y alarma. El maestro los ignora.
#
#   Los datos para la base de datos siguen yendo por BinarySerialization (16 bytes).
#   Se distinguen por tamano: EstadoNodo = 16 bytes, Mensaje = TAM bytes.
#
#   Archivo: CajaProtocolo.h
*/
#pragma once
#include <stdint.h>

namespace CajaProtocolo {

enum Tipo : uint8_t {
    TIPO_ACCESO = 0xA1,  // lo manda el nodo RFID al leer una tarjeta
    TIPO_CAJA = 0xA2,    // lo manda el nodo de sensores: puerta y alarma
};

enum Acceso : uint8_t { ACCESO_NINGUNO = 0, ACCESO_VALIDO = 1, ACCESO_DENEGADO = 2,
                       ACCESO_CERRADO = 3 };  // tarjeta valida con la caja desbloqueada: la vuelve a bloquear

enum Alarma : uint8_t {
    ALARMA_NINGUNA = 0,
    ALARMA_INTRUSION = 1,  // puerta abierta sin acceso valido
    ALARMA_TIEMPO = 2,     // acceso valido pero la puerta lleva mas de TIEMPO_GRACIA_MS abierta
};

// Tiempos compartidos por los tres nodos.
// La caja queda desbloqueada hasta otra tarjeta (ACCESO_CERRADO) o este tiempo.
constexpr uint32_t VENTANA_APERTURA_MS = 60000;
constexpr uint32_t TIEMPO_GRACIA_MS = VENTANA_APERTURA_MS;   // puerta abierta con acceso antes de la alarma
constexpr uint32_t REENVIO_MS = 250;             // el estado de la caja se repite cada tanto
constexpr uint8_t REENVIOS_ACCESO = 5;           // un acceso se repite por si se pierde un paquete

struct __attribute__((packed)) Mensaje {
    uint8_t tipo;
    uint8_t seq;      // ACCESO: sube con cada tarjeta leida (los repetidos llevan el mismo)
    uint8_t valor;    // ACCESO: enum Acceso | CAJA: 1 = puerta abierta
    uint8_t alarma;   // CAJA: enum Alarma
    char nombre[17];  // ACCESO: dueno de la tarjeta (responsable)
};
constexpr uint8_t TAM = sizeof(Mensaje);
static_assert(TAM != 16, "TAM no puede igualar a EstadoNodo (16 bytes)");

Mensaje acceso(uint8_t seq, Acceso resultado, const char *nombre);
Mensaje caja(uint8_t seq, bool puertaAbierta, Alarma alarma);

// Llamar DESPUES de BinarySerialization::begin(): pasa el radio a COMBO (enviar y recibir).
bool begin();
bool enviar(const Mensaje &m);
// Saca el siguiente mensaje recibido (los de otros tamanos se descartan). false si no hay.
bool recibir(Mensaje &m);

}  // namespace CajaProtocolo
