#include "BinarySerialization.h"
#include <ESP8266WiFi.h>
#include <espnow.h>

namespace BinarySerialization {

// Broadcast so the sender doesn't need the master's MAC.
static uint8_t BROADCAST[] = {0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF};

bool begin(uint8_t channel) {
    WiFi.persistent(false);
    WiFi.mode(WIFI_STA);
    WiFi.disconnect();
    wifi_set_channel(channel);
    if (esp_now_init() != 0) return false;
    esp_now_set_self_role(ESP_NOW_ROLE_CONTROLLER);
    return esp_now_add_peer(BROADCAST, ESP_NOW_ROLE_SLAVE, channel, nullptr, 0) == 0;
}

bool enviar(const EstadoNodo &e) {
    uint8_t bytes[TAM];
    serializar(e, bytes);
    return esp_now_send(BROADCAST, bytes, sizeof bytes) == 0;
}

}  // namespace BinarySerialization
