#include <WiFi.h>
#include <PubSubClient.h>
#include "DHT.h"

// Credenciales WiFi simulado Wokwi
const char* ssid = "Wokwi-GUEST";
const char* password = "";

// Configuración Broker MQTT
const char* mqtt_server = "broker.hivemq.com";
const int mqtt_port = 1883;
const char* TOPIC_TELEMETRIA = "agrocherry/benjamin/telemetria";
const char* TOPIC_CONTROL    = "agrocherry/benjamin/control";

// Pines del Nodo 1 (Sensores en Cuartel de Cerezos)
#define DHTPIN 4
#define DHTTYPE DHT22
#define PIN_SUELO 34

// Pines del Nodo 2 (Actuadores en Caseta de Riego y Vivienda)
#define PIN_SIRENA 25
#define PIN_ASPERSOR 26
#define PIN_VENTILADOR 27

// Umbrales agronómicos definidos en el informe (Prunus avium)
const float UMBRAL_HELADA = 1.5;
const float UMBRAL_CALOR = 32.0;
const int UMBRAL_SUELO_SECO = 35;
const float UMBRAL_CRACKING_AIRE = 85.0;

DHT dht(DHTPIN, DHTTYPE);
WiFiClient espClient;
PubSubClient client(espClient);

bool modoManual = false;
unsigned long ultimoEnvio = 0;

void conectarWiFi() {
  Serial.print("Conectando a WiFi ");
  Serial.print(ssid);
  WiFi.begin(ssid, password);
  while (WiFi.status() != WL_CONNECTED) {
    delay(300);
    Serial.print(".");
  }
  Serial.println(" CONECTADO!");
}

void callbackMQTT(char* topic, byte* payload, unsigned int length) {
  String mensaje = "";
  for (unsigned int i = 0; i < length; i++) {
    mensaje += (char)payload[i];
  }
  mensaje.trim();

  Serial.print("[MQTT CONTROL RECIBIDO] -> ");
  Serial.println(mensaje);

  if (mensaje == "MODO_AUTO") {
    modoManual = false;
    Serial.println(">> Sistema en MODO AUTOMATICO agronómico.");
  } 
  else if (mensaje == "RIEGO_ON") {
    modoManual = true;
    digitalWrite(PIN_ASPERSOR, HIGH);
  } 
  else if (mensaje == "RIEGO_OFF") {
    modoManual = true;
    digitalWrite(PIN_ASPERSOR, LOW);
  } 
  else if (mensaje == "VENT_ON") {
    modoManual = true;
    digitalWrite(PIN_VENTILADOR, HIGH);
  } 
  else if (mensaje == "VENT_OFF") {
    modoManual = true;
    digitalWrite(PIN_VENTILADOR, LOW);
  }
  else if (mensaje == "SIRENA_OFF") {
    noTone(PIN_SIRENA);
  }
}

void reconectarMQTT() {
  while (!client.connected()) {
    Serial.print("Conectando al Broker MQTT...");
    String clientId = "ESP32-AgroCherry-" + String(random(0xffff), HEX);
    if (client.connect(clientId.c_str())) {
      Serial.println(" CONECTADO!");
      client.subscribe(TOPIC_CONTROL);
    } else {
      Serial.print(" fallo, rc=");
      Serial.print(client.state());
      Serial.println(" reintentando en 2s...");
      delay(2000);
    }
  }
}

void setup() {
  Serial.begin(115200);
  dht.begin();

  pinMode(PIN_SUELO, INPUT);
  pinMode(PIN_ASPERSOR, OUTPUT);
  pinMode(PIN_VENTILADOR, OUTPUT);
  pinMode(PIN_SIRENA, OUTPUT);

  digitalWrite(PIN_ASPERSOR, LOW);
  digitalWrite(PIN_VENTILADOR, LOW);
  noTone(PIN_SIRENA);

  Serial.println("=== SISTEMA IoT DE PROTECCION MICROCLIMATICA EN CEREZOS ===");
  conectarWiFi();
  client.setServer(mqtt_server, mqtt_port);
  client.setCallback(callbackMQTT);
}

void loop() {
  if (!client.connected()) {
    reconectarMQTT();
  }
  client.loop();

  unsigned long ahora = millis();
  if (ahora - ultimoEnvio >= 2000) {
    ultimoEnvio = ahora;

    float temp = dht.readTemperature();
    float humAire = dht.readHumidity();
    int lecturaADC = analogRead(PIN_SUELO);
    int humSuelo = map(lecturaADC, 0, 4095, 0, 100);

    if (isnan(temp) || isnan(humAire)) {
      Serial.println("Error al leer el sensor DHT22");
      return;
    }

    String estadoAlerta = "NORMAL";
    bool sirenaActiva = false;

    if (!modoManual) {
      if (temp <= UMBRAL_HELADA) {
        digitalWrite(PIN_ASPERSOR, HIGH);
        digitalWrite(PIN_VENTILADOR, HIGH);
        tone(PIN_SIRENA, 1000);
        sirenaActiva = true;
        estadoAlerta = "ALERTA_HELADA";
      } 
      else if (temp >= UMBRAL_CALOR) {
        digitalWrite(PIN_ASPERSOR, HIGH);
        digitalWrite(PIN_VENTILADOR, HIGH);
        noTone(PIN_SIRENA);
        estadoAlerta = "ESTRES_TERMICO";
      } 
      else {
        digitalWrite(PIN_VENTILADOR, LOW);
        noTone(PIN_SIRENA);

        if (humSuelo < UMBRAL_SUELO_SECO) {
          if (humAire > UMBRAL_CRACKING_AIRE) {
            digitalWrite(PIN_ASPERSOR, LOW);
            estadoAlerta = "BLOQUEO_CRACKING";
          } else {
            digitalWrite(PIN_ASPERSOR, HIGH);
            estadoAlerta = "RIEGO_ACTIVO";
          }
        } else {
          digitalWrite(PIN_ASPERSOR, LOW);
          estadoAlerta = "NORMAL";
        }
      }
    } else {
      estadoAlerta = "CONTROL_MANUAL";
    }

    bool aspersorOn = digitalRead(PIN_ASPERSOR) == HIGH;
    bool ventiladorOn = digitalRead(PIN_VENTILADOR) == HIGH;

    String payload = "{";
    payload += "\"temp\":" + String(temp, 1) + ",";
    payload += "\"humAire\":" + String(humAire, 1) + ",";
    payload += "\"humSuelo\":" + String(humSuelo) + ",";
    payload += "\"aspersor\":" + String(aspersorOn ? "true" : "false") + ",";
    payload += "\"ventilador\":" + String(ventiladorOn ? "true" : "false") + ",";
    payload += "\"sirena\":" + String(sirenaActiva ? "true" : "false") + ",";
    payload += "\"estado\":\"" + estadoAlerta + "\"";
    payload += "}";

    client.publish(TOPIC_TELEMETRIA, payload.c_str());

    Serial.println("------------------------------------------------------------");
    Serial.print("[MQTT PUB] ");
    Serial.println(payload);
  }
}