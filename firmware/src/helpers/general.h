/*
#   general: what every slave shares. ESP-NOW startup and the 0.1 s report to the master.
#
#   Copyright (C) Tecnólogico de Monterrey
#
#   Archivo: general.h
*/
#pragma once
#include <Arduino.h>
#include <Schedule.h>

#include "BinarySerialization.h"
#include "CajaProtocolo.h"

constexpr uint32_t PERIODO_ENVIO_US = 100000;   // 128-bit state to the master every 0.1 s

// ESP-NOW for the master (BinarySerialization) and for the other nodes (CajaProtocolo).
inline void initEspNow(uint8_t canal) {
    if (BinarySerialization::begin(canal) && CajaProtocolo::begin()) return;
    Serial.println("ESP-NOW fallo, reiniciando");
    delay(1000);
    ESP.restart();
}

// Sends armar()'s packet every 0.1 s. Recurrent functions also run inside yield()/delay(),
// so the master keeps hearing from a slave stuck in a blocking call (e.g. the DB query).
// shortcut: ESP8266 Arduino core has no FreeRTOS; this is the core's cooperative scheduler. Use an ESP32 for real preemptive tasks.
// enviarUno() sends this tick's packet and returns false if ESP-NOW refused it.
inline void everyTick(std::function<bool()> enviarUno) {
    schedule_recurrent_function_us([enviarUno] {
        if (!enviarUno()) Serial.println("ESP-NOW: envio fallo");
        return true;
    }, PERIODO_ENVIO_US);
}

template <class T> void reportEvery100ms(T (*armar)()) {
    everyTick([armar] { return BinarySerialization::send(armar()); });
}
