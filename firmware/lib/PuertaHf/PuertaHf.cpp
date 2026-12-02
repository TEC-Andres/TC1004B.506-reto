#include "PuertaHf.h"

#include <SPI.h>

namespace {
const char *const kDesconocida = "Desconocida";
}

PuertaHf::PuertaHf(uint8_t ssPin, uint8_t rstPin, uint8_t servoPin)
    : _reader(ssPin, rstPin), _servoPin(servoPin) {}

void PuertaHf::begin() {
    _servo.attach(_servoPin);
    _servo.write(SERVO_CERRADO);

    SPI.begin();
    _reader.PCD_Init();
    const byte version = _reader.PCD_ReadRegister(MFRC522::VersionReg);
    _lectorOk = version != 0x00 && version != 0xFF;
    Serial.printf("MFRC522: %s (version 0x%02X)\n", _lectorOk ? "OK" : "NO RESPONDE", version);
}

void PuertaHf::abrir() {
    if (!_abierta) _servo.write(SERVO_ABIERTO);
    _abierta = true;
}

void PuertaHf::cerrar() {
    if (_abierta) _servo.write(SERVO_CERRADO);
    if (!_servo.attached()) _servo.attach(_servoPin);   // tras soltar(): write antes de attach, arranca ya en cerrado
    _abierta = false;
}

void PuertaHf::soltar() {
    _servo.detach();   // sin pulso el servo no hace fuerza y se mueve a mano
}

void PuertaHf::update() {
    if (millis() - _ultimoPoll < HF_POLL_MS) return;
    _ultimoPoll = millis();

    if (!_reader.PICC_IsNewCardPresent() || !_reader.PICC_ReadCardSerial()) return;

    String uid;
    for (byte i = 0; i < _reader.uid.size; i++) {
        if (i > 0) uid += ' ';
        if (_reader.uid.uidByte[i] < 0x10) uid += '0';
        uid += String(_reader.uid.uidByte[i], HEX);
    }
    uid.toUpperCase();

    const char *dueno = _lookup ? _lookup(_reader.uid.uidByte, _reader.uid.size) : nullptr;
    const bool autorizado = dueno != nullptr;
    Serial.printf("[HF] %s -> %s\n", uid.c_str(), autorizado ? dueno : "DENEGADO");
    if (_evento) _evento(uid.c_str(), autorizado ? dueno : kDesconocida, autorizado);

    _reader.PICC_HaltA();
    _reader.PCD_StopCrypto1();
}
