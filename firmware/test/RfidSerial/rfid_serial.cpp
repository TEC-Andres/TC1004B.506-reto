// Prueba del lector MFRC522: imprime por Serial cada tarjeta que lee.
// Para cada una dice: UID (como se guarda en RFID.tarjetaID), si el sistema la
// acepta como valida, si esta en la lista de prueba y el nombre que saldria en la LCD.
//
//   pio run -e rfidserial -t upload && pio device monitor -b 115200
//
// Conexiones (igual que jared.cpp): SCK D5, MISO D6, MOSI D7, SDA(SS) D8, RST D0.
#include <Arduino.h>
#include <MFRC522.h>
#include <SPI.h>

#include "Tarjetas.h"

constexpr uint8_t SS_PIN = D8;
constexpr uint8_t RST_PIN = D0;

// Tarjetas de prueba: copia aqui el UID que imprime el monitor y el nombre.
// El nombre es el que la LCD muestra (max 16 caracteres, solo ASCII).
struct Prueba { const char *hex; const char *nombre; };
const Prueba PRUEBAS[] = {
    {"ED5A1906", "Tarjeta A"},
    {"00000000", "Tarjeta B"},
    {"00000000", "Tarjeta C"},
};

MFRC522 lector(SS_PIN, RST_PIN);
Tarjetas::Lista lista{};

void setup() {
    Serial.begin(115200);
    delay(300);
    Serial.println();

    for (const Prueba &p : PRUEBAS) {
        Tarjetas::Tarjeta &t = lista.tarjetas[lista.n];
        if (!Tarjetas::desdeHex(p.hex, t)) continue;
        strncpy(t.nombre, p.nombre, Tarjetas::MAX_NOMBRE - 1);
        lista.n++;
    }

    SPI.begin();
    lector.PCD_Init();
    const byte version = lector.PCD_ReadRegister(MFRC522::VersionReg);
    if (version == 0x00 || version == 0xFF) {
        Serial.printf("MFRC522: NO RESPONDE (version 0x%02X). Revisa cableado y 3.3V.\n", version);
    } else {
        Serial.printf("MFRC522: OK (version 0x%02X). Acerca una tarjeta...\n", version);
    }
}

void loop() {
    static uint32_t ultimoPoll = 0;
    if (millis() - ultimoPoll < 100) return;
    ultimoPoll = millis();

    if (!lector.PICC_IsNewCardPresent() || !lector.PICC_ReadCardSerial()) return;

    const uint8_t n = lector.uid.size;
    const uint8_t *id = lector.uid.uidByte;

    char hex[2 * 10 + 1] = "";     // "ED5A1906": formato de la base de datos
    char espaciado[3 * 10] = "";   // "ED 5A 19 06": formato del monitor/pantalla
    for (uint8_t i = 0; i < n; i++) {
        sprintf(hex + 2 * i, "%02X", id[i]);
        sprintf(espaciado + 3 * i, i ? " %02X" : "%02X", id[i]);
    }

    Serial.println("----------------------------------------");
    Serial.printf("UID        : %s\n", espaciado);
    Serial.printf("Para la BD : %s   (RFID.tarjetaID)\n", hex);
    Serial.printf("Tipo       : %s, %u bytes\n",
                  lector.PICC_GetTypeName(lector.PICC_GetType(lector.uid.sak)), n);

    Tarjetas::Tarjeta t{};
    const bool valida = Tarjetas::desdeHex(hex, t) && t.len == 4;   // el sistema usa UIDs HF de 4 bytes
    Serial.printf("Direccion  : %s\n", valida ? "VALIDA" : "NO VALIDA (el sistema solo acepta UID de 4 bytes)");

    const char *nombre = valida ? Tarjetas::buscar(lista, id, n) : nullptr;
    if (nombre) {
        Serial.printf("En lista   : SI -> pantalla muestra: \"%s\"\n", nombre);
    } else {
        Serial.println("En lista   : NO -> pantalla muestra: \"Desconocida\"");
        if (valida) Serial.printf("             agregala: INSERT INTO RFID (tarjetaID, idUsuario, estatus) VALUES ('%s', <idUsuario>, 'activo');\n", hex);
    }

    lector.PICC_HaltA();
    lector.PCD_StopCrypto1();
}
