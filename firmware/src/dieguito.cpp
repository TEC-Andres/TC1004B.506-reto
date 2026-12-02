#include <Arduino.h>

#include "BinarySerialization.h"
#include "CajaProtocolo.h"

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
//     ACCESO_OK  tarjeta valida                    -> LED verde 3 s + tono de OK
//     ACCESO_NO  tarjeta invalida                  -> LED azul 3 s + tono de error
//     ABIERTA    puerta abierta con acceso valido  -> LED blanco si hay poca luz
//     INTRUSION  puerta abierta sin acceso         -> sirena azul/rojo + buzzer continuo
//     TIEMPO     abierta mas de 30 s con acceso    -> pi-pi-pi-pi
//   Las dos alarmas se apagan solo cuando el TCRT confirma que la puerta se cerro.
// ========================================

const uint8_t CONTROLADOR_ID = 1;   // primera NodeMCU
const uint8_t CANAL_ESPNOW = 1;     // debe coincidir con master

// SENSORES
const int TCRT = D5;
const int LDR = A0;

// BUZZERS
const int BUZZER_PASIVO = D6;
const int BUZZER_ACTIVO = D7;

// LED RGB - CATODO COMUN
const int LED_R = D1;
const int LED_G = D2;
const int LED_B = D0;

// CONFIGURACION
const bool TCRT_ACTIVO_LOW = true;
// El TCRT "ve" la puerta cuando esta cerrada. Si en la caja real es al reves, cambiar a false.
const bool PUERTA_CERRADA_SI_DETECTA = true;
const int UMBRAL_OSCURIDAD = 120;   // analogRead menor a esto = poca luz: prende el LED blanco
const int UMBRAL_APAGAR_LUZ = 800;  // en reposo, el blanco se apaga cuando la lectura sube de esto
                                    // (alto a proposito: el propio LED ilumina al LDR)
// true: el blanco solo se prende con la puerta abierta y acceso valido.
// false: tambien en reposo (puerta cerrada) cuando hay poca luz. Util para probar el LDR.
const bool LUZ_BLANCA_SOLO_PUERTA_ABIERTA = false;

// TIEMPOS
const unsigned long ESTABILIDAD_TCRT = 40;
const unsigned long INTERVALO_LDR = 50;       // analogRead() en cada loop deja sin radio a ESP-NOW
const unsigned long INTERVALO_ENVIO = 500;    // estado de 128 bits al master
const unsigned long FEEDBACK_MS = 3000;       // LED verde / azul tras leer una tarjeta
const unsigned long ASENTAR_LDR_MS = 150;     // tras apagar el LED, esperar antes de medir la luz
const unsigned long PAUSA_MELODIA_MS = 5000;  // silencio entre repeticiones de la melodia
const unsigned long MEDIO_CICLO_SIRENA = 250;   // el LED cambia azul/rojo cada tanto
const unsigned long SONIDO_SIRENA_MS = 150;     // de cada medio ciclo, cuanto suena (el resto descansa)
const unsigned long MEDIO_CICLO_PITIDO = 150;

// ========================================
// SONIDOS DEL BUZZER PASIVO (hz = 0 es silencio)
// ========================================

struct Nota {
  uint16_t hz;
  uint16_t ms;
};

// Melodia original de ToolNest: 25 notas x 400 ms = 10 s
const Nota MELODIA[] = {
  {523, 400}, {659, 400}, {784, 400}, {659, 400}, {698, 400},
  {784, 400}, {880, 400}, {784, 400}, {659, 400}, {587, 400},
  {523, 400}, {587, 400}, {659, 400}, {784, 400}, {880, 400},
  {988, 400}, {880, 400}, {784, 400}, {698, 400}, {659, 400},
  {587, 400}, {659, 400}, {698, 400}, {587, 400}, {523, 400}
};
const Nota TONO_OK[] = {{988, 120}, {1319, 220}};
const Nota TONO_ERROR[] = {{300, 200}, {0, 80}, {200, 350}};

#define TOTAL(a) (sizeof(a) / sizeof((a)[0]))

const Nota* secuencia = nullptr;
uint8_t secuenciaN = 0;
uint8_t secuenciaI = 0;
unsigned long secuenciaT = 0;
bool secuenciaBucle = false;
bool secuenciaPausa = false;
bool pasivoSonando = false;

void sonar(uint16_t hz) {
  if (hz) tone(BUZZER_PASIVO, hz);
  else noTone(BUZZER_PASIVO);
  pasivoSonando = hz != 0;
}

void iniciarSecuencia(const Nota* s, uint8_t n, bool bucle, unsigned long ahora) {
  secuencia = s;
  secuenciaN = n;
  secuenciaI = 0;
  secuenciaT = ahora;
  secuenciaBucle = bucle;
  secuenciaPausa = false;
  sonar(s[0].hz);
}

void detenerSecuencia() {
  secuencia = nullptr;
  sonar(0);
}

void actualizarSecuencia(unsigned long ahora) {
  if (!secuencia) return;

  if (secuenciaPausa) {
    if (ahora - secuenciaT >= PAUSA_MELODIA_MS) {
      iniciarSecuencia(secuencia, secuenciaN, secuenciaBucle, ahora);
    }
    return;
  }

  if (ahora - secuenciaT < secuencia[secuenciaI].ms) return;

  secuenciaI++;
  secuenciaT = ahora;
  if (secuenciaI >= secuenciaN) {
    if (secuenciaBucle) {
      sonar(0);
      secuenciaPausa = true;
    } else {
      detenerSecuencia();
    }
    return;
  }
  sonar(secuencia[secuenciaI].hz);
}

// ========================================
// SONIDOS DEL BUZZER ACTIVO (solo enciende o apaga)
// ========================================

struct Pulso {
  bool suena;
  uint16_t ms;
};

const Pulso PITIDO_OK[] = {{true, 100}, {false, 100}, {true, 100}};   // pi-pi: lectura valida
const Pulso PITIDO_NO[] = {{true, 700}};                              // piiiii: lectura invalida

const Pulso* pitido = nullptr;
uint8_t pitidoN = 0;
uint8_t pitidoI = 0;
unsigned long pitidoT = 0;

void iniciarPitido(const Pulso* p, uint8_t n, unsigned long ahora) {
  pitido = p;
  pitidoN = n;
  pitidoI = 0;
  pitidoT = ahora;
  digitalWrite(BUZZER_ACTIVO, p[0].suena ? HIGH : LOW);
}

void detenerPitido() {
  pitido = nullptr;
  digitalWrite(BUZZER_ACTIVO, LOW);
}

void actualizarPitido(unsigned long ahora) {
  if (!pitido || ahora - pitidoT < pitido[pitidoI].ms) return;

  pitidoI++;
  pitidoT = ahora;
  if (pitidoI >= pitidoN) {
    detenerPitido();
    return;
  }
  digitalWrite(BUZZER_ACTIVO, pitido[pitidoI].suena ? HIGH : LOW);
}

// ========================================
// LED RGB
// ========================================

EstadoNodo estado{};

void colorRGB(bool rojo, bool verde, bool azul) {
  estado.ledRojo = rojo;
  estado.ledVerde = verde;
  estado.ledAzul = azul;

  digitalWrite(LED_R, rojo ? HIGH : LOW);
  digitalWrite(LED_G, verde ? HIGH : LOW);
  digitalWrite(LED_B, azul ? HIGH : LOW);
}

// ========================================
// PUERTA (TCRT5000)
// ========================================

bool detectaTCRT() {
  const int lectura = digitalRead(TCRT);
  return TCRT_ACTIVO_LOW ? lectura == LOW : lectura == HIGH;
}

bool tcrtEstable = false;        // lectura ya sin rebotes
bool tcrtUltima = false;
unsigned long tcrtCambio = 0;

bool puertaAbierta = false;
unsigned long aperturaDesde = 0;
Alarma alarma = ALARMA_NINGUNA;  // se queda hasta que la puerta se cierre

// Acceso que manda el nodo RFID
bool sesion = false;             // hubo tarjeta valida y la puerta aun no se cierra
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
int lecturaLDR = 0;
unsigned long ultimaLecturaLDR = 0;

const char* nombreModo(Modo m) {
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

Modo calcularModo(unsigned long ahora) {
  if (alarma == ALARMA_INTRUSION) return M_INTRUSION;
  if (alarma == ALARMA_TIEMPO) return M_TIEMPO;
  if (feedbackNoHasta > ahora) return M_ACCESO_NO;
  if (feedbackOkHasta > ahora) return M_ACCESO_OK;
  return puertaAbierta ? M_ABIERTA : M_REPOSO;
}

void entrarModo(Modo nuevo, unsigned long ahora) {
  modo = nuevo;
  modoDesde = ahora;
  Serial.printf("MODO: %s\n", nombreModo(nuevo));

  detenerPitido();
  detenerSecuencia();
  luzEncendida = false;
  luzCambio = ahora;
  faseAnterior = -1;

  switch (nuevo) {
    case M_REPOSO:
      colorRGB(false, false, false);
      iniciarSecuencia(MELODIA, TOTAL(MELODIA), true, ahora);
      break;
    case M_ACCESO_OK:
      colorRGB(false, true, false);
      iniciarSecuencia(TONO_OK, TOTAL(TONO_OK), false, ahora);
      iniciarPitido(PITIDO_OK, TOTAL(PITIDO_OK), ahora);
      break;
    case M_ACCESO_NO:
      colorRGB(false, false, true);
      iniciarSecuencia(TONO_ERROR, TOTAL(TONO_ERROR), false, ahora);
      iniciarPitido(PITIDO_NO, TOTAL(PITIDO_NO), ahora);
      break;
    case M_ABIERTA:
      colorRGB(false, false, false);
      break;
    default:   // las alarmas se animan en actualizarAlarma()
      break;
  }
}

// Poca luz con la puerta abierta: LED blanco hasta que se cierre.
// Con la puerta abierta el blanco se queda hasta que se cierre. En reposo tambien se apaga
// si la luz sube (lectura mayor a UMBRAL_APAGAR_LUZ).
void actualizarLuz(unsigned long ahora) {
  if (ahora - luzCambio < ASENTAR_LDR_MS) return;   // dejar que el LDR se asiente tras cada cambio

  if (!luzEncendida && lecturaLDR < UMBRAL_OSCURIDAD) {
    colorRGB(true, true, true);
    luzEncendida = true;
    luzCambio = ahora;
    Serial.printf("LED BLANCO encendido (LDR %d < %d)\n", lecturaLDR, UMBRAL_OSCURIDAD);
  } else if (luzEncendida && modo == M_REPOSO && lecturaLDR > UMBRAL_APAGAR_LUZ) {
    colorRGB(false, false, false);
    luzEncendida = false;
    luzCambio = ahora;
    Serial.printf("LED BLANCO apagado (LDR %d > %d)\n", lecturaLDR, UMBRAL_APAGAR_LUZ);
  }
}

void actualizarAlarma(unsigned long ahora) {
  const unsigned long medio = modo == M_INTRUSION ? MEDIO_CICLO_SIRENA : MEDIO_CICLO_PITIDO;
  const int8_t fase = ((ahora - modoDesde) / medio) % 2;

  if (modo == M_INTRUSION) {
    // gui-gui-gui: en cada medio ciclo suena SONIDO_SIRENA_MS y descansa el resto.
    const bool suena = (ahora - modoDesde) % medio < SONIDO_SIRENA_MS;
    digitalWrite(BUZZER_ACTIVO, suena ? HIGH : LOW);
    if (fase != faseAnterior) colorRGB(fase == 0, false, fase == 1);   // rojo / azul
    if (!suena) {
      if (pasivoSonando) sonar(0);
    } else if (fase != faseAnterior || !pasivoSonando) {
      sonar(fase == 0 ? 900 : 1400);
    }
  } else {   // M_TIEMPO: pi-pi-pi-pi
    digitalWrite(BUZZER_ACTIVO, fase == 0 ? HIGH : LOW);
    if (fase != faseAnterior) colorRGB(fase == 0, false, false);
  }
  faseAnterior = fase;
}

// ========================================
// EVENTOS
// ========================================

uint8_t cajaSeq = 0;
unsigned long ultimoCaja = 0;

void anunciarCaja(unsigned long ahora) {
  CajaProtocolo::enviar(caja(++cajaSeq, puertaAbierta, alarma));
  ultimoCaja = ahora;
}

void leerAcceso(unsigned long ahora) {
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
    }
  }
}

void actualizarPuerta(unsigned long ahora) {
  const bool lectura = detectaTCRT();
  if (lectura != tcrtUltima) {
    tcrtCambio = ahora;
    tcrtUltima = lectura;
  }
  if (lectura != tcrtEstable && ahora - tcrtCambio >= ESTABILIDAD_TCRT) {
    tcrtEstable = lectura;
  }

  const bool abiertaAhora = PUERTA_CERRADA_SI_DETECTA ? !tcrtEstable : tcrtEstable;

  if (abiertaAhora != puertaAbierta) {
    puertaAbierta = abiertaAhora;
    if (puertaAbierta) {
      aperturaDesde = ahora;
      alarma = sesion ? ALARMA_NINGUNA : ALARMA_INTRUSION;
      Serial.println(sesion ? "PUERTA ABIERTA (con acceso)" : "PUERTA ABIERTA SIN ACCESO");
    } else {
      alarma = ALARMA_NINGUNA;
      sesion = false;
      feedbackOkHasta = feedbackNoHasta = 0;
      Serial.println("PUERTA CERRADA");
    }
    anunciarCaja(ahora);
  }

  if (puertaAbierta && alarma == ALARMA_NINGUNA && ahora - aperturaDesde >= TIEMPO_GRACIA_MS) {
    alarma = ALARMA_TIEMPO;
    Serial.println("PUERTA ABIERTA MAS DE 30 s");
    anunciarCaja(ahora);
  }

  // Tarjeta valida pero nadie abrio la puerta: la sesion caduca.
  if (sesion && !puertaAbierta && ahora - sesionDesde >= VENTANA_APERTURA_MS) {
    sesion = false;
  }
}

void leerLDR(unsigned long ahora) {
  if (ahora - ultimaLecturaLDR >= INTERVALO_LDR) {
    ultimaLecturaLDR = ahora;
    lecturaLDR = analogRead(LDR);
  }
}

// ========================================
// ENVIO DEL ESTADO DE 128 BITS AL MASTER
// ========================================

unsigned long ultimoReporte = 0;

void enviarEstado() {
  estado.luz = lecturaLDR;
  estado.objeto = tcrtEstable;                         // el TCRT esta detectando
  estado.oscuridad = lecturaLDR < UMBRAL_OSCURIDAD;
  estado.deteccionConfirmada = puertaAbierta;          // puerta abierta
  estado.alarma = alarma != ALARMA_NINGUNA;
  estado.buzzerPasivo = pasivoSonando;

  if (!BinarySerialization::enviar(estado)) {
    Serial.println("ESP-NOW: envio fallo");
  }
}

// ========================================
// SETUP / LOOP
// ========================================

void setup() {
  Serial.begin(115200);

  pinMode(TCRT, INPUT);
  pinMode(BUZZER_PASIVO, OUTPUT);
  pinMode(BUZZER_ACTIVO, OUTPUT);
  pinMode(LED_R, OUTPUT);
  pinMode(LED_G, OUTPUT);
  pinMode(LED_B, OUTPUT);

  digitalWrite(BUZZER_ACTIVO, LOW);
  noTone(BUZZER_PASIVO);
  colorRGB(false, false, false);

  // Se arranca suponiendo la puerta cerrada: si el TCRT dice otra cosa, se nota como un cambio.
  tcrtEstable = tcrtUltima = PUERTA_CERRADA_SI_DETECTA;
  tcrtCambio = millis();

  lecturaLDR = analogRead(LDR);

  estado.controladorID = CONTROLADOR_ID;
  if (!BinarySerialization::begin(CANAL_ESPNOW) || !CajaProtocolo::begin()) {
    Serial.println("ESP-NOW fallo, reiniciando");
    delay(1000);
    ESP.restart();
  }

  Serial.println();
  Serial.println("========================");
  Serial.println("        TOOLNEST");
  Serial.println("  SISTEMA INICIADO");
  Serial.println("========================");
}

void loop() {
  const unsigned long ahora = millis();

  leerLDR(ahora);
  leerAcceso(ahora);
  actualizarPuerta(ahora);

  const Modo nuevo = calcularModo(ahora);
  if (nuevo != modo) entrarModo(nuevo, ahora);

  actualizarSecuencia(ahora);
  actualizarPitido(ahora);
  if (modo == M_ABIERTA || (modo == M_REPOSO && !LUZ_BLANCA_SOLO_PUERTA_ABIERTA)) actualizarLuz(ahora);
  if (modo == M_INTRUSION || modo == M_TIEMPO) actualizarAlarma(ahora);

  // El estado de la caja se repite: asi un paquete perdido no deja al servo desinformado.
  if (ahora - ultimoCaja >= REENVIO_MS) anunciarCaja(ahora);

  if (ahora - ultimoReporte >= INTERVALO_ENVIO) {
    ultimoReporte = ahora;
    Serial.printf("PUERTA: %s | LDR: %d | MODO: %s\n",
                  puertaAbierta ? "ABIERTA" : "CERRADA", lecturaLDR, nombreModo(modo));
    enviarEstado();
  }
}
