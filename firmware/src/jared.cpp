#include <Arduino.h>
#include <EEPROM.h>
#include <ESP8266WiFi.h>
#include <LiquidCrystal_I2C.h>
#include <SoftwareSerial.h>
#include <Wire.h>

#include "BinarySerialization.h"
#include "Tarjetas.h"
#include "RfidDoor.h"
#include "YRM100.h"
#include "helperSQL.h"   // leerTarjetas (WiFi and DB credentials in secrets.h)

// ========================================
// TOOLNEST - CAJA RFID (manda su estado de 128 bits al master)
// ========================================

const uint8_t CONTROLADOR_ID = 2;   // dieguito es el 1
const uint8_t CANAL_ESPNOW = 1;     // debe coincidir con master y con el canal del router
const unsigned long INTERVALO_ENVIO = 500;   // el master marca offline tras 3 s sin datos
// Una lectura HF se repite ~1 s (por si se pierde un paquete) y luego se borra, asi el master
// la cuenta una sola vez y la misma tarjeta otra vez despues cuenta como lectura nueva.
const unsigned long MANTENER_TARJETA = 1000;

// ---------------- Conexiones del NodeMCU ----------------
//  MFRC522 (SPI)   SCK  -> D5      MISO -> D6      MOSI -> D7
//                  SDA  -> D8      RST  -> D0
//  LCD I2C         SDA  -> D2      SCL  -> D1
//  YRM100          TXD  -> D4      RXD  -> D3      EN -> 3.3V
//  Servo           senal -> RX (GPIO3)
const uint8_t SS_PIN = D8;
const uint8_t RST_PIN = D0;
const uint8_t LCD_SDA_PIN = D2;
const uint8_t LCD_SCL_PIN = D1;
const uint8_t UHF_RX_PIN = D4;  // el NodeMCU recibe del TXD del YRM100
const uint8_t UHF_TX_PIN = D3;  // el NodeMCU manda al RXD del YRM100
const uint8_t SERVO_PIN = 3;    // pin "RX" de la placa (GPIO3)

const uint32_t USB_BAUD = 115200;
const uint32_t UHF_BAUD_FABRICA = 115200;  // velocidad con la que viene el YRM100
const uint32_t UHF_BAUD = 38400;           // mas lenta: el WiFi no corrompe el SoftwareSerial
const int UHF_RX_BUFFER = 512;             // grande, para no perder bytes mientras se escribe la LCD

SoftwareSerial uhfSerial;
YRM100 uhf(uhfSerial);
LiquidCrystal_I2C lcd(0x27, 16, 2);
RfidDoor door(SS_PIN, RST_PIN, SERVO_PIN, uhf, lcd);

EstadoNodo estado{};
unsigned long ultimoEnvio = 0;
unsigned long ultimaTarjeta = 0;

// ---------------- YRM100 ----------------

void openUhfSerial(uint32_t baud) {
    static bool abierto = false;
    if (abierto) uhfSerial.end();
    abierto = true;
    uhfSerial.begin(baud, SWSERIAL_8N1, UHF_RX_PIN, UHF_TX_PIN, false, UHF_RX_BUFFER);
}

// Deja el YRM100 trabajando a UHF_BAUD. Se hace con el WiFi apagado.
void beginUhfSerial() {
    openUhfSerial(UHF_BAUD);
    if (uhf.begin()) return;

    openUhfSerial(UHF_BAUD_FABRICA);
    if (!uhf.begin()) {
        Serial.println("YRM100 no responde a ninguna velocidad");
        return;
    }

    uhf.setBaudRate(UHF_BAUD);
    delay(100);
    openUhfSerial(UHF_BAUD);
    if (!uhf.begin()) {
        openUhfSerial(UHF_BAUD_FABRICA);  // no acepto el cambio: se queda a 115200
        Serial.println("YRM100 sigue a 115200");
    }
}

// ---------------- TARJETAS AUTORIZADAS ----------------
// Read from the database over WiFi (no master needed). The last list is kept in flash,
// so the box still opens after a reboot without network.
// shortcut: no expiry, while the box is offline a revoked card keeps working

constexpr uint32_t EEPROM_MAGIA = 0x544E4532;     // "TNE2"
constexpr uint32_t CONSULTA_MS = 10000;           // how often the list is refreshed
constexpr uint32_t REINTENTO_MS = 30000;          // slower after a failure: each try blocks the box

struct Guardado {
    uint32_t magia;
    Tarjetas::Lista lista;
};

Tarjetas::Lista permitidas{};

void cargarTarjetas() {
    static Guardado g;
    EEPROM.begin(sizeof g);
    EEPROM.get(0, g);
    if (g.magia == EEPROM_MAGIA && g.lista.n <= Tarjetas::MAX_TARJETAS) permitidas = g.lista;
    Serial.printf("Tarjetas guardadas: %u\n", permitidas.n);
}

void actualizarTarjetas() {
    static uint32_t ultima = 0, espera = 0;
    // The query blocks, so never while the door is open.
    if (door.abierta() || WiFi.status() != WL_CONNECTED || millis() - ultima < espera) return;

    static Tarjetas::Lista nueva;
    const bool ok = helperSQL::leerTarjetas(CONTROLADOR_ID, nueva);
    ultima = millis();
    espera = ok ? CONSULTA_MS : REINTENTO_MS;
    if (!ok) {
        Serial.println("No se pudo leer la lista de tarjetas");
        return;
    }
    if (Tarjetas::iguales(nueva, permitidas)) return;   // write flash only on real changes (it wears out)

    permitidas = nueva;
    static Guardado g;
    g.magia = EEPROM_MAGIA;
    g.lista = permitidas;
    EEPROM.put(0, g);
    if (!EEPROM.commit()) Serial.println("No se pudo guardar la lista de tarjetas");
    Serial.printf("Lista de tarjetas actualizada: %u\n", permitidas.n);
}

const char *identificar(const uint8_t *id, uint8_t len) { return Tarjetas::buscar(permitidas, id, len); }

// ---------------- ENVIO AL MASTER ----------------

void enviarEstado() {
    if (!BinarySerialization::enviar(estado)) Serial.println("ESP-NOW: envio fallo");
}

// Cada deteccion (HF o UHF) actualiza el estado y se manda de inmediato.
void onDoorEvent(const char* source, const String& id, const char*, bool authorized) {
    BinarySerialization::ponerTarjeta(estado, id.c_str());  // UID HF o EPC UHF completo
    estado.origenUhf = strcmp(source, "UHF") == 0;
    estado.autorizado = authorized;
    enviarEstado();
    ultimoEnvio = ultimaTarjeta = millis();
}

// ---------------- Programa ----------------

void setup() {
    // El pin RX se usa para el servo, asi que el serial USB queda solo para imprimir.
    Serial.begin(USB_BAUD, SERIAL_8N1, SERIAL_TX_ONLY);
    delay(2000);

    // Primero el YRM100 con el WiFi apagado, despues ESP-NOW.
    WiFi.mode(WIFI_OFF);
    beginUhfSerial();

    Wire.begin(LCD_SDA_PIN, LCD_SCL_PIN);

    estado.controladorID = CONTROLADOR_ID;
    if (!BinarySerialization::begin(CANAL_ESPNOW)) {
        Serial.println("ESP-NOW fallo, reiniciando");
        delay(1000);
        ESP.restart();
    }

    // Join the router for the database. Not blocking: the box works while it connects.
    // shortcut: without the router, WiFi scanning can delay ESP-NOW packets to the master
    WiFi.begin(WIFI_SSID, WIFI_PASSWORD);

    cargarTarjetas();
    door.onIdentify(identificar);
    door.onEvent(onDoorEvent);
    door.begin();  // lector RFID, YRM100, LCD y servo
}

void loop() {
    actualizarTarjetas();
    door.update();

    // Un tag UHF se sigue reportando mientras este en el campo (herramienta dentro de la caja).
    if (millis() - ultimaTarjeta >= MANTENER_TARJETA && !(estado.origenUhf && door.uhfEnCampo())) {
        estado.tarjetaAlta = estado.tarjetaBaja = 0;
        estado.origenUhf = estado.autorizado = 0;
    }

    // Latido: el master sabe que la caja sigue viva.
    if (millis() - ultimoEnvio >= INTERVALO_ENVIO) {
        ultimoEnvio = millis();
        enviarEstado();
    }
}
