#include "RfidDoor.h"

#include <SPI.h>

namespace {
const char* const kUnknown = "Desconocida";
}

RfidDoor::RfidDoor(uint8_t ssPin, uint8_t rstPin, uint8_t servoPin, YRM100& uhf,
                   LiquidCrystal_I2C& lcd)
    : _reader(ssPin, rstPin), _uhf(uhf), _lcd(lcd), _servoPin(servoPin) {}

// ---------------- Registro de tarjetas ----------------

void RfidDoor::addCard(byte uid0, byte uid1, byte uid2, byte uid3, const char* label) {
    if (_cardCount >= MAX_CARDS) return;

    HfCard& card = _cards[_cardCount++];
    card.uid[0] = uid0;
    card.uid[1] = uid1;
    card.uid[2] = uid2;
    card.uid[3] = uid3;
    card.label = label;
}

void RfidDoor::addUhfTag(const char* epcHex, const char* label) {
    if (_uhfTagCount >= MAX_UHF_TAGS) return;
    _uhfTags[_uhfTagCount++] = {epcHex, label};
}

const char* RfidDoor::identifyHf(const byte* uid, byte size) const {
    if (size != 4) return nullptr;
    for (uint8_t i = 0; i < _cardCount; i++) {
        if (memcmp(uid, _cards[i].uid, 4) == 0) return _cards[i].label;
    }
    return nullptr;
}

const char* RfidDoor::identifyUhf(const String& epc) const {
    for (uint8_t i = 0; i < _uhfTagCount; i++) {
        if (epc.equalsIgnoreCase(_uhfTags[i].epc)) return _uhfTags[i].label;
    }
    return nullptr;
}

// ---------------- Arranque ----------------

void RfidDoor::begin() {
    _servo.attach(_servoPin);
    _servo.write(0);

    _lcd.init();
    _lcd.backlight();
    showLines("Iniciando...", "");

    SPI.begin();
    _reader.PCD_Init();
    const byte version = _reader.PCD_ReadRegister(MFRC522::VersionReg);
    const bool hfOk = version != 0x00 && version != 0xFF;

    Serial.printf("MFRC522: %s (version 0x%02X)\n", hfOk ? "OK" : "NO RESPONDE", version);

    const bool uhfOk = _uhf.begin();
    Serial.printf("YRM100:  %s\n", uhfOk ? "OK" : "NO RESPONDE");
    if (uhfOk) {
        // Misma configuracion que en la prueba: region de Mexico/EUA y potencia alta.
        Serial.printf("  Region US: %s\n", _uhf.setRegion(YRM100::Region::US) ? "ok" : "fallo");
        Serial.printf("  Potencia:  %s\n", _uhf.setTransmitPower(UHF_POWER_DBM) ? "ok" : "fallo");
        Serial.printf("  Hopping:   %s\n", _uhf.setFrequencyHopping(true) ? "ok" : "fallo");
        _uhf.startContinuousRead();
    }
    _lastStats = millis();

    showMessage(hfOk ? "RFID ok" : "RFID no responde", uhfOk ? "UHF ok" : "UHF no responde");

    Serial.println("+--------+--------------------------+----------------+------------------+");
    Serial.printf("| %-6s | %-24s | %-14s | %-16s |\n", "Origen", "ID", "Nombre", "Accion");
    Serial.println("+--------+--------------------------+----------------+------------------+");
}

// ---------------- Ciclo principal (no bloqueante) ----------------

void RfidDoor::update() {
    // El UHF se revisa en cada vuelta para vaciar su buffer serial.
    checkUhf();

    if (millis() - _lastHfPoll >= HF_POLL_MS) {
        _lastHfPoll = millis();
        checkHf();
    }

    const uint32_t now = millis();

    // Resumen periodico: confirma que el YRM100 sigue mandando lecturas.
    if (now - _lastStats >= UHF_STATS_MS) {
        Serial.printf("  [UHF] %lu lecturas en los ultimos %lu s\n",
                      static_cast<unsigned long>(_uhfReads),
                      static_cast<unsigned long>(UHF_STATS_MS / 1000));
        _uhfReads = 0;
        _lastStats = now;
    }

    if (_doorOpen && now - _openedAt >= OPEN_TIME_MS) {
        _servo.write(0);
        _doorOpen = false;
    }

    if (_showingMessage && !_doorOpen && now - _messageAt >= MESSAGE_MS) {
        _showingMessage = false;
        showLines("Acerca tarjeta", "o tag UHF");
    }
}

void RfidDoor::checkUhf() {
    YRM100::Tag tag;
    while (_uhf.poll(tag)) {
        const String epc = tag.epcHex();
        const uint32_t now = millis();
        _uhfReads++;

        // En lectura continua el mismo tag llega muchas veces por segundo.
        // Solo cuenta como nueva deteccion si se retiro al menos UHF_REPEAT_MS;
        // mientras siga en el campo se imprime una vez por segundo.
        if (epc == _lastUhfEpc && now - _lastUhfAt < UHF_REPEAT_MS) {
            _lastUhfAt = now;
            if (now - _lastUhfPrint >= UHF_PRINT_MS) {
                _lastUhfPrint = now;
                Serial.printf("  [UHF] sigue en el campo: %s  RSSI %d dBm\n", epc.c_str(), tag.rssi);
            }
            continue;
        }
        _lastUhfEpc = epc;
        _lastUhfAt = now;
        _lastUhfPrint = now;
        Serial.printf("  [UHF] tag nuevo: %s  RSSI %d dBm\n", epc.c_str(), tag.rssi);

        handleDetection("UHF", epc, identifyUhf(epc));
    }
}

void RfidDoor::checkHf() {
    if (!_reader.PICC_IsNewCardPresent() || !_reader.PICC_ReadCardSerial()) return;

    String uid;
    for (byte i = 0; i < _reader.uid.size; i++) {
        if (i > 0) uid += ' ';
        if (_reader.uid.uidByte[i] < 0x10) uid += '0';
        uid += String(_reader.uid.uidByte[i], HEX);
    }
    uid.toUpperCase();

    handleDetection("HF", uid, identifyHf(_reader.uid.uidByte, _reader.uid.size));

    _reader.PICC_HaltA();
    _reader.PCD_StopCrypto1();
}

void RfidDoor::handleDetection(const char* source, const String& id, const char* label) {
    const bool authorized = label != nullptr;
    const char* name = authorized ? label : kUnknown;
    const char* action = authorized ? "Abriendo puerta" : "Acceso denegado";

    Serial.printf("| %-6s | %-24s | %-14s | %-16s |\n", source, id.c_str(), name, action);
    showMessage(name, action);

    if (authorized) openDoor();
    if (_onEvent) _onEvent(source, id, name, authorized);
}

void RfidDoor::openDoor() {
    if (!_doorOpen) _servo.write(180);
    _doorOpen = true;
    _openedAt = millis();  // si ya estaba abierta, se reinicia el tiempo
}

// ---------------- LCD ----------------

void RfidDoor::showMessage(const String& line0, const String& line1) {
    showLines(line0, line1);
    _showingMessage = true;
    _messageAt = millis();
}

// Reescribe solo las lineas que cambiaron (sin lcd.clear(), para que no parpadee
// y para no tardar en el I2C mientras llegan datos del UHF).
void RfidDoor::showLines(const String& line0, const String& line1) {
    const String* lines[2] = {&line0, &line1};
    for (uint8_t row = 0; row < 2; row++) {
        char padded[17];
        snprintf(padded, sizeof padded, "%-16.16s", lines[row]->c_str());
        if (strcmp(padded, _lcdLines[row]) != 0) {
            _lcd.setCursor(0, row);
            _lcd.print(padded);
            strcpy(_lcdLines[row], padded);
        }
    }
}
