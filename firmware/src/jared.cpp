#include <Arduino.h>
#include <EEPROM.h>
#include <ESP8266WiFi.h>

#include "BinarySerialization.h"
#include "CajaProtocolo.h"
#include "PuertaHf.h"
#include "Tarjetas.h"
#include "helperSQL.h"   // leerTarjetas (WiFi and DB credentials in secrets.h)

// ========================================
// TOOLNEST - NODO RFID (tarjeta HF + servo)
//   - Valida la tarjeta contra la lista de la base de datos.
//   - Abre el servo con una tarjeta valida y avisa a los otros nodos (CajaProtocolo).
//   - Cierra el servo cuando el nodo de sensores confirma que la puerta se cerro,
//     cuando suena una alarma, o si nadie abrio en VENTANA_APERTURA_MS.
//   - Manda su estado de 128 bits al master (base de datos), como antes.
// ========================================

const uint8_t CONTROLADOR_ID = 2;   // dieguito es el 1
const uint8_t CANAL_ESPNOW = 1;     // debe coincidir con master y con el canal del router
const unsigned long INTERVALO_ENVIO = 500;   // el master marca offline tras 3 s sin datos
// Una lectura se repite ~1 s (por si se pierde un paquete) y luego se borra, asi el master
// la cuenta una sola vez y la misma tarjeta otra vez despues cuenta como lectura nueva.
const unsigned long MANTENER_TARJETA = 1000;
const unsigned long REENVIO_ACCESO_MS = 200;
const unsigned long SIN_SENSORES_MS = 2000;      // sin noticias del nodo de sensores = no sabemos nada de la puerta
const unsigned long SERVO_MAX_ABIERTO_MS = 60000;  // tope por si el sensor falla con la puerta abierta

// ---------------- Conexiones del NodeMCU ----------------
//  MFRC522 (SPI)   SCK  -> D5      MISO -> D6      MOSI -> D7
//                  SDA  -> D8      RST  -> D0
//  Servo           senal -> RX (GPIO3)
const uint8_t SS_PIN = D8;
const uint8_t RST_PIN = D0;
const uint8_t SERVO_PIN = 3;    // pin "RX" de la placa (GPIO3)

PuertaHf puerta(SS_PIN, RST_PIN, SERVO_PIN);

EstadoNodo estado{};
unsigned long ultimoEnvio = 0;
unsigned long ultimaTarjeta = 0;

// Acceso que se esta repitiendo hacia los otros nodos
CajaProtocolo::Mensaje ultimoAcceso{};
uint8_t accesoSeq = 0;
uint8_t reenviosPendientes = 0;
unsigned long ultimoReenvio = 0;

// Lo que dice el nodo de sensores
bool cajaAbierta = false;
uint8_t cajaAlarma = CajaProtocolo::ALARMA_NINGUNA;
unsigned long ultimaCaja = 0;

// Servo
bool vistaAbierta = false;          // desde que se desbloqueo, ya se vio la puerta abierta
unsigned long servoAbiertoDesde = 0;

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

// true: la lista sale de la base de datos por WiFi (y el nodo se mueve al canal del router).
// false: solo valen las tarjetas de TARJETAS_FIJAS, sin WiFi.
const bool USAR_BASE_DE_DATOS = false;

struct TarjetaFija {
    const char *uid;      // 8 digitos hex (RFID.tarjetaID)
    const char *nombre;   // maximo 16 caracteres (una linea de la LCD)
};
const TarjetaFija TARJETAS_FIJAS[] = {
    {"72028DC3", "Jared"},
    {"526B84C3", "Diego"},
    {"0F5E4483", "Andres"},
};

void cargarTarjetasFijas() {
    permitidas = {};
    for (const TarjetaFija &f : TARJETAS_FIJAS) {
        Tarjetas::Tarjeta t{};
        if (!Tarjetas::desdeHex(f.uid, t) || permitidas.n >= Tarjetas::MAX_TARJETAS) {
            Serial.printf("Tarjeta fija invalida: %s\n", f.uid);
            continue;
        }
        strlcpy(t.nombre, f.nombre, sizeof t.nombre);
        permitidas.tarjetas[permitidas.n++] = t;
    }
    Serial.printf("Tarjetas fijas: %u\n", permitidas.n);
}

void cargarTarjetas() {
    static Guardado g;
    EEPROM.begin(sizeof g);
    EEPROM.get(0, g);
    if (g.magia == EEPROM_MAGIA && g.lista.n <= Tarjetas::MAX_TARJETAS) permitidas = g.lista;
    Serial.printf("Tarjetas guardadas: %u\n", permitidas.n);
}

void actualizarTarjetas() {
    static uint32_t ultima = 0, espera = 0;
    // The query blocks, so never while the door is unlocked.
    if (!USAR_BASE_DE_DATOS || puerta.abierta() || cajaAbierta || WiFi.status() != WL_CONNECTED || millis() - ultima < espera) return;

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

// ---------------- ENVIO ----------------

void enviarEstado() {
    if (!BinarySerialization::enviar(estado)) Serial.println("ESP-NOW: envio fallo");
}

// Cada lectura: al master (base de datos) y a los otros nodos (pantalla, sensores).
void onTarjeta(const char *uid, const char *nombre, bool autorizado) {
    BinarySerialization::ponerTarjeta(estado, uid);
    estado.origenUhf = 0;
    estado.autorizado = autorizado;
    enviarEstado();
    ultimoEnvio = ultimaTarjeta = millis();

    ultimoAcceso = CajaProtocolo::acceso(++accesoSeq, autorizado ? CajaProtocolo::ACCESO_VALIDO : CajaProtocolo::ACCESO_DENEGADO,
                                         autorizado ? nombre : "");
    CajaProtocolo::enviar(ultimoAcceso);
    reenviosPendientes = CajaProtocolo::REENVIOS_ACCESO;
    ultimoReenvio = millis();

    // Con la puerta ya abierta (o en alarma) no hay nada que desbloquear.
    if (autorizado && !cajaAbierta && cajaAlarma == CajaProtocolo::ALARMA_NINGUNA) {
        puerta.abrir();
        servoAbiertoDesde = millis();
        vistaAbierta = false;
    }
}

void repetirAcceso() {
    if (!reenviosPendientes || millis() - ultimoReenvio < REENVIO_ACCESO_MS) return;
    ultimoReenvio = millis();
    reenviosPendientes--;
    CajaProtocolo::enviar(ultimoAcceso);
}

// ---------------- NODO DE SENSORES ----------------

void leerCaja() {
    CajaProtocolo::Mensaje m;
    while (CajaProtocolo::recibir(m)) {
        if (m.tipo != CajaProtocolo::TIPO_CAJA) continue;
        cajaAbierta = m.valor;
        cajaAlarma = m.alarma;
        ultimaCaja = millis();
    }
    if (millis() - ultimaCaja > SIN_SENSORES_MS) {   // sin sensores: no sabemos nada de la puerta
        cajaAbierta = false;
        cajaAlarma = CajaProtocolo::ALARMA_NINGUNA;
    }
}

void actualizarServo() {
    if (!puerta.abierta()) return;
    const uint32_t ahora = millis();

    if (cajaAlarma != CajaProtocolo::ALARMA_NINGUNA) {   // alarma: cerrar de inmediato
        puerta.cerrar();
        Serial.println("Servo cerrado por alarma");
        return;
    }
    if (cajaAbierta) vistaAbierta = true;
    else if (vistaAbierta) {                              // se abrio y ya se cerro de verdad
        puerta.cerrar();
        Serial.println("Servo cerrado: la puerta se cerro");
        return;
    }
    if (!vistaAbierta && ahora - servoAbiertoDesde >= CajaProtocolo::VENTANA_APERTURA_MS) {
        puerta.cerrar();                                  // nadie abrio la puerta
        Serial.println("Servo cerrado: nadie abrio");
    } else if (ahora - servoAbiertoDesde >= SERVO_MAX_ABIERTO_MS) {
        puerta.cerrar();
        Serial.println("Servo cerrado por tiempo maximo");
    }
}

// ---------------- Programa ----------------

void setup() {
    // El pin RX se usa para el servo, asi que el serial USB queda solo para imprimir.
    Serial.begin(115200, SERIAL_8N1, SERIAL_TX_ONLY);
    delay(1000);

    estado.controladorID = CONTROLADOR_ID;
    if (!BinarySerialization::begin(CANAL_ESPNOW) || !CajaProtocolo::begin()) {
        Serial.println("ESP-NOW fallo, reiniciando");
        delay(1000);
        ESP.restart();
    }

    if (USAR_BASE_DE_DATOS) {
        // Join the router for the database. Not blocking: the box works while it connects.
        // shortcut: without the router, WiFi scanning can delay ESP-NOW packets to the master
        WiFi.begin(WIFI_SSID, WIFI_PASSWORD);
        cargarTarjetas();
    } else {
        cargarTarjetasFijas();
    }
    puerta.onIdentify(identificar);
    puerta.onEvent(onTarjeta);
    puerta.begin();   // lector HF y servo
}

void loop() {
    actualizarTarjetas();
    puerta.update();
    leerCaja();
    actualizarServo();
    repetirAcceso();

    if (millis() - ultimaTarjeta >= MANTENER_TARJETA) {
        estado.tarjetaAlta = estado.tarjetaBaja = 0;
        estado.origenUhf = estado.autorizado = 0;
    }

    // Para saber que el loop sigue vivo y el lector esta escuchando.
    static unsigned long ultimoLatidoSerial = 0;
    if (millis() - ultimoLatidoSerial >= 5000) {
        ultimoLatidoSerial = millis();
        Serial.printf("[HF] esperando tarjeta (lector %s, servo %s)\n",
                      puerta.lectorOk() ? "ok" : "NO RESPONDE", puerta.abierta() ? "abierto" : "cerrado");
    }

    // Latido: el master sabe que la caja sigue viva.
    if (millis() - ultimoEnvio >= INTERVALO_ENVIO) {
        ultimoEnvio = millis();
        enviarEstado();
    }
}
