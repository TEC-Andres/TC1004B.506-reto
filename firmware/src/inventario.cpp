#include <Arduino.h>
#include <ESP8266WiFi.h>

#include "helpers/general.h"
#include "helpers/inventario.h"

using namespace CajaProtocolo;

// ========================================
// TOOLNEST - NODO DE PANTALLA E INVENTARIO (LCD + YRM100)
//   - El inventario de referencia se toma al arrancar.
//   - Con la puerta abierta se compara cada ESCANEO_MS (y una vez mas al cerrar): cada
//     herramienta que entra o sale va al master al momento, y el dashboard la atribuye a
//     quien abrio (ultimo acceso autorizado).
//   - Muestra quien abrio (responsable), bienvenida, denegado y alarmas.
//   Escucha al nodo RFID (acceso) y al de sensores (puerta, alarma).
// ========================================

const uint8_t CONTROLADOR_ID = 3;   // dieguito es el 1, jared el 2
const uint8_t CANAL_ESPNOW = 1;     // debe coincidir con master y los demas nodos

const unsigned long ESCANEO_MS = 5000;     // lectura continua por comparacion (abierta: una cada 3 s)
const unsigned long AUSENTE_MS = 3000;          // puerta cerrada: sin leerse este tiempo = salio
const unsigned long REVISION_REPOSO_MS = 250;
const unsigned long MENSAJE_MS = 3000;    // bienvenida / denegado
const unsigned long RESULTADO_MS = 10000;  // resumen del inventario tras cerrar
const unsigned long SIN_SENSORES_MS = 2000;

// ---------------- Estado ----------------

enum Fase : uint8_t { F_BASE, F_REPOSO, F_ABIERTA, F_CONTANDO, F_RESULTADO };

Fase fase = F_BASE;
unsigned long faseDesde = 0;

char responsable[17] = "";          // quien paso la tarjeta valida
unsigned long responsableDesde = 0;
char responsableResultado[17] = ""; // responsable de la apertura que se esta resumiendo
uint8_t nAgregados = 0, nSacados = 0;      // total de la apertura actual / la ultima

// Herramientas que entraron / salieron en el ultimo cierre, pendientes de mandar al master.
// Cada evento se repite REPETIR_EVENTO veces (un paquete perdido no lo borra); el master
// descarta las repeticiones por seq.
const uint8_t REPETIR_EVENTO = 3;
const uint8_t MAX_EVENTOS = 2 * InventarioUhf::MAX_TAGS;
BinarySerialization::EventoInventario eventos[MAX_EVENTOS];
uint8_t nEventos = 0, eventoActual = 0, repeticiones = 0;
uint8_t eventoSeq = 0;

unsigned long mensajeHasta = 0;
char mensaje0[17] = "", mensaje1[17] = "";

bool cajaAbierta = false;
uint8_t cajaAlarma = ALARMA_NINGUNA;
unsigned long ultimaCaja = 0;
bool seqVisto = false;
uint8_t ultimoSeq = 0;

void queueEvents(const InventarioUhf::Epc *lista, uint8_t n, bool entrada) {
    // lo que aun no se mando se conserva, delante de lo nuevo
    memmove(eventos, eventos + eventoActual, (nEventos - eventoActual) * sizeof eventos[0]);
    nEventos -= eventoActual;
    eventoActual = 0;
    for (uint8_t i = 0; i < n && nEventos < MAX_EVENTOS; i++) {
        BinarySerialization::EventoInventario &e = eventos[nEventos++];
        e = {};
        e.controladorID = CONTROLADOR_ID;
        e.seq = ++eventoSeq;
        e.entrada = entrada;
        BinarySerialization::putEpc(e, lista[i].bytes, lista[i].len);
    }
}

// Estado de 128 bits al master, cada 0.1 s (ver general.h).
BinarySerialization::Inventario buildState() {
    BinarySerialization::Inventario e{};
    e.controladorID = CONTROLADOR_ID;
    e.fase = fase;
    e.puertaAbierta = cajaAbierta;
    e.alarma = cajaAlarma;
    e.nBase = inventario.nBase();
    e.nLeidos = inventario.nLeidos();
    e.nAgregados = nAgregados;
    e.nSacados = nSacados;
    return e;
}

void goToPhase(Fase f) {
    fase = f;
    faseDesde = millis();
}

void showMessage(const char *l0, const char *l1) {
    strlcpy(mensaje0, l0, sizeof mensaje0);
    strlcpy(mensaje1, l1, sizeof mensaje1);
    mensajeHasta = millis() + MENSAJE_MS;
}

// Compara el ultimo escaneo con la referencia, manda lo que cambio y lo deja como referencia.
void compareInventory(const char *quien) {
    InventarioUhf::Epc agregados[InventarioUhf::MAX_TAGS], sacados[InventarioUhf::MAX_TAGS];
    const uint8_t a = inventario.agregados(agregados, InventarioUhf::MAX_TAGS);
    const uint8_t s = inventario.sacados(sacados, InventarioUhf::MAX_TAGS);
    nAgregados = min(nAgregados + a, 63);   // 6 bits en el paquete Inventario
    nSacados = min(nSacados + s, 63);

    Serial.printf("INVENTARIO (%s, responsable: %s): %u en la caja\n",
                  fase == F_ABIERTA ? "abierta" : fase == F_REPOSO ? "cerrada" : "tras cerrar", quien, inventario.nLeidos());
    printList("agregados", agregados, min<uint8_t>(a, InventarioUhf::MAX_TAGS), a);
    printList("sacados", sacados, min<uint8_t>(s, InventarioUhf::MAX_TAGS), s);

    // Cada herramienta va al master (EventosInventario); quien la saco lo deduce el dashboard
    // del ultimo acceso autorizado a la caja.
    queueEvents(agregados, min<uint8_t>(a, InventarioUhf::MAX_TAGS), true);
    queueEvents(sacados, min<uint8_t>(s, InventarioUhf::MAX_TAGS), false);
    inventario.fijarBase();
}

// ---------------- Mensajes de los otros nodos ----------------

void onOpened() {
    nAgregados = nSacados = 0;
    inventario.iniciarEscaneo();
    goToPhase(F_ABIERTA);
}

void onClosed() {
    // El responsable queda guardado para el resumen; la siguiente apertura empieza limpia.
    strlcpy(responsableResultado, responsable[0] ? responsable : "Sin acceso", sizeof responsableResultado);
    responsable[0] = '\0';
    inventario.iniciarEscaneo();
    goToPhase(F_CONTANDO);
}

void readMessages() {
    Mensaje m;
    while (CajaProtocolo::recibir(m)) {
        if (m.tipo == TIPO_ACCESO) {
            if (seqVisto && m.seq == ultimoSeq) continue;   // repeticion del mismo acceso
            seqVisto = true;
            ultimoSeq = m.seq;

            if (m.valor == ACCESO_VALIDO) {
                strlcpy(responsable, m.nombre, sizeof responsable);
                responsableDesde = millis();
                showMessage("Bienvenido,", m.nombre);
            } else if (m.valor == ACCESO_DENEGADO) {
                showMessage("Acceso denegado", "");
            }
        } else if (m.tipo == TIPO_CAJA) {
            const bool abierta = m.valor;
            ultimaCaja = millis();
            cajaAlarma = m.alarma;
            if (abierta != cajaAbierta) {
                cajaAbierta = abierta;
                if (abierta) onOpened();
                else onClosed();
            }
        }
    }

    // Sin noticias del nodo de sensores: no se sabe nada de la puerta.
    if (millis() - ultimaCaja > SIN_SENSORES_MS) cajaAlarma = ALARMA_NINGUNA;
}

// ---------------- Pantalla ----------------

void draw(unsigned long ahora) {
    char l1[17];

    if (ahora < mensajeHasta && cajaAlarma == ALARMA_NINGUNA) {
        lcdShow(mensaje0, mensaje1);
        return;
    }

    switch (fase) {
        case F_BASE:
            lcdShow("Inventario base", "Leyendo...");
            break;
        case F_REPOSO:
            snprintf(l1, sizeof l1, "Herramientas: %u", inventario.nBase());
            lcdShow("Acerca tarjeta", l1);
            break;
        case F_ABIERTA:
            if (cajaAlarma == ALARMA_INTRUSION) lcdShow("ALARMA!", "Puerta forzada");
            else if (cajaAlarma == ALARMA_TIEMPO) lcdShow("Cierra la puerta", responsable);
            else lcdShow("Abierta:", responsable[0] ? responsable : "Sin acceso");
            break;
        case F_CONTANDO:
            lcdShow("Contando...", "");
            break;
        case F_RESULTADO:
            if (nAgregados == 0 && nSacados == 0) strcpy(l1, "Sin cambios");
            else snprintf(l1, sizeof l1, "+%u  -%u", nAgregados, nSacados);
            lcdShow(responsableResultado, l1);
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
    lcdShow("Iniciando...", "");

    initEspNow(CANAL_ESPNOW);
    // El master descarta un evento con el mismo seq que el anterior: tras reiniciar este nodo,
    // empezar en 0 podria repetir el ultimo seq que vio y perder el primer evento.
    eventoSeq = RANDOM_REG32;
    // Cada 0.1 s: el siguiente evento pendiente, o el estado si no hay ninguno.
    everyTick([] {
        if (eventoActual == nEventos) return BinarySerialization::send(buildState());
        const bool ok = BinarySerialization::send(eventos[eventoActual]);
        if (++repeticiones == REPETIR_EVENTO) {
            repeticiones = 0;
            eventoActual++;
        }
        return ok;
    });

    const bool uhfOk = inventario.begin();
    Serial.printf("YRM100: %s\n", uhfOk ? "OK" : "NO RESPONDE");
    if (!uhfOk) {
        lcdShow("UHF no responde", "");
        delay(2000);
    }

    inventario.iniciarEscaneo();
    goToPhase(F_BASE);
}

void loop() {
    const unsigned long ahora = millis();

    inventario.update();   // en cada vuelta: vacia el buffer serial del YRM100
    readMessages();

    switch (fase) {
        case F_BASE:
            if (ahora - faseDesde >= ESCANEO_MS) {
                // Lo que ya estaba al arrancar tambien va al master (base vacia: todo es "agregado");
                // si no, el dashboard nunca se entera de lo que hay en la caja.
                InventarioUhf::Epc base[InventarioUhf::MAX_TAGS];
                queueEvents(base, min<uint8_t>(inventario.agregados(base, InventarioUhf::MAX_TAGS), InventarioUhf::MAX_TAGS), true);
                inventario.fijarBase();
                Serial.printf("Inventario base: %u herramientas\n", inventario.nBase());
                goToPhase(F_REPOSO);
            }
            break;
        case F_REPOSO:
            // Tarjeta valida pero nadie abrio: el responsable caduca.
            if (responsable[0] && ahora - responsableDesde >= VENTANA_APERTURA_MS) responsable[0] = '\0';
            // Tambien con la puerta "cerrada" (el TCRT no siempre ve la puerta abrirse): cada tag
            // se sigue por separado. Uno que no se lee en AUSENTE_MS salio; uno nuevo, entro.
            if (ahora - faseDesde >= REVISION_REPOSO_MS) {
                faseDesde = ahora;
                inventario.olvidarSinLeer(AUSENTE_MS);
                const uint8_t salieron = inventario.sacados(nullptr, 0);   // solo cuenta, no copia
                if (salieron || inventario.agregados(nullptr, 0)) {
                    compareInventory(responsable[0] ? responsable : "Sin acceso");
                    if (salieron) showMessage("Herramienta", "retirada");
                }
            }
            break;
        case F_CONTANDO:
            if (ahora - faseDesde >= ESCANEO_MS) {
                compareInventory(responsableResultado);
                goToPhase(F_RESULTADO);
            }
            break;
        case F_RESULTADO:
            if (ahora - faseDesde >= RESULTADO_MS) goToPhase(F_REPOSO);
            break;
        case F_ABIERTA:
            // Cada ESCANEO_MS con la puerta abierta: lo que salio o entro se manda ya.
            if (ahora - faseDesde >= ESCANEO_MS) {
                compareInventory(responsable[0] ? responsable : "Sin acceso");
                inventario.iniciarEscaneo();
                faseDesde = ahora;
            }
            break;
    }

    draw(ahora);
}
