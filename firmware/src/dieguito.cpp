#include <Arduino.h>
#include "BinarySerialization.h"

// ========================================
// TOOLNEST - NODEMCU SECUNDARIA 1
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
const int UMBRAL_OSCURIDAD = 120;

// TIEMPOS
const unsigned long RETARDO_BIP = 1000;
const unsigned long DURACION_BIP = 120;
const unsigned long ESTABILIDAD_TCRT = 40;
const unsigned long RETARDO_APAGADO_LED = 3000;
const unsigned long INTERVALO_LDR = 50;      // analogRead() en cada loop deja sin radio a ESP-NOW
const unsigned long INTERVALO_ENVIO = 500;

// ========================================
// MELODIA ORIGINAL DE TOOLNEST
// 25 notas x 400 ms = 10 segundos
// ========================================

const int NOTAS[] = {
  523, 659, 784, 659, 698,
  784, 880, 784, 659, 587,
  523, 587, 659, 784, 880,
  988, 880, 784, 698, 659,
  587, 659, 698, 587, 523
};

const unsigned int DURACIONES[] = {
  400, 400, 400, 400, 400,
  400, 400, 400, 400, 400,
  400, 400, 400, 400, 400,
  400, 400, 400, 400, 400,
  400, 400, 400, 400, 400
};

const int TOTAL_NOTAS =
  sizeof(NOTAS) / sizeof(NOTAS[0]);

// ========================================
// VARIABLES DEL TCRT5000
// ========================================

bool estadoEstable = false;
bool ultimaLectura = false;

unsigned long inicioCambio = 0;
unsigned long inicioDeteccion = 0;

bool bipRetardadoRealizado = false;

// ========================================
// VARIABLES DEL BUZZER ACTIVO
// ========================================

bool bipActivoEncendido = false;
unsigned long inicioBipActivo = 0;

// ========================================
// VARIABLES DE LA MELODIA
// ========================================

bool melodiaIniciada = false;
bool reproduciendoMelodia = false;

int notaActual = 0;
unsigned long inicioNota = 0;

unsigned long finTonoCorto = 0;   // bip corto de deteccion (tone con duracion)

// ========================================
// VARIABLES DEL LED RGB / LDR
// ========================================

bool ledBlancoEncendido = false;
bool contandoOscuridad = false;

unsigned long inicioOscuridad = 0;

int lecturaLDR = 0;
unsigned long ultimaLecturaLDR = 0;

// ENVIO AL MASTER
unsigned long ultimoReporte = 0;
EstadoNodo estado{};

// ========================================
// CONTROL DEL LED RGB
// ========================================

void colorRGB(bool rojo, bool verde, bool azul) {
  estado.ledRojo = rojo;
  estado.ledVerde = verde;
  estado.ledAzul = azul;

  digitalWrite(LED_R, rojo ? HIGH : LOW);
  digitalWrite(LED_G, verde ? HIGH : LOW);
  digitalWrite(LED_B, azul ? HIGH : LOW);
}

// ========================================
// ILUMINACION AUTOMATICA
// ========================================

void actualizarIluminacion(unsigned long ahora) {
  if (ahora - ultimaLecturaLDR >= INTERVALO_LDR) {
    ultimaLecturaLDR = ahora;
    lecturaLDR = analogRead(LDR);
  }

  // HAY LUZ
  if (lecturaLDR >= UMBRAL_OSCURIDAD) {

    contandoOscuridad = false;

    if (!ledBlancoEncendido) {
      colorRGB(true, true, true);
      ledBlancoEncendido = true;

      Serial.println("LED BLANCO ENCENDIDO");
    }
  }

  // NO HAY LUZ
  else {

    if (!contandoOscuridad) {
      contandoOscuridad = true;
      inicioOscuridad = ahora;

      Serial.println(
        "SIN LUZ: ESPERANDO 3 SEGUNDOS"
      );
    }

    if (ledBlancoEncendido &&
        ahora - inicioOscuridad >= RETARDO_APAGADO_LED) {

      colorRGB(false, false, false);
      ledBlancoEncendido = false;

      Serial.println("LED APAGADO POR OSCURIDAD");
    }
  }
}

// ========================================
// SENSOR TCRT5000
// ========================================

bool detectarObjeto() {
  int lectura = digitalRead(TCRT);

  return TCRT_ACTIVO_LOW
         ? lectura == LOW
         : lectura == HIGH;
}

// ========================================
// BUZZER ACTIVO
// ========================================

void iniciarBipFuerte(unsigned long ahora) {
  digitalWrite(BUZZER_ACTIVO, HIGH);

  bipActivoEncendido = true;
  inicioBipActivo = ahora;

  Serial.println("BIP FUERTE");
}

void actualizarBipFuerte(unsigned long ahora) {
  if (bipActivoEncendido &&
      ahora - inicioBipActivo >= DURACION_BIP) {

    digitalWrite(BUZZER_ACTIVO, LOW);
    bipActivoEncendido = false;
  }
}

// ========================================
// MELODIA DE 10 SEGUNDOS
// ========================================

void iniciarMelodia(unsigned long ahora) {
  melodiaIniciada = true;
  reproduciendoMelodia = true;

  notaActual = 0;
  inicioNota = ahora;

  tone(BUZZER_PASIVO, NOTAS[notaActual]);

  Serial.println("MELODIA INICIADA");
}

void actualizarMelodia(unsigned long ahora) {
  if (!reproduciendoMelodia) return;

  if (ahora - inicioNota >= DURACIONES[notaActual]) {

    notaActual++;

    if (notaActual >= TOTAL_NOTAS) {
      noTone(BUZZER_PASIVO);
      reproduciendoMelodia = false;

      Serial.println("MELODIA FINALIZADA");
      return;
    }

    inicioNota = ahora;

    tone(BUZZER_PASIVO, NOTAS[notaActual]);
  }
}

void detenerMelodia() {
  if (reproduciendoMelodia) {
    noTone(BUZZER_PASIVO);
    reproduciendoMelodia = false;

    Serial.println("MELODIA INTERRUMPIDA");
  }
}

// ========================================
// EVENTOS DEL TCRT5000
// ========================================

void objetoDetectado(unsigned long ahora) {
  detenerMelodia();

  melodiaIniciada = false;
  inicioDeteccion = ahora;
  bipRetardadoRealizado = false;

  // Bip inmediato
  tone(BUZZER_PASIVO, 2000, 100);
  finTonoCorto = ahora + 100;

  Serial.println("OBJETO DETECTADO");
}

void objetoRetirado(unsigned long ahora) {
  bipRetardadoRealizado = false;

  // Bip fuerte al retirar
  iniciarBipFuerte(ahora);

  // Permitir nueva melodia
  melodiaIniciada = false;

  Serial.println("OBJETO RETIRADO");
}

// ========================================
// ENVIO DEL ESTADO DE 128 BITS AL MASTER
// ========================================

void enviarEstado(unsigned long ahora) {
  estado.luz = lecturaLDR;
  estado.objeto = estadoEstable;
  estado.oscuridad = lecturaLDR < UMBRAL_OSCURIDAD;
  estado.deteccionConfirmada = bipRetardadoRealizado;   // objeto sostenido >= RETARDO_BIP
  estado.alarma = bipActivoEncendido;
  estado.buzzerPasivo = reproduciendoMelodia || (long)(finTonoCorto - ahora) > 0;

  if (!BinarySerialization::enviar(estado)) {
    Serial.println("ESP-NOW: envio fallo");
  }
}

// ========================================
// SETUP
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

  // Estado inicial del sensor
  estadoEstable = detectarObjeto();
  ultimaLectura = estadoEstable;

  inicioCambio = millis();

  if (estadoEstable) {
    inicioDeteccion = millis();
  }

  lecturaLDR = analogRead(LDR);

  estado.controladorID = CONTROLADOR_ID;
  if (!BinarySerialization::begin(CANAL_ESPNOW)) {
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

// ========================================
// LOOP PRINCIPAL
// ========================================

void loop() {
  unsigned long ahora = millis();

  // =====================================
  // 1. LEER TCRT5000
  // =====================================

  bool lectura = detectarObjeto();

  if (lectura != ultimaLectura) {
    inicioCambio = ahora;
    ultimaLectura = lectura;
  }

  // Antirrebote del sensor
  if (lectura != estadoEstable &&
      ahora - inicioCambio >= ESTABILIDAD_TCRT) {

    estadoEstable = lectura;

    if (estadoEstable) {
      objetoDetectado(ahora);
    }
    else {
      objetoRetirado(ahora);
    }
  }

  // =====================================
  // 2. BIP FUERTE DESPUES DE 1 SEGUNDO
  // =====================================

  if (estadoEstable &&
      !bipRetardadoRealizado &&
      ahora - inicioDeteccion >= RETARDO_BIP) {

    iniciarBipFuerte(ahora);
    bipRetardadoRealizado = true;
  }

  actualizarBipFuerte(ahora);

  // =====================================
  // 3. MELODIA CUANDO NO DETECTA
  // =====================================

  if (!estadoEstable &&
      !melodiaIniciada &&
      !bipActivoEncendido) {

    iniciarMelodia(ahora);
  }

  if (estadoEstable && reproduciendoMelodia) {
    detenerMelodia();
  }

  actualizarMelodia(ahora);

  // =====================================
  // 4. ILUMINACION AUTOMATICA
  // =====================================

  actualizarIluminacion(ahora);

  // =====================================
  // 5. MONITOR SERIAL + ENVIO AL MASTER
  // =====================================

  if (ahora - ultimoReporte >= INTERVALO_ENVIO) {
    ultimoReporte = ahora;

    Serial.print("TCRT: ");
    Serial.print(
      estadoEstable ? "DETECTADO" : "LIBRE"
    );

    Serial.print(" | LDR: ");
    Serial.print(lecturaLDR);

    Serial.print(" | LED: ");
    Serial.print(
      ledBlancoEncendido ? "BLANCO" : "APAGADO"
    );

    Serial.print(" | MELODIA: ");
    Serial.println(
      reproduciendoMelodia ? "SONANDO" : "APAGADA"
    );

    enviarEstado(ahora);
  }
}
