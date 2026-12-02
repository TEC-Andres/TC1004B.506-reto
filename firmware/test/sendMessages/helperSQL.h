/*
#   helperSQL: everything the master needs to store the slaves' data in ToolNest (MySQL).
#
#   record() is called for every packet (every 0.1 s per slave) and only touches RAM.
#   flush() is called from loop(); every 3 s it turns the accumulated window into a few
#   multi-row statements (one round trip per table, not one per packet):
#     LecturasSensores   1 row per sensor per window: average luz, % of time with object,
#                        tools in the box (YRM100, from the inventory node)
#     Caja               current lights / alarm / locked state (locked = RFID servo closed)
#     Accesos            1 row per HF card read
#     EventosInventario  1 row per tool placed (entrada) or taken (salida), from the YRM100
#     EventosActuadores  1 row per actuator change (on/off), not per sample
#   The RFID box also uses this file (readCards) to read its own allowed cards.
#   Rows are matched to the DB by controladorID in Controladores.identificador (a comma
#   list, e.g. '2,1' when two boards share one box) and by the
#   tipoSensor / tipoActuador names below; anything not registered in the DB is skipped
#   by the JOINs instead of breaking a foreign key.
#
#   Copyright (C) Tecnólogico de Monterrey
#
#   Archivo: helperSQL.h
*/
#pragma once
#include <ESP8266WiFi.h>
#include <MySQL_Connection.h>   // https://github.com/ChuckBell/MySQL_Connector_Arduino
#include <MySQL_Cursor.h>
#include "BinarySerialization.h"
#include "Tarjetas.h"
#include "secrets.h"   // WIFI_SSID, WIFI_PASSWORD, DB_HOST, DB_PORT, DB_USER, DB_PASSWORD

#ifndef DB_NAME
#define DB_NAME "ToolNest"
#endif

namespace helperSQL {

constexpr uint32_t INTERVALO_MS = 3000;   // one DB round per 3 s
constexpr uint32_t EVENTO_MS = 1000;      // sooner when a card, servo, alarm or tool event is waiting
constexpr uint8_t MAX_NODOS = 8;
constexpr uint8_t MAX_ACCESOS = 16;       // card/tag reads per window
constexpr uint8_t MAX_CAMBIOS = 32;
constexpr uint8_t MAX_MOVIMIENTOS = 64;   // tools placed/taken per window       // actuator changes per window

// Names the DB rows must use (Sensores.tipoSensor / Actuadores.tipoActuador).
constexpr const char *SENSOR_LDR = "LDR";
constexpr const char *SENSOR_TCRT = "TCRT5000";
constexpr const char *SENSOR_UHF = "YRM100";
constexpr const char *ACT_ALARMA = "BUZZER_ACTIVO";
constexpr const char *ACT_BUZZER = "BUZZER_PASIVO";
constexpr const char *ACT_LED = "LED_RGB";
constexpr const char *ACT_SERVO = "SERVO";

struct Nodo {             // one controller
    uint8_t id;
    bool conocido;        // previo is valid (first sensor packet only seeds it)
    BinarySerialization::Sensores previo;   // last packet, kept across windows to detect changes
    uint32_t tarjetaPrevia;                 // RFID: the box repeats a read ~1 s, count it once
    BinarySerialization::Inventario inventario;   // last inventory packet
    bool rfidConocido;    // servoAbierto is valid (first RFID packet only seeds it)
    bool servoAbierto;
    bool seqInvVisto;     // inventory events are repeated; seqInv drops the repeats
    uint8_t seqInv;
    uint16_t muestras;    // ---- reset every window ----
    uint32_t sumaLuz;
    uint16_t conObjeto;
    bool huboAlarma;
    bool hayInventario;
    bool hayRfid;
};

struct Acceso {
    uint8_t ctrl, autorizado;
    uint32_t t;
    char hex[9];
};

struct Movimiento {      // one tool placed in / taken from the box
    uint8_t ctrl, entrada;
    uint32_t t;
    char epc[25];
};

struct Cambio {
    uint8_t ctrl, rgb;    // rgb: LED bits for detalle
    uint32_t t;
    const char *tipo, *accion;
};

struct Ventana {
    Nodo nodos[MAX_NODOS];
    uint8_t nNodos;
    Acceso accesos[MAX_ACCESOS];
    uint8_t nAccesos;
    Cambio cambios[MAX_CAMBIOS];
    uint8_t nCambios;
    Movimiento movimientos[MAX_MOVIMIENTOS];
    uint8_t nMovimientos;
    uint16_t perdidos;    // events that didn't fit
};

static Ventana ventana;
static WiFiClient cliente;
static MySQL_Connection conn(&cliente);
static char dbUser[] = DB_USER;
static char dbPassword[] = DB_PASSWORD;
static char dbName[] = DB_NAME;

// ---------------- WiFi / MySQL ----------------

// Joins the router. ESP-NOW then runs on the router's channel, so the slaves must use it too.
inline bool connectWiFi(uint8_t canalEspNow, uint32_t timeoutMs = 15000) {
    WiFi.persistent(false);
    WiFi.mode(WIFI_STA);
    WiFi.begin(WIFI_SSID, WIFI_PASSWORD);
    Serial.print("WiFi \"" WIFI_SSID "\"");
    const uint32_t inicio = millis();
    while (WiFi.status() != WL_CONNECTED && millis() - inicio < timeoutMs) {
        delay(500);
        Serial.print('.');
    }
    if (WiFi.status() != WL_CONNECTED) {
        Serial.println(" sin conexion: solo ESP-NOW, sin base de datos");
        WiFi.disconnect();
        wifi_set_channel(canalEspNow);
        return false;
    }
    Serial.printf(" conectado, IP %s, canal %u\n", WiFi.localIP().toString().c_str(), WiFi.channel());
    if (WiFi.channel() != canalEspNow)
        Serial.printf("!!! El router usa el canal %u: pon CANAL_ESPNOW = %u en los esclavos\n",
                      WiFi.channel(), WiFi.channel());
    return true;
}

inline bool connectDB() {
    if (conn.connected()) return true;
    if (WiFi.status() != WL_CONNECTED) return false;
    IPAddress ip;
    if (!WiFi.hostByName(DB_HOST, ip)) {
        Serial.println("[SQL] no se pudo resolver " DB_HOST);
        return false;
    }
    if (conn.connect(ip, DB_PORT, dbUser, dbPassword, dbName)) return true;
    conn.close();
    return false;
}

inline bool execute(const String &q) {
    Serial.print("[SQL] ");
    Serial.println(q);
    MySQL_Cursor cur(&conn);
    const bool ok = cur.execute(q.c_str());
    if (ok) Serial.printf("[SQL] ok, %d filas\n", cur.get_rows_affected());
    else conn.close();   // forces a reconnect next round
    return ok;
}

// ---------------- Acumulacion (sin red, sin yield) ----------------

inline Nodo *findNode(uint8_t id) {
    for (uint8_t i = 0; i < ventana.nNodos; i++)
        if (ventana.nodos[i].id == id) return &ventana.nodos[i];
    if (ventana.nNodos == MAX_NODOS) return nullptr;
    Nodo &n = ventana.nodos[ventana.nNodos++];
    n = Nodo{};
    n.id = id;
    return &n;
}

inline void logChange(uint8_t ctrl, uint32_t t, const char *tipo, const char *accion, uint8_t rgb = 0) {
    if (ventana.nCambios == MAX_CAMBIOS) { ventana.perdidos++; return; }
    ventana.cambios[ventana.nCambios++] = {ctrl, rgb, t, tipo, accion};
}

// Call for every received packet.
inline void record(const BinarySerialization::Sensores &e) {
    Nodo *n = findNode(e.controladorID);
    if (!n) { ventana.perdidos++; return; }
    const uint32_t t = millis();

    n->muestras++;
    n->sumaLuz += e.luz;
    n->conObjeto += e.objeto;
    n->huboAlarma |= e.alarma;

    const BinarySerialization::Sensores &p = n->previo;
    if (n->conocido) {
        if (e.alarma != p.alarma) logChange(e.controladorID, t, ACT_ALARMA, e.alarma ? "activar_alarma" : "desactivar_alarma");
        if (e.buzzerPasivo != p.buzzerPasivo) logChange(e.controladorID, t, ACT_BUZZER, e.buzzerPasivo ? "encender" : "apagar");
        const uint8_t rgb = e.ledRojo << 2 | e.ledVerde << 1 | e.ledAzul;
        const uint8_t rgbPrevio = p.ledRojo << 2 | p.ledVerde << 1 | p.ledAzul;
        if (rgb != rgbPrevio) logChange(e.controladorID, t, ACT_LED, rgb ? "encender" : "apagar", rgb);
    }
    n->previo = e;
    n->conocido = true;
}

inline void record(const BinarySerialization::Rfid &e) {
    Nodo *n = findNode(e.controladorID);
    if (!n) { ventana.perdidos++; return; }
    const uint32_t t = millis();
    // The box repeats a read for ~1 s and then sends 0, so a read counts once.
    if (e.tarjeta && e.tarjeta != n->tarjetaPrevia) {
        if (ventana.nAccesos == MAX_ACCESOS) ventana.perdidos++;
        else {
            Acceso &a = ventana.accesos[ventana.nAccesos++];
            a = {uint8_t(e.controladorID), uint8_t(e.autorizado), t, {}};
            BinarySerialization::uidToHex(e.tarjeta, a.hex);
        }
    }
    n->tarjetaPrevia = e.tarjeta;

    if (n->rfidConocido && e.servoAbierto != n->servoAbierto)
        logChange(e.controladorID, t, ACT_SERVO, e.servoAbierto ? "abrir" : "cerrar");
    n->servoAbierto = e.servoAbierto;
    n->rfidConocido = n->hayRfid = true;
}

inline void record(const BinarySerialization::EventoInventario &e) {
    Nodo *n = findNode(e.controladorID);
    if (!n) { ventana.perdidos++; return; }
    if (n->seqInvVisto && e.seq == n->seqInv) return;   // repeat of the same event
    n->seqInvVisto = true;
    n->seqInv = e.seq;
    if (ventana.nMovimientos == MAX_MOVIMIENTOS) { ventana.perdidos++; return; }
    Movimiento &m = ventana.movimientos[ventana.nMovimientos++];
    m = {uint8_t(e.controladorID), uint8_t(e.entrada), millis(), {}};
    BinarySerialization::epcToHex(e, m.epc);
}

inline void record(const BinarySerialization::Inventario &e) {
    Nodo *n = findNode(e.controladorID);
    if (!n) { ventana.perdidos++; return; }
    n->inventario = e;
    n->hayInventario = true;
}

// ---------------- Envio (cada 3 s, desde loop) ----------------

// Puts events MySQL didn't take back in the window, so the next round retries them.
// t is kept, so their fechaYHora stays right.
template <class T, uint8_t N> void requeue(T (&dst)[N], uint8_t &n, const T *src, uint8_t m) {
    for (uint8_t i = 0; i < m; i++) {
        if (n == N) { ventana.perdidos++; continue; }
        dst[n++] = src[i];
    }
}

// Values are only numbers and hex the master generated, never text from the packet,
// so nothing here can inject SQL.
inline void appendAge(String &q, uint32_t ahora, uint32_t t) { q += (ahora - t) / 1000; }

inline void insertReadings(const Ventana &v) {
    String q;
    q.reserve(160 + v.nNodos * 110);
    for (uint8_t i = 0; i < v.nNodos; i++) {
        const Nodo &n = v.nodos[i];
        if (n.muestras) {
            const char *tcrt = n.previo.deteccionConfirmada ? "confirmado" : n.previo.objeto ? "detectado" : "libre";
            q += q.length() ? "," : "";
            q += "ROW('" + String(n.id) + "','" + SENSOR_LDR + "'," + String(float(n.sumaLuz) / n.muestras, 1) +
                 ",'" + (n.previo.oscuridad ? "oscuro" : "claro") + "','adc'),";
            q += "ROW('" + String(n.id) + "','" + SENSOR_TCRT + "'," + String(100.0f * n.conObjeto / n.muestras, 1) +
                 ",'" + tcrt + "','%')";
        }
        if (n.hayInventario) {   // tools in the box; texto = last close (+added -removed)
            const BinarySerialization::Inventario &e = n.inventario;
            q += q.length() ? "," : "";
            q += "ROW('" + String(n.id) + "','" + SENSOR_UHF + "'," + String(unsigned(e.nBase)) + ",'+" +
                 String(unsigned(e.nAgregados)) + " -" + String(unsigned(e.nSacados)) + "','tags')";
        }
    }
    if (!q.length()) return;
    execute("INSERT INTO LecturasSensores (lecturaID, sensorID, valorNumerico, valorTexto, unidad) "
             "SELECT UUID(), s.sensorID, v.valor, v.texto, v.unidad FROM (VALUES " + q +
             ") AS v(ctrl, tipo, valor, texto, unidad) "
             "JOIN Controladores c ON FIND_IN_SET(v.ctrl, c.identificador) "
             "JOIN Sensores s ON s.controladorID = c.controladorID AND s.tipoSensor = v.tipo "
             "AND s.estatus = 'Activado'");
}

inline void updateBoxes(const Ventana &v) {
    String q;
    for (uint8_t i = 0; i < v.nNodos; i++) {
        const Nodo &n = v.nodos[i];
        if (!n.muestras && !n.hayRfid) continue;
        const bool luces = n.previo.ledRojo || n.previo.ledVerde || n.previo.ledAzul;
        // NULL = this board doesn't know (sensor boards have no servo, the RFID board no lights)
        q += q.length() ? "," : "";
        q += "ROW('" + String(n.id) + "'," + (!n.muestras ? "NULL," : luces ? "1," : "0,") +
             (!n.muestras ? "NULL," : n.huboAlarma ? "1," : "0,") +
             (!n.hayRfid ? "NULL)" : n.servoAbierto ? "1)" : "0)");
    }
    if (!q.length()) return;
    // Several boards can share one box: OR their flags so one board's 0 doesn't hide another's 1.
    // MAX skips NULLs; COALESCE keeps the stored value when no board in the box knows it.
    execute("UPDATE Caja k JOIN (SELECT c.cajaID, MAX(v.luces) AS luces, MAX(v.alarma) AS alarma, "
             "MAX(v.abierta) AS abierta FROM (VALUES " + q +
             ") AS v(ctrl, luces, alarma, abierta) JOIN Controladores c ON FIND_IN_SET(v.ctrl, c.identificador) "
             "GROUP BY c.cajaID) x ON x.cajaID = k.cajaID "
             "SET k.tieneLucesEncendidas = COALESCE(x.luces, k.tieneLucesEncendidas), "
             "k.estaActivaProtocoloDeAlarma = COALESCE(x.alarma, k.estaActivaProtocoloDeAlarma), "
             "k.estaBloqueada = COALESCE(NOT x.abierta, k.estaBloqueada)");
}

inline bool insertAccesses(const Ventana &v, uint32_t ahora) {
    if (!v.nAccesos) return true;
    String q;
    for (uint8_t i = 0; i < v.nAccesos; i++) {
        const Acceso &a = v.accesos[i];
        q += i ? "," : "";
        q += "ROW('" + String(a.ctrl) + "','" + a.hex + "','" + (a.autorizado ? "autorizado" : "denegado") + "',";
        appendAge(q, ahora, a.t);
        q += ")";
    }
    // tarjetaID is a FK to RFID: set only when the card is registered, codigoLeido always.
    return execute("INSERT INTO Accesos (accesoID, cajaID, tarjetaID, codigoLeido, resultado, motivo, fechaYHora) "
             "SELECT UUID(), c.cajaID, r.tarjetaID, v.codigo, v.resultado, "
             "CONCAT('HF: ', COALESCE(u.nombreDeUsuario, 'Desconocida')), NOW() - INTERVAL v.edad SECOND "
             "FROM (VALUES " + q + ") AS v(ctrl, codigo, resultado, edad) "
             "JOIN Controladores c ON FIND_IN_SET(v.ctrl, c.identificador) "
             "LEFT JOIN RFID r ON r.tarjetaID = v.codigo "
             "LEFT JOIN Usuario u ON u.idUsuario = r.idUsuario");
}

// epcLeido is a FK to EtiquetasHerramienta in the live DB: an unregistered tag would reject
// the whole batch, so the JOIN skips it (register the tag in the dashboard to see it).
inline bool insertInventory(const Ventana &v, uint32_t ahora) {
    if (!v.nMovimientos) return true;
    String q;
    q.reserve(v.nMovimientos * 50);
    for (uint8_t i = 0; i < v.nMovimientos; i++) {
        const Movimiento &m = v.movimientos[i];
        q += i ? "," : "";
        q += "ROW('" + String(m.ctrl) + "','" + m.epc + "','" + (m.entrada ? "entrada" : "salida") + "',";
        appendAge(q, ahora, m.t);
        q += ")";
    }
    return execute("INSERT INTO EventosInventario (eventoInventarioID, sensorID, epcLeido, tipoEvento, fechaYHora) "
             "SELECT UUID(), s.sensorID, t.epc, v.tipo, NOW() - INTERVAL v.edad SECOND "
             "FROM (VALUES " + q + ") AS v(ctrl, epc, tipo, edad) "
             "JOIN Controladores c ON FIND_IN_SET(v.ctrl, c.identificador) "
             "JOIN Sensores s ON s.controladorID = c.controladorID AND s.tipoSensor = '" + SENSOR_UHF + "' "
             "AND s.estatus = 'Activado' "
             "JOIN EtiquetasHerramienta t ON t.epc = v.epc");
}

inline bool insertChanges(const Ventana &v, uint32_t ahora) {
    if (!v.nCambios) return true;
    String q;
    q.reserve(200 + v.nCambios * 60);
    for (uint8_t i = 0; i < v.nCambios; i++) {
        const Cambio &c = v.cambios[i];
        q += i ? "," : "";
        q += "ROW('" + String(c.ctrl) + "','" + c.tipo + "','" + c.accion + "',";
        if (strcmp(c.tipo, ACT_LED) == 0) q += "'R" + String(c.rgb >> 2 & 1) + " G" + String(c.rgb >> 1 & 1) + " B" + String(c.rgb & 1) + "',";
        else q += "NULL,";
        appendAge(q, ahora, c.t);
        q += ")";
    }
    return execute("INSERT INTO EventosActuadores (eventoActuadorID, actuadorID, accion, detalle, fechaYHora) "
             "SELECT UUID(), a.actuadorID, v.accion, v.detalle, NOW() - INTERVAL v.edad SECOND "
             "FROM (VALUES " + q + ") AS v(ctrl, tipo, accion, detalle, edad) "
             "JOIN Controladores c ON FIND_IN_SET(v.ctrl, c.identificador) "
             "JOIN Actuadores a ON a.controladorID = c.controladorID AND a.tipoActuador = v.tipo "
             "AND a.estatus = 'Activado'");
}

// ---------------- Tarjetas autorizadas (las pide la caja RFID) ----------------

// Reads the box's allowed cards. false on any incomplete read, so a bad round never
// erases the box's list; a successful empty result does (everyone was revoked).
inline bool readCards(uint8_t ctrl, Tarjetas::Lista &l) {
    if (!connectDB()) return false;
    // Only the controller number goes into the text. No NULLs: the library can't read them.
    const String q =
        "SELECT COALESCE(x.tarjetaID, ''), COALESCE(x.nombre, ''), COALESCE(x.total, 0) "
        "FROM (SELECT 1) uno LEFT JOIN ("
        "SELECT r.tarjetaID, u.nombreDeUsuario AS nombre, COUNT(*) OVER () AS total "
        "FROM Controladores c "
        "JOIN PermisosAcceso p ON p.cajaID = c.cajaID AND p.tienePermiso "
        "JOIN RFID r ON r.idUsuario = p.idUsuario AND r.estatus = 'activo' "
        "JOIN Usuario u ON u.idUsuario = p.idUsuario "
        "WHERE FIND_IN_SET('" + String(ctrl) + "', c.identificador) "
        "ORDER BY r.tarjetaID LIMIT " + String(Tarjetas::MAX_TARJETAS) +
        ") x ON TRUE";
    MySQL_Cursor cur(&conn);
    if (!cur.execute(q.c_str()) || !cur.get_columns()) {
        conn.close();
        return false;
    }
    l = Tarjetas::Lista{};
    uint16_t filas = 0, total = 0;
    while (row_values *fila = cur.get_next_row()) {
        filas++;
        total = atoi(fila->values[2]);
        Tarjetas::Tarjeta t{};
        if (l.n < Tarjetas::MAX_TARJETAS && Tarjetas::desdeHex(fila->values[0], t)) {
            // the LCD only shows ASCII: one '?' per accented letter
            uint8_t j = 0;
            for (const char *c = fila->values[1]; *c && j < Tarjetas::MAX_NOMBRE - 1; c++)
                if ((*c & 0xC0) != 0x80) t.nombre[j++] = (*c & 0x80) ? '?' : *c;
            l.tarjetas[l.n++] = t;
        }
    }
    if (total > Tarjetas::MAX_TARJETAS)
        Serial.printf("[SQL] caja %u: %u tarjetas, solo caben %u\n", ctrl, total, Tarjetas::MAX_TARJETAS);
    const uint16_t esperadas = total == 0 ? 1 : total < Tarjetas::MAX_TARJETAS ? total : Tarjetas::MAX_TARJETAS;
    if (filas == esperadas) return true;
    conn.close();
    return false;
}

// Call from loop() (it blocks on the network; recurrent tasks keep running in its yields).
inline void flush() {
    static uint32_t ultimo = 0;
    const uint32_t ahora = millis();
    const bool hayEventos = ventana.nAccesos || ventana.nCambios || ventana.nMovimientos;
    if (ahora - ultimo < (hayEventos ? EVENTO_MS : INTERVALO_MS)) return;
    ultimo = ahora;

    if (!connectDB()) {   // keep accumulating: card reads and tool moves wait for the DB
        Serial.println("[SQL] sin conexion a MySQL, se reintenta en 3 s");
        return;
    }

    // Snapshot and reset before any network call: the receive task runs inside its yields.
    static Ventana v;
    v = ventana;
    for (uint8_t i = 0; i < ventana.nNodos; i++) {
        Nodo &n = ventana.nodos[i];
        n.muestras = n.conObjeto = 0;
        n.sumaLuz = 0;
        n.huboAlarma = n.hayInventario = n.hayRfid = false;
    }
    ventana.nAccesos = ventana.nCambios = ventana.nMovimientos = 0;
    ventana.perdidos = 0;

    if (v.perdidos) Serial.printf("[SQL] %u eventos no cupieron en la ventana\n", v.perdidos);
    // Readings and box flags are a snapshot: a lost one is replaced by the next. Events are not.
    insertReadings(v);
    updateBoxes(v);
    if (!insertAccesses(v, ahora)) requeue(ventana.accesos, ventana.nAccesos, v.accesos, v.nAccesos);
    if (!insertInventory(v, ahora)) requeue(ventana.movimientos, ventana.nMovimientos, v.movimientos, v.nMovimientos);
    if (!insertChanges(v, ahora)) requeue(ventana.cambios, ventana.nCambios, v.cambios, v.nCambios);
}

}  // namespace helperSQL
