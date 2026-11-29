#pragma once
#include "WiFi.h"
#include <mosquitto.h>
#include <functional>
class PubSubClient {
  struct mosquitto* m = nullptr;
  String host; int port = 1883; bool conn = false;
  std::function<void(char*, uint8_t*, unsigned int)> cb;
  static void onMsg(struct mosquitto*, void* ud, const struct mosquitto_message* msg) {
    auto* self = (PubSubClient*)ud;
    if (self->cb && msg->topic) self->cb(msg->topic, (uint8_t*)msg->payload, (unsigned int)msg->payloadlen);
  }
public:
  PubSubClient(WiFiClient&) { mosquitto_lib_init(); m = mosquitto_new("esp32-cyd-sim", true, this); mosquitto_message_callback_set(m, onMsg); }
  void setServer(IPAddress ip, int p) { host = ip.toString(); port = p; }
  void setBufferSize(int) {}
  void setCallback(std::function<void(char*, uint8_t*, unsigned int)> f) { cb = f; }
  bool connected() { return conn; }
  bool connect(const char*) { conn = (mosquitto_connect(m, host.c_str(), port, 60) == MOSQ_ERR_SUCCESS); return conn; }
  void subscribe(const char* t) { if (conn) mosquitto_subscribe(m, nullptr, t, 0); }
  void publish(const char* t, const char* p) { if (conn) mosquitto_publish(m, nullptr, t, (int)std::strlen(p), p, 0, false); }
  void loop() { if (conn && mosquitto_loop(m, 0, 1) != MOSQ_ERR_SUCCESS) conn = false; }
};
