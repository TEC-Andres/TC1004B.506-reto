#include <Arduino.h>
#include <ESP8266WiFi.h>
#include <LiquidCrystal_I2C.h>
#include <SoftwareSerial.h>
#include <Wire.h>

#include "BinarySerialization.h"
#include "CajaProtocolo.h"
#include "InventarioUhf.h"
#include "YRM100.h"

using namespace CajaProtocolo;

// ========================================
// TOOLNEST - NODO DE PANTALLA E INVENTARIO (LCD + YRM100)
//   - El inventario de referencia se toma al arrancar y despues de cada cierre.
//   - Al cerrarse la puerta se vuelve a escanear y se compara: que se agrego, que se saco.
//   - Muestra quien abrio (responsable), bienvenida, denegado y alarmas.
//   Escucha al nodo RFID (acceso) y al de sensores (puerta, alarma).
// ========================================

const uint8_t CANAL_ESPNOW = 1;     // debe coincidir con master y los demas nodos

const unsigned long ESCANEO_MS = 5000;     // tiempo de lectura continua para contar los tags
const unsigned long MENSAJE_MS = 3000;     // bienvenida / denegado
const unsigned long RESULTADO_MS = 10000;  // resumen del inventario tras cerrar
const unsigned long SIN_SENSORES_MS = 2000;

// ---------------- Conexiones del NodeMCU ----------------
//  LCD I2C         SDA  -> D2      SCL  -> D1
//  YRM100          TXD  -> D4      RXD  -> D3      EN -> 3.3V
const uint8_t LCD_SDA_PIN = D2;
const uint8_t LCD_SCL_PIN = D1;
const uint8_t UHF_RX_PIN = D4;  // el NodeMCU recibe del TXD del YRM100
const uint8_t UHF_TX_PIN = D3;  // el NodeMCU manda al RXD del YRM100

const uint32_t UHF_BAUD_FABRICA = 115200;  // velocidad con la que viene el YRM100
const uint32_t UHF_BAUD = 38400;           // mas lenta: el WiFi no corrompe el SoftwareSerial
const int UHF_RX_BUFFER = 512;             // grande, para no perder bytes mientras se escribe la LCD

SoftwareSerial uhfSerial;
YRM100 uhf(uhfSerial);
InventarioUhf inventario(uhf);
LiquidCrystal_I2C lcd(0x27, 16, 2);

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

// ---------------- LCD ----------------

char lcdLineas[2][17] = {};

// Reescribe solo las lineas que cambiaron (sin lcd.clear(), para que no parpadee
// y para no tardar en el I2C mientras llegan datos del UHF).
void lcdMostrar(const char *l0, const char *l1) {
    const char *lineas[2] = {l0, l1};
    for (uint8_t fila = 0; fila < 2; fila++) {
        char relleno[17];
        snprintf(relleno, sizeof relleno, "%-16.16s", lineas[fila]);
        if (strcmp(relleno, lcdLineas[fila]) != 0) {
            lcd.setCursor(0, fila);
            lcd.print(relleno);
            strcpy(lcdLineas[fila], relleno);
        }
    }
}

// ---------------- Estado ----------------

enum Fase : uint8_t { F_BASE, F_REPOSO, F_ABIERTA, F_CONTANDO, F_RESULTADO };

Fase fase = F_BASE;
unsigned long faseDesde = 0;

char responsable[17] = "";          // quien paso la tarjeta valida
unsigned long responsableDesde = 0;
char responsableResultado[17] = ""; // responsable de la apertura que se esta resumiendo
uint8_t nAgregados = 0, nSacados = 0;

unsigned long mensajeHasta = 0;
char mensaje0[17] = "", mensaje1[17] = "";

bool cajaAbierta = false;
uint8_t cajaAlarma = ALARMA_NINGUNA;
unsigned long ultimaCaja = 0;
bool seqVisto = false;
uint8_t ultimoSeq = 0;

void irAFase(Fase f) {
    fase = f;
    faseDesde = millis();
}

void mostrarMensaje(const char *l0, const char *l1) {
    strlcpy(mensaje0, l0, sizeof mensaje0);
    strlcpy(mensaje1, l1, sizeof mensaje1);
    mensajeHasta = millis() + MENSAJE_MS;
}

void imprimirLista(const char *titulo, const InventarioUhf::Epc *lista, uint8_t n, uint8_t total) {
    Serial.printf("  %s: %u\n", titulo, total);
    for (uint8_t i = 0; i < n; i++) {
        char hex[2 * InventarioUhf::MAX_EPC + 1];
        lista[i].hex(hex);
        Serial.printf("    %s\n", hex);
    }
}

// Compara el escaneo con la referencia y deja el resumen listo para la pantalla.
void cerrarInventario() {
    InventarioUhf::Epc agregados[InventarioUhf::MAX_TAGS], sacados[InventarioUhf::MAX_TAGS];
    nAgregados = inventario.agregados(agregados, InventarioUhf::MAX_TAGS);
    nSacados = inventario.sacados(sacados, InventarioUhf::MAX_TAGS);

    Serial.printf("INVENTARIO tras cerrar (responsable: %s): %u en la caja\n",
                  responsableResultado, inventario.nLeidos());
    imprimirLista("agregados", agregados, min<uint8_t>(nAgregados, InventarioUhf::MAX_TAGS), nAgregados);
    imprimirLista("sacados", sacados, min<uint8_t>(nSacados, InventarioUhf::MAX_TAGS), nSacados);

    // TODO: mandar agregados/sacados + responsable a la base de datos (falta definir en helperSQL).
    inventario.fijarBase();
}

// ---------------- Mensajes de los otros nodos ----------------

void alAbrirse() {
    irAFase(F_ABIERTA);
}

void alCerrarse() {
    // El responsable queda guardado para el resumen; la siguiente apertura empieza limpia.
    strlcpy(responsableResultado, responsable[0] ? responsable : "Sin acceso", sizeof responsableResultado);
    responsable[0] = '\0';
    inventario.iniciarEscaneo();
    irAFase(F_CONTANDO);
}

void leerMensajes() {
    Mensaje m;
    while (CajaProtocolo::recibir(m)) {
        if (m.tipo == TIPO_ACCESO) {
            if (seqVisto && m.seq == ultimoSeq) continue;   // repeticion del mismo acceso
            seqVisto = true;
            ultimoSeq = m.seq;

            if (m.valor == ACCESO_VALIDO) {
                strlcpy(responsable, m.nombre, sizeof responsable);
                responsableDesde = millis();
                mostrarMensaje("Bienvenido,", m.nombre);
            } else if (m.valor == ACCESO_DENEGADO) {
                mostrarMensaje("Acceso denegado", "");
            }
        } else if (m.tipo == TIPO_CAJA) {
            const bool abierta = m.valor;
            ultimaCaja = millis();
            cajaAlarma = m.alarma;
            if (abierta != cajaAbierta) {
                cajaAbierta = abierta;
                if (abierta) alAbrirse();
                else alCerrarse();
            }
        }
    }

    // Sin noticias del nodo de sensores: no se sabe nada de la puerta.
    if (millis() - ultimaCaja > SIN_SENSORES_MS) cajaAlarma = ALARMA_NINGUNA;
}

// ---------------- Pantalla ----------------

void pintar(unsigned long ahora) {
    char l1[17];

    if (ahora < mensajeHasta && cajaAlarma == ALARMA_NINGUNA) {
        lcdMostrar(mensaje0, mensaje1);
        return;
    }

    switch (fase) {
        case F_BASE:
            lcdMostrar("Inventario base", "Leyendo...");
            break;
        case F_REPOSO:
            snprintf(l1, sizeof l1, "Herramientas: %u", inventario.nBase());
            lcdMostrar("Acerca tarjeta", l1);
            break;
        case F_ABIERTA:
            if (cajaAlarma == ALARMA_INTRUSION) lcdMostrar("ALARMA!", "Puerta forzada");
            else if (cajaAlarma == ALARMA_TIEMPO) lcdMostrar("Cierra la puerta", responsable);
            else lcdMostrar("Abierta:", responsable[0] ? responsable : "Sin acceso");
            break;
        case F_CONTANDO:
            lcdMostrar("Contando...", "");
            break;
        case F_RESULTADO:
            if (nAgregados == 0 && nSacados == 0) strcpy(l1, "Sin cambios");
            else snprintf(l1, sizeof l1, "+%u  -%u", nAgregados, nSacados);
            lcdMostrar(responsableResultado, l1);
            break;
    }
}

// ---------------- Programa ----------------

void setup() {
    Serial.begin(115200);
    delay(1000);

    // Primero el YRM100 con el WiFi apagado, despues ESP-NOW.
    WiFi.mode(WIFI_OFF);
    beginUhfSerial();

    Wire.begin(LCD_SDA_PIN, LCD_SCL_PIN);
    lcd.init();
    lcd.backlight();
    lcdMostrar("Iniciando...", "");

    // Este nodo no manda estado a la base de datos: solo usa ESP-NOW para hablar con los otros.
    if (!BinarySerialization::begin(CANAL_ESPNOW) || !CajaProtocolo::begin()) {
        Serial.println("ESP-NOW fallo, reiniciando");
        delay(1000);
        ESP.restart();
    }

    const bool uhfOk = inventario.begin();
    Serial.printf("YRM100: %s\n", uhfOk ? "OK" : "NO RESPONDE");
    if (!uhfOk) {
        lcdMostrar("UHF no responde", "");
        delay(2000);
    }

    inventario.iniciarEscaneo();
    irAFase(F_BASE);
}

void loop() {
    const unsigned long ahora = millis();

    inventario.update();   // en cada vuelta: vacia el buffer serial del YRM100
    leerMensajes();

    switch (fase) {
        case F_BASE:
            if (ahora - faseDesde >= ESCANEO_MS) {
                inventario.fijarBase();
                Serial.printf("Inventario base: %u herramientas\n", inventario.nBase());
                irAFase(F_REPOSO);
            }
            break;
        case F_REPOSO:
            // Tarjeta valida pero nadie abrio: el responsable caduca.
            if (responsable[0] && ahora - responsableDesde >= VENTANA_APERTURA_MS) responsable[0] = '\0';
            break;
        case F_CONTANDO:
            if (ahora - faseDesde >= ESCANEO_MS) {
                cerrarInventario();
                irAFase(F_RESULTADO);
            }
            break;
        case F_RESULTADO:
            if (ahora - faseDesde >= RESULTADO_MS) irAFase(F_REPOSO);
            break;
        case F_ABIERTA:
            break;
    }

    pintar(ahora);
}
