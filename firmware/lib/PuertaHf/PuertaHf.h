/*
#   PuertaHf: lector de tarjetas 13.56 MHz (MFRC522) y servo de la puerta.
#   Es la mitad "RFID" de RfidDoor, ahora en su propio nodo. No decide cuando
#   cerrar: abre al validar una tarjeta y cierra cuando el nodo se lo ordena.
#
#   Archivo: PuertaHf.h
*/
#pragma once
#include <Arduino.h>
#include <MFRC522.h>
#include <Servo.h>

class PuertaHf {
public:
    // Dueno de la tarjeta, o nullptr si no esta en la lista.
    using Lookup = const char *(*)(const uint8_t *id, uint8_t len);
    // uid: "ED 5A 19 06"; nombre: dueno o "Desconocida".
    using Evento = void (*)(const char *uid, const char *nombre, bool autorizado);

    PuertaHf(uint8_t ssPin, uint8_t rstPin, uint8_t servoPin);

    void begin();
    void update();  // no bloquea

    void onIdentify(Lookup lookup) { _lookup = lookup; }
    void onEvent(Evento evento) { _evento = evento; }

    void abrir();
    void cerrar();   // vuelve a activar el servo si estaba suelto
    void soltar();   // desactiva el servo (sigue "abierta") para moverlo a mano
    bool abierta() const { return _abierta; }
    bool lectorOk() const { return _lectorOk; }

private:
    static constexpr uint32_t HF_POLL_MS = 100;
    static constexpr uint8_t SERVO_CERRADO = 0;
    static constexpr uint8_t SERVO_ABIERTO = 180;
    MFRC522 _reader;
    Servo _servo;
    uint8_t _servoPin;
    Lookup _lookup = nullptr;
    Evento _evento = nullptr;
    bool _abierta = false;
    bool _lectorOk = false;
    uint32_t _ultimoPoll = 0;
};
