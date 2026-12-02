#include <Arduino.h>

#include "helpers/general.h"
#include "helpers/dieguito.h"

using namespace CajaProtocolo;

// ========================================
// TOOLNEST - NODO DE SENSORES
//   TCRT5000 (puerta), fotoresistencia, buzzer pasivo, buzzer activo y LED RGB.
//
//   Es quien sabe si la puerta esta abierta y si hay alarma. Lo anuncia a los demas
//   nodos (CajaProtocolo) y escucha al nodo RFID para saber si hubo un acceso valido.
//
//   Modos:
//     REPOSO     puerta cerrada, sin actividad     -> LED apagado, melodia en bucle
//     ACCESO_OK  tarjeta valida                    -> LED verde 3 s + melodia de desbloqueo
//                (la melodia sigue mientras la caja este desbloqueada: hasta cerrar la
//                 puerta, una alarma, o que caduque la ventana de apertura)
//     ACCESO_NO  tarjeta invalida                  -> LED azul 3 s + tono de error
//     ABIERTA    puerta abierta con acceso valido  -> LED blanco si hay poca luz
//     INTRUSION  puerta abierta sin acceso         -> sirena azul/rojo + buzzer continuo
//     TIEMPO     abierta mas de 30 s con acceso    -> pi-pi-pi-pi
//   Las dos alarmas se apagan solo cuando el TCRT confirma que la puerta se cerro.
// ========================================

const uint8_t CONTROLADOR_ID = 1;   // primera NodeMCU
const uint8_t CANAL_ESPNOW = 1;     // debe coincidir con master

// El TCRT "ve" la puerta cuando esta cerrada. Si en la caja real es al reves, cambiar a false.
const bool PUERTA_CERRADA_SI_DETECTA = true;
const int UMBRAL_OSCURIDAD = 120;   // analogRead menor a esto = poca luz: prende el LED blanco
const int UMBRAL_APAGAR_LUZ = 800;  // en reposo, el blanco se apaga cuando la lectura sube de esto
                                    // (alto a proposito: el propio LED ilumina al LDR)
// true: el blanco solo se prende con la puerta abierta y acceso valido.
// false: tambien en reposo (puerta cerrada) cuando hay poca luz. Util para probar el LDR.
const bool LUZ_BLANCA_SOLO_PUERTA_ABIERTA = false;

// TIEMPOS
const unsigned long INTERVALO_REPORTE = 500;  // linea de estado por el serial
const unsigned long FEEDBACK_MS = 3000;       // LED verde / azul tras leer una tarjeta
const unsigned long ASENTAR_LDR_MS = 150;     // tras apagar el LED, esperar antes de medir la luz
const unsigned long MEDIO_CICLO_SIRENA = 250;   // el LED cambia azul/rojo cada tanto
const unsigned long SONIDO_SIRENA_MS = 150;     // de cada medio ciclo, cuanto suena (el resto descansa)
const unsigned long MEDIO_CICLO_PITIDO = 150;

bool puertaAbierta = false;
unsigned long aperturaDesde = 0;
bool intrusionPendiente = false;   // abierta sin acceso: aun puede llegar la tarjeta (paquete tarde)
// Tolerancia: la tarjeta puede llegar un poco despues de abrir la puerta.
const unsigned long INTRUSION_TOLERANCIA_MS = 1500;
Alarma alarma = ALARMA_NINGUNA;  // se queda hasta que la puerta se cierre

// Acceso que manda el nodo RFID
// Igual que el servo de jared: de una tarjeta valida a otra (ACCESO_CERRADO) o VENTANA_APERTURA_MS.
// Cerrar la puerta no la termina (el TCRT parpadea y la reapertura sonaba como intrusion).
bool sesion = false;
unsigned long sesionDesde = 0;
unsigned long feedbackOkHasta = 0;
unsigned long feedbackNoHasta = 0;
bool seqVisto = false;
uint8_t ultimoSeq = 0;

// ========================================
// MODOS
// ========================================

enum Modo : uint8_t { M_REPOSO, M_ACCESO_OK, M_ACCESO_NO, M_ABIERTA, M_INTRUSION, M_TIEMPO, M_NINGUNO = 255 };

Modo modo = M_NINGUNO;
unsigned long modoDesde = 0;
bool luzEncendida = false;       // blanco: una vez encendido se queda hasta cerrar
int8_t faseAnterior = -1;        // fase de la sirena / pitido ya pintada
unsigned long luzCambio = 0;     // ultima vez que el LED blanco cambio (para dejar asentar el LDR)

const char* modeName(Modo m) {
  switch (m) {
    case M_REPOSO: return "REPOSO";
    case M_ACCESO_OK: return "ACCESO OK";
    case M_ACCESO_NO: return "ACCESO DENEGADO";
    case M_ABIERTA: return "ABIERTA";
    case M_INTRUSION: return "INTRUSION";
    case M_TIEMPO: return "TIEMPO EXCEDIDO";
    default: return "?";
  }
}

Modo computeMode(unsigned long ahora) {
  if (alarma == ALARMA_INTRUSION) return M_INTRUSION;
  if (alarma == ALARMA_TIEMPO) return M_TIEMPO;
  if (feedbackNoHasta > ahora) return M_ACCESO_NO;
  if (feedbackOkHasta > ahora) return M_ACCESO_OK;
  return puertaAbierta ? M_ABIERTA : M_REPOSO;
}

void enterMode(Modo nuevo, unsigned long ahora) {
  modo = nuevo;
  modoDesde = ahora;
  Serial.printf("MODO: %s\n", modeName(nuevo));

  stopBeep();
  // Caja aun desbloqueada: la melodia de desbloqueo no se corta al pasar a ABIERTA / REPOSO.
  const bool sigueMelodia = secuencia == MELODIA_DESBLOQUEO && sesion && (nuevo == M_ABIERTA || nuevo == M_REPOSO);
  if (!sigueMelodia) stopSequence();
  luzEncendida = false;
  luzCambio = ahora;
  faseAnterior = -1;

  switch (nuevo) {
    case M_REPOSO:
      setRGB(false, false, false);
      if (!sigueMelodia) startSequence(MELODIA, TOTAL(MELODIA), true, ahora);
      break;
    case M_ACCESO_OK:
      setRGB(false, true, false);
      startSequence(MELODIA_DESBLOQUEO, TOTAL(MELODIA_DESBLOQUEO), false, ahora);
      startBeep(PITIDO_OK, TOTAL(PITIDO_OK), ahora);
      break;
    case M_ACCESO_NO:
      setRGB(false, false, true);
      startSequence(TONO_ERROR, TOTAL(TONO_ERROR), false, ahora);
      startBeep(PITIDO_NO, TOTAL(PITIDO_NO), ahora);
      break;
    case M_ABIERTA:
      setRGB(false, false, false);
      break;
    default:   // las alarmas se animan en updateAlarm()
      break;
  }
}

// Poca luz con la puerta abierta: LED blanco hasta que se cierre.
// Con la puerta abierta el blanco se queda hasta que se cierre. En reposo tambien se apaga
// si la luz sube (lectura mayor a UMBRAL_APAGAR_LUZ).
void updateLight(unsigned long ahora) {
  if (ahora - luzCambio < ASENTAR_LDR_MS) return;   // dejar que el LDR se asiente tras cada cambio

  if (!luzEncendida && lecturaLDR < UMBRAL_OSCURIDAD) {
    setRGB(true, true, true);
    luzEncendida = true;
    luzCambio = ahora;
    Serial.printf("LED BLANCO encendido (LDR %d < %d)\n", lecturaLDR, UMBRAL_OSCURIDAD);
  } else if (luzEncendida && modo == M_REPOSO && lecturaLDR > UMBRAL_APAGAR_LUZ) {
    setRGB(false, false, false);
    luzEncendida = false;
    luzCambio = ahora;
    Serial.printf("LED BLANCO apagado (LDR %d > %d)\n", lecturaLDR, UMBRAL_APAGAR_LUZ);
  }
}

void updateAlarm(unsigned long ahora) {
  const unsigned long medio = modo == M_INTRUSION ? MEDIO_CICLO_SIRENA : MEDIO_CICLO_PITIDO;
  const int8_t fase = ((ahora - modoDesde) / medio) % 2;

  if (modo == M_INTRUSION) {
    // gui-gui-gui: en cada medio ciclo suena SONIDO_SIRENA_MS y descansa el resto.
    const bool suena = (ahora - modoDesde) % medio < SONIDO_SIRENA_MS;
    digitalWrite(BUZZER_ACTIVO, suena ? HIGH : LOW);
    if (fase != faseAnterior) setRGB(fase == 0, false, fase == 1);   // rojo / azul
    if (!suena) {
      if (pasivoSonando) playTone(0);
    } else if (fase != faseAnterior || !pasivoSonando) {
      playTone(fase == 0 ? 900 : 1400);
    }
  } else {   // M_TIEMPO: pi-pi-pi-pi
    digitalWrite(BUZZER_ACTIVO, fase == 0 ? HIGH : LOW);
    if (fase != faseAnterior) setRGB(fase == 0, false, false);
  }
  faseAnterior = fase;
}

// ========================================
// EVENTOS
// ========================================

uint8_t cajaSeq = 0;
unsigned long ultimoCaja = 0;

void announceBox(unsigned long ahora) {
  CajaProtocolo::enviar(caja(++cajaSeq, puertaAbierta, alarma));
  ultimoCaja = ahora;
}

void readAccess(unsigned long ahora) {
  Mensaje m;
  while (CajaProtocolo::recibir(m)) {
    if (m.tipo != TIPO_ACCESO) continue;
    if (seqVisto && m.seq == ultimoSeq) continue;   // repeticion del mismo acceso
    seqVisto = true;
    ultimoSeq = m.seq;

    if (m.valor == ACCESO_VALIDO) {
      sesion = true;
      sesionDesde = ahora;
      feedbackOkHasta = ahora + FEEDBACK_MS;
      Serial.printf("ACCESO VALIDO: %s\n", m.nombre);
    } else if (m.valor == ACCESO_DENEGADO) {
      feedbackNoHasta = ahora + FEEDBACK_MS;
      Serial.println("ACCESO DENEGADO");
    } else if (m.valor == ACCESO_CERRADO) {
      sesion = false;                                // bloqueada con tarjeta: abrirla ahora es intrusion
      feedbackOkHasta = 0;
      Serial.printf("CAJA BLOQUEADA: %s\n", m.nombre);
      if (modo == M_REPOSO) enterMode(M_REPOSO, ahora);   // corta la melodia de desbloqueo
    }
  }
}

void updateDoor(unsigned long ahora) {
  updateTCRT(ahora);
  const bool abiertaAhora = PUERTA_CERRADA_SI_DETECTA ? !tcrtEstable : tcrtEstable;

  if (abiertaAhora != puertaAbierta) {
    puertaAbierta = abiertaAhora;
    if (puertaAbierta) {
      aperturaDesde = ahora;
      intrusionPendiente = !sesion;
      Serial.println(sesion ? "PUERTA ABIERTA (con acceso)" : "PUERTA ABIERTA SIN ACCESO (esperando tarjeta)");
    } else {
      alarma = ALARMA_NINGUNA;
      intrusionPendiente = false;
      feedbackOkHasta = feedbackNoHasta = 0;
      Serial.println("PUERTA CERRADA");
    }
    announceBox(ahora);
  }

  if (intrusionPendiente && sesion) {          // la tarjeta llego tarde: no es intrusion
    intrusionPendiente = false;
    Serial.println("Acceso recibido con la puerta abierta: sin alarma");
  } else if (intrusionPendiente && ahora - aperturaDesde >= INTRUSION_TOLERANCIA_MS) {
    intrusionPendiente = false;
    alarma = ALARMA_INTRUSION;
    Serial.println("INTRUSION: abierta sin acceso");
    announceBox(ahora);
  }

  if (puertaAbierta && !intrusionPendiente && alarma == ALARMA_NINGUNA && ahora - aperturaDesde >= TIEMPO_GRACIA_MS) {
    alarma = ALARMA_TIEMPO;
    Serial.printf("PUERTA ABIERTA MAS DE %lu s\n", (unsigned long)(TIEMPO_GRACIA_MS / 1000));
    announceBox(ahora);
  }

  // Sin otra tarjeta, la sesion caduca con el servo (VENTANA_APERTURA_MS).
  if (sesion && !puertaAbierta && ahora - sesionDesde >= VENTANA_APERTURA_MS) {
    sesion = false;
    if (modo == M_REPOSO) enterMode(M_REPOSO, ahora);   // caja bloqueada otra vez: corta la melodia de desbloqueo
  }
}

// ========================================
// ESTADO DE 128 BITS AL MASTER (cada 0.1 s, ver general.h)
// ========================================

BinarySerialization::Sensores buildState() {
  BinarySerialization::Sensores e{};
  e.controladorID = CONTROLADOR_ID;
  e.luz = lecturaLDR;
  e.objeto = tcrtEstable;                         // el TCRT esta detectando
  e.oscuridad = lecturaLDR < UMBRAL_OSCURIDAD;
  e.deteccionConfirmada = puertaAbierta;          // puerta abierta
  e.alarma = alarma != ALARMA_NINGUNA;
  e.buzzerPasivo = pasivoSonando;
  e.ledRojo = ledRojo;
  e.ledVerde = ledVerde;
  e.ledAzul = ledAzul;
  return e;
}

// ========================================
// SETUP / LOOP
// ========================================

// ---------------- Luz extra en D4 ----------------
// Independiente de modos y alarmas. Oscuro (LDR <= UMBRAL_OSCURIDAD) -> D4 HIGH.
// Con D4 HIGH y la puerta abierta el LDR se ignora: la propia luz lo engañaria y la apagaria.
// Con la puerta cerrada se apaga cuando la lectura pasa de UMBRAL_APAGAR_LUZ (histeresis).
const uint8_t LUZ_EXTRA = D4;   // GPIO2: debe estar en alto al arrancar, no lo jales a GND
bool luzExtra = false;

void updateExtraLight() {
  if (luzExtra && puertaAbierta) return;
  const bool prender = luzExtra ? lecturaLDR <= UMBRAL_APAGAR_LUZ : lecturaLDR <= UMBRAL_OSCURIDAD;
  if (prender == luzExtra) return;
  luzExtra = prender;
  digitalWrite(LUZ_EXTRA, luzExtra ? HIGH : LOW);
  Serial.printf("D4 %s (LDR %d)\n", luzExtra ? "HIGH" : "LOW", lecturaLDR);
}

void setup() {
  Serial.begin(115200);

  initPins();
  pinMode(LUZ_EXTRA, OUTPUT);
  digitalWrite(LUZ_EXTRA, LOW);

  // Se arranca suponiendo la puerta cerrada: si el TCRT dice otra cosa, se nota como un cambio.
  initTCRT(PUERTA_CERRADA_SI_DETECTA);

  lecturaLDR = analogRead(LDR);

  initEspNow(CANAL_ESPNOW);
  reportEvery100ms(buildState);

  Serial.println();
  Serial.println("========================");
  Serial.println("        TOOLNEST");
  Serial.println("  SISTEMA INICIADO");
  Serial.println("========================");
}

void loop() {
  const unsigned long ahora = millis();

  readLDR(ahora);
  readAccess(ahora);
  updateDoor(ahora);

  const Modo nuevo = computeMode(ahora);
  if (nuevo != modo) enterMode(nuevo, ahora);

  updateSequence(ahora);
  updateBeep(ahora);
  if (modo == M_ABIERTA || (modo == M_REPOSO && !LUZ_BLANCA_SOLO_PUERTA_ABIERTA)) updateLight(ahora);
  if (modo == M_INTRUSION || modo == M_TIEMPO) updateAlarm(ahora);
  updateExtraLight();

  // El estado de la caja se repite: asi un paquete perdido no deja al servo desinformado.
  if (ahora - ultimoCaja >= REENVIO_MS) announceBox(ahora);

  static unsigned long ultimoReporte = 0;
  if (ahora - ultimoReporte >= INTERVALO_REPORTE) {
    ultimoReporte = ahora;
    Serial.printf("PUERTA: %s | LDR: %d | MODO: %s\n",
                  puertaAbierta ? "ABIERTA" : "CERRADA", lecturaLDR, modeName(modo));
  }
}
