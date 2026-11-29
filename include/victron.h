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
  int sysState = 0;
  float pvPower = 0.0f;
  float pvW0 = 0.0f, pvW1 = 0.0f, pvW2 = 0.0f;
  float pvV0 = 0.0f, pvV1 = 0.0f, pvV2 = 0.0f;
  float pvYield0 = 0.0f, pvYield1 = 0.0f, pvYield2 = 0.0f;
  float acLoads = 0.0f;
  float acOutV = 0.0f;
  float acOutF = 0.0f;
  bool shoreConnected = false;
  float shorePower = 0.0f;
};
WiFiClient victronWifiClient;
PubSubClient victronMqtt(victronWifiClient);
VictronState victronData;
unsigned long lastVictronKeepalive = 0;
unsigned long lastVictronReconnect = 0;
const char* victronSysStateText(int s) {
  switch (s) {
    case 0: return "Off"; case 1: return "Low Power"; case 2: return "Fault";
    case 3: return "Bulk Charge"; case 4: return "Absorption"; case 5: return "Float";
    case 6: return "Storage"; case 7: return "Equalize"; case 8: return "Passthru";
    case 9: return "Inverting"; case 10: return "Assisting"; case 252: return "Ext Control";
    default: return "Active";
  }
}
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
  } else if (t.endsWith("/SystemState/State")) { victronData.sysState = doc["value"] | 0;
  } else if (t.endsWith("/Ac/Consumption/L1/Power")) { victronData.acLoads = doc["value"] | 0.0f;
  } else if (t.endsWith("/Dc/Pv/Power")) { victronData.pvPower = doc["value"] | 0.0f;
  } else if (t.endsWith("/solarcharger/0/Yield/Power")) { victronData.pvW0 = doc["value"] | 0.0f;
  } else if (t.endsWith("/solarcharger/1/Yield/Power")) { victronData.pvW1 = doc["value"] | 0.0f;
  } else if (t.endsWith("/solarcharger/2/Yield/Power")) { victronData.pvW2 = doc["value"] | 0.0f;
  } else if (t.endsWith("/solarcharger/0/Pv/V")) { victronData.pvV0 = doc["value"] | 0.0f;
  } else if (t.endsWith("/solarcharger/1/Pv/V")) { victronData.pvV1 = doc["value"] | 0.0f;
  } else if (t.endsWith("/solarcharger/2/Pv/V")) { victronData.pvV2 = doc["value"] | 0.0f;
  } else if (t.endsWith("/solarcharger/0/History/Daily/0/Yield")) { victronData.pvYield0 = doc["value"] | 0.0f;
  } else if (t.endsWith("/solarcharger/1/History/Daily/0/Yield")) { victronData.pvYield1 = doc["value"] | 0.0f;
  } else if (t.endsWith("/solarcharger/2/History/Daily/0/Yield")) { victronData.pvYield2 = doc["value"] | 0.0f;
  } else if (t.endsWith("/Ac/Out/L1/V")) { victronData.acOutV = doc["value"] | 0.0f;
  } else if (t.endsWith("/Ac/Out/L1/F")) { victronData.acOutF = doc["value"] | 0.0f;
  } else if (t.endsWith("/Ac/ActiveIn/Connected")) { victronData.shoreConnected = ((int)(doc["value"] | 0) == 1);
  } else if (t.endsWith("/Ac/ActiveIn/L1/P")) { victronData.shorePower = doc["value"] | 0.0f; }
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
        victronMqtt.subscribe("N/YOUR_PORTAL_ID/system/0/SystemState/State");
        victronMqtt.subscribe("N/YOUR_PORTAL_ID/system/0/Ac/Consumption/L1/Power");
        victronMqtt.subscribe("N/YOUR_PORTAL_ID/system/0/Dc/Pv/Power");
        victronMqtt.subscribe("N/YOUR_PORTAL_ID/solarcharger/+/Yield/Power");
        victronMqtt.subscribe("N/YOUR_PORTAL_ID/solarcharger/+/Pv/V");
        victronMqtt.subscribe("N/YOUR_PORTAL_ID/solarcharger/+/History/Daily/0/Yield");
        victronMqtt.subscribe("N/YOUR_PORTAL_ID/vebus/276/Ac/Out/L1/V");
        victronMqtt.subscribe("N/YOUR_PORTAL_ID/vebus/276/Ac/Out/L1/F");
        victronMqtt.subscribe("N/YOUR_PORTAL_ID/vebus/276/Ac/ActiveIn/Connected");
        victronMqtt.subscribe("N/YOUR_PORTAL_ID/vebus/276/Ac/ActiveIn/L1/P");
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
