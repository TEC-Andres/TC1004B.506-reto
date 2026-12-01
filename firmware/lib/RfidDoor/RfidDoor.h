#pragma once

#include <Arduino.h>
#include <LiquidCrystal_I2C.h>
#include <MFRC522.h>
#include <Servo.h>

#include "YRM100.h"

// Controla la caja completa: lector RFID 13.56 MHz (MFRC522), lector UHF
// (YRM100), pantalla LCD 16x2 y el servo de la puerta.
//
// update() NO bloquea (nada de delay), para que el buffer serial del YRM100
// no se desborde mientras la puerta esta abierta.
class RfidDoor {
public:
    // Se llama cada vez que se detecta una tarjeta o tag.
    //   source:     "HF" (MFRC522) o "UHF" (YRM100)
    //   id:         UID o EPC en hexadecimal
    //   label:      nombre registrado o "Desconocida"
    //   authorized: true si se abrio la puerta
    using EventCallback = void (*)(const char* source, const String& id, const char* label,
                                   bool authorized);

    // Returns the owner's name if the ID may open the box, nullptr if not.
    using Lookup = const char* (*)(const uint8_t* id, uint8_t len);

    RfidDoor(uint8_t ssPin, uint8_t rstPin, uint8_t servoPin, YRM100& uhf, LiquidCrystal_I2C& lcd);

    void begin();
    void onIdentify(Lookup lookup) { _lookup = lookup; }
    void onEvent(EventCallback callback) { _onEvent = callback; }

    void update();

    bool abierta() const { return _doorOpen; }

    // true mientras el ultimo tag UHF detectado siga en el campo
    bool uhfEnCampo() const { return _lastUhfEpc.length() && millis() - _lastUhfAt < UHF_REPEAT_MS; }

private:
    static constexpr uint32_t OPEN_TIME_MS = 3000;   // tiempo con la puerta abierta
    static constexpr uint32_t HF_POLL_MS = 100;      // cada cuanto se revisa el MFRC522
    static constexpr uint32_t UHF_REPEAT_MS = 3000;  // el mismo tag no cuenta de nuevo hasta que se retire este tiempo
    static constexpr uint32_t MESSAGE_MS = 3000;     // cuanto se queda un mensaje en la LCD
    static constexpr uint32_t UHF_PRINT_MS = 1000;   // cada cuanto se imprime un tag que sigue en el campo
    static constexpr uint32_t UHF_STATS_MS = 5000;   // cada cuanto se imprime el resumen del UHF
    static constexpr float UHF_POWER_DBM = 26.0f;

    void checkHf();
    void checkUhf();
    void handleDetection(const char* source, const String& id, const char* label);
    void openDoor();
    void showLines(const String& line0, const String& line1);
    void showMessage(const String& line0, const String& line1);

    MFRC522 _reader;
    YRM100& _uhf;
    LiquidCrystal_I2C& _lcd;
    Servo _servo;
    uint8_t _servoPin;

    Lookup _lookup = nullptr;
    EventCallback _onEvent = nullptr;

    bool _doorOpen = false;
    uint32_t _openedAt = 0;
    uint32_t _lastHfPoll = 0;
    bool _showingMessage = false;
    uint32_t _messageAt = 0;
    String _lastUhfEpc;
    uint32_t _lastUhfAt = 0;
    uint32_t _lastUhfPrint = 0;
    uint32_t _uhfReads = 0;
    uint32_t _lastStats = 0;
    char _lcdLines[2][17] = {};
};
