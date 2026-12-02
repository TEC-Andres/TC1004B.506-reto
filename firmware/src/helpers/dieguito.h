/*
#   dieguito helpers: pins and drivers of the sensor node (buzzers, LED RGB, TCRT5000, LDR).
#   The mode state machine lives in dieguito.cpp.
#
#   Copyright (C) Tecnólogico de Monterrey
#
#   Archivo: dieguito.h
*/
#pragma once
#include <Arduino.h>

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

const bool TCRT_ACTIVO_LOW = true;
const unsigned long ESTABILIDAD_TCRT = 300;   // el TCRT parpadea (mano, vibracion del servo): 40 ms abria y cerraba la puerta
const unsigned long INTERVALO_LDR = 50;       // analogRead() en cada loop deja sin radio a ESP-NOW
const unsigned long PAUSA_MELODIA_MS = 5000;  // silencio entre repeticiones de la melodia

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
// Suena al desbloquear la caja (tarjeta valida): 62 notas, ~31 s. hz = 0 son los silencios.
const Nota MELODIA_DESBLOQUEO[] = {
  {370, 236}, {0, 240}, {494, 240}, {0, 240}, {370, 256}, {0, 224},
  {247, 240}, {0, 240}, {370, 236}, {0, 244}, {494, 236}, {0, 244},
  {370, 256}, {0, 704}, {370, 252}, {0, 228}, {494, 236}, {0, 252},
  {370, 232}, {0, 248}, {494, 224}, {0, 256}, {622, 224}, {0, 496},
  {554, 232}, {0, 8}, {494, 228}, {0, 4}, {466, 240}, {415, 232},
  {0, 16}, {392, 224}, {0, 16}, {370, 248}, {0, 232}, {494, 232},
  {0, 240}, {370, 232}, {0, 248}, {247, 232}, {0, 248}, {370, 236},
  {0, 244}, {494, 240}, {0, 240}, {370, 256}, {0, 704}, {494, 228},
  {0, 504}, {415, 216}, {0, 20}, {370, 220}, {0, 260}, {330, 220},
  {0, 260}, {311, 228}, {0, 252}, {277, 228}, {0, 248}, {247, 248},
  {0, 712}, {440, 236}, {0, 240}, {587, 240}, {0, 240}, {440, 256},
  {0, 224}, {294, 240}, {0, 240}, {440, 236}, {0, 244}, {587, 236},
  {0, 244}, {440, 256}, {0, 704}, {440, 252}, {0, 228}, {587, 236},
  {0, 252}, {440, 232}, {0, 248}, {587, 224}, {0, 256}, {740, 224},
  {0, 496}, {659, 232}, {0, 8}, {587, 228}, {0, 4}, {554, 240},
  {494, 232}, {0, 16}, {466, 224}, {0, 16}, {440, 248}, {0, 232},
  {587, 232}, {0, 240}, {440, 232}, {0, 248}, {294, 232}, {0, 248},
  {440, 236}, {0, 244}, {587, 240}, {0, 240}, {440, 256}, {0, 704},
  {587, 228}, {0, 504}, {494, 216}, {0, 20}, {440, 220}, {0, 260},
  {392, 220}, {0, 260}, {370, 228}, {0, 732}, {330, 224}, {0, 728},
  {294, 228}
};
// En el rango donde el buzzer pasivo suena fuerte (200-300 Hz casi no se oia): ti-ti-tuuu
const Nota TONO_ERROR[] = {{2000, 150}, {0, 80}, {2000, 150}, {0, 80}, {1000, 500}};

#define TOTAL(a) (sizeof(a) / sizeof((a)[0]))

const Nota* secuencia = nullptr;
uint8_t secuenciaN = 0;
uint8_t secuenciaI = 0;
unsigned long secuenciaT = 0;
bool secuenciaBucle = false;
bool secuenciaPausa = false;
bool pasivoSonando = false;

void playTone(uint16_t hz) {
  if (hz) tone(BUZZER_PASIVO, hz);
  else noTone(BUZZER_PASIVO);
  pasivoSonando = hz != 0;
}

void startSequence(const Nota* s, uint8_t n, bool bucle, unsigned long ahora) {
  secuencia = s;
  secuenciaN = n;
  secuenciaI = 0;
  secuenciaT = ahora;
  secuenciaBucle = bucle;
  secuenciaPausa = false;
  playTone(s[0].hz);
}

void stopSequence() {
  secuencia = nullptr;
  playTone(0);
}

void updateSequence(unsigned long ahora) {
  if (!secuencia) return;

  if (secuenciaPausa) {
    if (ahora - secuenciaT >= PAUSA_MELODIA_MS) {
      startSequence(secuencia, secuenciaN, secuenciaBucle, ahora);
    }
    return;
  }

  if (ahora - secuenciaT < secuencia[secuenciaI].ms) return;

  secuenciaI++;
  secuenciaT = ahora;
  if (secuenciaI >= secuenciaN) {
    if (secuenciaBucle) {
      playTone(0);
      secuenciaPausa = true;
    } else {
      stopSequence();
    }
    return;
  }
  playTone(secuencia[secuenciaI].hz);
}

// ========================================
// SONIDOS DEL BUZZER ACTIVO (solo enciende o apaga)
// ========================================

struct Pulso {
  bool suena;
  uint16_t ms;
};

const Pulso PITIDO_OK[] = {{true, 100}, {false, 100}, {true, 100}};   // pi-pi: lectura valida
const Pulso PITIDO_NO[] = {{true, 150}, {false, 100}, {true, 150}, {false, 100}, {true, 500}};   // pi-pi-piii: lectura invalida

const Pulso* pitido = nullptr;
uint8_t pitidoN = 0;
uint8_t pitidoI = 0;
unsigned long pitidoT = 0;

void startBeep(const Pulso* p, uint8_t n, unsigned long ahora) {
  pitido = p;
  pitidoN = n;
  pitidoI = 0;
  pitidoT = ahora;
  digitalWrite(BUZZER_ACTIVO, p[0].suena ? HIGH : LOW);
}

void stopBeep() {
  pitido = nullptr;
  digitalWrite(BUZZER_ACTIVO, LOW);
}

void updateBeep(unsigned long ahora) {
  if (!pitido || ahora - pitidoT < pitido[pitidoI].ms) return;

  pitidoI++;
  pitidoT = ahora;
  if (pitidoI >= pitidoN) {
    stopBeep();
    return;
  }
  digitalWrite(BUZZER_ACTIVO, pitido[pitidoI].suena ? HIGH : LOW);
}

// ========================================
// LED RGB
// ========================================

bool ledRojo = false, ledVerde = false, ledAzul = false;   // lo que se reporta al master

void setRGB(bool rojo, bool verde, bool azul) {
  ledRojo = rojo;
  ledVerde = verde;
  ledAzul = azul;

  digitalWrite(LED_R, rojo ? HIGH : LOW);
  digitalWrite(LED_G, verde ? HIGH : LOW);
  digitalWrite(LED_B, azul ? HIGH : LOW);
}

// ========================================
// TCRT5000 (con antirrebote) Y LDR
// ========================================

bool tcrtEstable = false;        // lectura ya sin rebotes
bool tcrtUltima = false;
unsigned long tcrtCambio = 0;

bool tcrtDetects() {
  const int lectura = digitalRead(TCRT);
  return TCRT_ACTIVO_LOW ? lectura == LOW : lectura == HIGH;
}

void initTCRT(bool estable) {
  tcrtEstable = tcrtUltima = estable;
  tcrtCambio = millis();
}

void updateTCRT(unsigned long ahora) {
  const bool lectura = tcrtDetects();
  if (lectura != tcrtUltima) {
    tcrtCambio = ahora;
    tcrtUltima = lectura;
  }
  if (lectura != tcrtEstable && ahora - tcrtCambio >= ESTABILIDAD_TCRT) {
    tcrtEstable = lectura;
  }
}

int lecturaLDR = 0;
unsigned long ultimaLecturaLDR = 0;

void readLDR(unsigned long ahora) {
  if (ahora - ultimaLecturaLDR >= INTERVALO_LDR) {
    ultimaLecturaLDR = ahora;
    lecturaLDR = analogRead(LDR);
  }
}

void initPins() {
  pinMode(TCRT, INPUT);
  pinMode(BUZZER_PASIVO, OUTPUT);
  pinMode(BUZZER_ACTIVO, OUTPUT);
  pinMode(LED_R, OUTPUT);
  pinMode(LED_G, OUTPUT);
  pinMode(LED_B, OUTPUT);

  digitalWrite(BUZZER_ACTIVO, LOW);
  noTone(BUZZER_PASIVO);
  setRGB(false, false, false);
}
