#pragma once
#include <Arduino.h>
#include <WiFi.h>
#include <PubSubClient.h>
#include <ArduinoJson.h>
struct VictronState {
  bool connected = false;
  float soc = 0.0f;
  float voltage = 0.0f;
  float current = 0.0f;
  float battPower = 0.0f;
  int battState = 0;
  float pvPower = 0.0f;
  float acLoads = 0.0f;
  float gridPower = 0.0f;
};
WiFiClient victronWifiClient;
PubSubClient victronMqtt(victronWifiClient);
VictronState victronData;
unsigned long lastVictronKeepalive = 0;
unsigned long lastVictronReconnect = 0;
void victronCallback(char* topic, byte* payload, unsigned int length) {
  String t = String(topic);
  JsonDocument doc;
  if (deserializeJson(doc, payload, length)) return;
  if (t.endsWith("/system/0/Batteries")) {
    JsonObject b = doc["value"][0];
    if (!b.isNull()) {
      victronData.soc = b["soc"] | 0.0f;
      victronData.voltage = b["voltage"] | 0.0f;
      victronData.current = b["current"] | 0.0f;
      victronData.battPower = b["power"] | 0.0f;
      victronData.battState = b["state"] | 0;
    }
  } else if (t.endsWith("/Ac/Consumption/L1/Power")) {
    victronData.acLoads = doc["value"] | 0.0f;
  } else if (t.endsWith("/Dc/Pv/Power")) {
    victronData.pvPower = doc["value"] | 0.0f;
  } else if (t.endsWith("/Ac/Grid/L1/Power")) {
    victronData.gridPower = doc["value"] | 0.0f;
  }
}
void victronInit(IPAddress ip) {
  victronMqtt.setServer(ip, 1883);
  victronMqtt.setBufferSize(1024);
  victronMqtt.setCallback(victronCallback);
}
void victronLoop() {
  unsigned long now = millis();
  if (!victronMqtt.connected()) {
    victronData.connected = false;
    if (now - lastVictronReconnect > 5000) {
      lastVictronReconnect = now;
      if (victronMqtt.connect("esp32-cyd-dash")) {
        victronData.connected = true;
        victronMqtt.subscribe("N/YOUR_PORTAL_ID/system/0/Batteries");
        victronMqtt.subscribe("N/YOUR_PORTAL_ID/system/0/Ac/Consumption/L1/Power");
        victronMqtt.subscribe("N/YOUR_PORTAL_ID/system/0/Dc/Pv/Power");
        victronMqtt.subscribe("N/YOUR_PORTAL_ID/system/0/Ac/Grid/L1/Power");
        victronMqtt.publish("R/YOUR_PORTAL_ID/keepalive", "");
        lastVictronKeepalive = now;
      }
    }
    return;
  }
  victronMqtt.loop();
  if (now - lastVictronKeepalive >= 30000UL) {
    lastVictronKeepalive = now;
    victronMqtt.publish("R/YOUR_PORTAL_ID/keepalive", "");
  }
}
