#include <Arduino.h>

#include "helpers/general.h"
#include "helpers/jared.h"

// ========================================
// TOOLNEST - NODO RFID (tarjeta HF + servo)
//   - Valida la tarjeta contra la lista de la base de datos.
//   - Abre el servo con una tarjeta valida y avisa a los otros nodos (CajaProtocolo).
//   - Con la puerta abierta el servo queda suelto (se mueve a mano); se reactiva y cierra
//     con otra tarjeta valida, a los VENTANA_APERTURA_MS (60 s) o por intrusion.
//   - Manda su estado de 128 bits al master (base de datos) cada 0.1 s.
// ========================================

const uint8_t CONTROLADOR_ID = 2;   // dieguito es el 1
const uint8_t CANAL_ESPNOW = 1;     // debe coincidir con master y con el canal del router
// Una lectura se repite ~1 s (por si se pierde un paquete) y luego se borra, asi el master
// la cuenta una sola vez y la misma tarjeta otra vez despues cuenta como lectura nueva.
const unsigned long MANTENER_TARJETA = 1000;
const unsigned long REENVIO_ACCESO_MS = 200;
const unsigned long IGNORAR_REPETIDA_MS = 3000;  // margen para retirar la tarjeta
const unsigned long SIN_SENSORES_MS = 2000;      // sin noticias del nodo de sensores = no sabemos nada de la puerta
// Solo una tarjeta cierra (o VENTANA_APERTURA_MS, 60 s). El TCRT ya no cierra: una mano frente
// al sensor se leia como "puerta cerrada". Una tarjeta en los primeros MIN_ABIERTO_MS tras abrir
// se ignora: es la misma lectura repetida y cerraba la caja al abrirla.
const unsigned long MIN_ABIERTO_MS = 3000;

// Ultima lectura, para el master
uint32_t tarjeta = 0;
bool tarjetaAutorizada = false;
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

// ---------------- ENVIO ----------------

// Estado de 128 bits al master, cada 0.1 s (ver general.h).
BinarySerialization::Rfid buildState() {
    BinarySerialization::Rfid e{};
    e.controladorID = CONTROLADOR_ID;
    if (millis() - ultimaTarjeta < MANTENER_TARJETA) {
        e.tarjeta = tarjeta;
        e.autorizado = tarjetaAutorizada;
    }
    e.servoAbierto = puerta.abierta();   // caja desbloqueada: el dashboard la muestra "en uso"
    return e;
}

// Cada lectura: al master (base de datos) y a los otros nodos (pantalla, sensores).
void onCard(const char *uid, const char *nombre, bool autorizado) {
    // La misma tarjeta otra vez antes de IGNORAR_REPETIDA_MS: aun no la retiran, se ignora.
    // Cada lectura repetida reinicia la espera, asi dejarla puesta no cuenta como acceso nuevo.
    static uint32_t ultimoUid = 0;
    static unsigned long ultimoUidVisto = 0;
    const uint32_t id = BinarySerialization::uidFromHex(uid);
    const bool repetida = id == ultimoUid && millis() - ultimoUidVisto < IGNORAR_REPETIDA_MS;
    ultimoUid = id;
    ultimoUidVisto = millis();
    if (repetida) return;
    const bool cierra = autorizado && puerta.abierta();   // segunda tarjeta: bloquea
    if (cierra && millis() - servoAbiertoDesde < MIN_ABIERTO_MS) return;

    tarjeta = id;
    tarjetaAutorizada = autorizado;
    ultimaTarjeta = millis();

    ultimoAcceso = CajaProtocolo::acceso(++accesoSeq,
                                         cierra ? CajaProtocolo::ACCESO_CERRADO
                                         : autorizado ? CajaProtocolo::ACCESO_VALIDO : CajaProtocolo::ACCESO_DENEGADO,
                                         autorizado ? nombre : "");
    CajaProtocolo::enviar(ultimoAcceso);
    reenviosPendientes = CajaProtocolo::REENVIOS_ACCESO;
    ultimoReenvio = millis();

    if (cierra) {
        puerta.cerrar();
        Serial.println("Servo cerrado: tarjeta");
    } else if (autorizado && !cajaAbierta && cajaAlarma == CajaProtocolo::ALARMA_NINGUNA) {   // puerta abierta o alarma: nada que desbloquear
        puerta.abrir();
        servoAbiertoDesde = millis();
        vistaAbierta = false;
    }
}

void repeatAccess() {
    if (!reenviosPendientes || millis() - ultimoReenvio < REENVIO_ACCESO_MS) return;
    ultimoReenvio = millis();
    reenviosPendientes--;
    CajaProtocolo::enviar(ultimoAcceso);
}

// ---------------- NODO DE SENSORES ----------------

void readBox() {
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

void updateServo() {
    if (!puerta.abierta()) return;
    if (cajaAlarma == CajaProtocolo::ALARMA_INTRUSION) {   // forzada: cerrar de inmediato
        puerta.cerrar();
        Serial.println("Servo cerrado por intrusion");
        return;
    }
    if (cajaAbierta && !vistaAbierta) {                   // puerta recien abierta: servo libre para moverlo a mano
        puerta.soltar();
        vistaAbierta = true;
        Serial.println("Servo suelto: puerta abierta");
    }
    if (millis() - servoAbiertoDesde >= CajaProtocolo::VENTANA_APERTURA_MS) {
        puerta.cerrar();
        Serial.println("Servo cerrado: 60 s sin otra tarjeta");
    }
}

// ---------------- Programa ----------------

void setup() {
    // El pin RX se usa para el servo, asi que el serial USB queda solo para imprimir.
    Serial.begin(115200, SERIAL_8N1, SERIAL_TX_ONLY);
    delay(1000);

    initEspNow(CANAL_ESPNOW);
    reportEvery100ms(buildState);

    if (USAR_BASE_DE_DATOS) {
        // Join the router for the database. Not blocking: the box works while it connects.
        // shortcut: without the router, WiFi scanning can delay ESP-NOW packets to the master
        WiFi.begin(WIFI_SSID, WIFI_PASSWORD);
        loadCards();
    } else {
        loadFixedCards();
    }
    puerta.onIdentify(identify);
    puerta.onEvent(onCard);
    puerta.begin();   // lector HF y servo
}

void loop() {
    refreshCards(CONTROLADOR_ID, puerta.abierta() || cajaAbierta);
    puerta.update();
    readBox();
    updateServo();
    repeatAccess();

    // Para saber que el loop sigue vivo y el lector esta escuchando.
    static unsigned long ultimoLatidoSerial = 0;
    if (millis() - ultimoLatidoSerial >= 5000) {
        ultimoLatidoSerial = millis();
        Serial.printf("[HF] esperando tarjeta (lector %s, servo %s)\n",
                      puerta.lectorOk() ? "ok" : "NO RESPONDE", puerta.abierta() ? "abierto" : "cerrado");
    }
}
