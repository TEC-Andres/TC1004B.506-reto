#include <DHT.h> // https://github.com/adafruit/DHT-sensor-library
#include <DHT_U.h>

#include <ESP8266WiFi.h>
#include <WiFiClient.h>
#include <MySQL_Connection.h> // https://github.com/ChuckBell/MySQL_Connector_Arduino
#include <MySQL_Cursor.h>

#include "secrets.h"

constexpr uint8_t DH11SIG = D5;

DHT dht(DH11SIG, DHT11);

const char* ssid = WIFI_SSID;
const char* password = WIFI_PASSWORD;

char dbUser[] = DB_USER;
char dbPassword[] = DB_PASSWORD;

WiFiClient wClient;
MySQL_Connection conn(&wClient);

bool conectarDB() {
  if (conn.connected()) return true;

  IPAddress dbIP;
  if (!WiFi.hostByName(DB_HOST, dbIP)) {
    Serial.println("No se pudo resolver " DB_HOST);
    return false;
  }
  Serial.print("Conectando a MySQL ");
  Serial.print(dbIP);
  Serial.print(":");
  Serial.println(DB_PORT);
  if (conn.connect(dbIP, DB_PORT, dbUser, dbPassword)) return true;
  conn.close(); 
  return false;
}

void setup() {
  Serial.begin(115200);
  Serial.println("***Inicializando conexión a My SQL***");

  dht.begin();

  WiFi.mode(WIFI_STA);
  WiFi.disconnect();
  delay(100);

  WiFi.begin(ssid, password);
  Serial.print("Conectando a red WiFi \"");
  Serial.print(ssid);
  Serial.print("\"");
  while (WiFi.status() != WL_CONNECTED) {
    delay(500);
    Serial.print(".");
  }
  Serial.print("\nConectado! IP: ");
  Serial.println(WiFi.localIP());
  delay(500);
}

void enviarLectura(float t, float h) {
  if (WiFi.status() != WL_CONNECTED || !conectarDB()) {
    Serial.println("Sin conexión a MySQL");
    return;
  }

  // logDate lo asigna la base de datos (NOW())
  String query = "INSERT INTO defaultdb.DH11LOG (logDate, deviceID, temperature, humidity) VALUES (NOW(), 1, "
                 + String(t) + ", " + String(h) + ")";
  Serial.print("Query: ");
  Serial.println(query);

  MySQL_Cursor cur(&conn);
  bool ok = cur.execute(query.c_str());
  Serial.println(ok ? "INSERT OK" : "INSERT falló");
  if (!ok) conn.close(); // fuerza reconexión en la siguiente lectura
}

void loop() {
  if(millis() % 10000 < 50) {
    float t = dht.readTemperature();
    float h = dht.readHumidity();

    if ((isnan(t) || isnan(h)) && millis() % 2000 < 50) {
      Serial.println("Error obteniendo los datos del sensor DHT11");
      return;
    }

    Serial.print("\nTemperatura: ");
    Serial.print(t);
    Serial.print(" ºC\tHumedad: ");
    Serial.print(h);
    Serial.println(" %");

    enviarLectura(t, h);
  }
}
