// VERSION AMÉLIORÉE ESP8266 CLIENT AVEC DOUBLE CONNEXION (Wi-Fi + fallback AP)
#include <ESP8266WiFi.h>
#include <ESP8266WebServer.h>
#include <ESP8266HTTPClient.h>
#include <IRremoteESP8266.h>
#include <IRrecv.h>

#define RELAY_OUVRIR 5
#define RELAY_FERMER 4
#define RELAY_LAMPE1 14
#define RELAY_LAMPE2 12
#define IR_PIN 13
#define TEMPS_MOTEUR 10000

#define IR_CODE_OUVRIR 0xFF629D
#define IR_CODE_FERMER 0xFFA857
#define IR_CODE_LAMPE1 0xFFC23D
#define IR_CODE_LAMPE2 0xFF22DD

ESP8266WebServer server(80);
IRrecv irrecv(IR_PIN);
decode_results results;

bool storeState = false, lampe1State = false, lampe2State = false;
unsigned long motorStartTime = 0;
bool motorRunning = false;
enum MotorState { IDLE, OPENING, MOTOR_CLOSING } motorState = IDLE;

String commandQueue[20];
int queueIndex = 0;

const char* ssid_1 = "your wifi";
const char* pass_1 = "password";
const char* ssid_2 = "ESP32_PFE";
const char* pass_2 = "12345678";

String serverIP = "192.168.1.164"; // modifié dynamiquement

void sendStatusToServer() {
  if (WiFi.status() == WL_CONNECTED) {
    WiFiClient client;
    HTTPClient http;
    String url = "http://" + serverIP + "/update_status?store=" + String(storeState ? "1" : "0");
    url += "&lampe1=" + String(lampe1State ? "1" : "0");
    url += "&lampe2=" + String(lampe2State ? "1" : "0");
    http.begin(client, url);
    http.setTimeout(500);
    int httpCode = http.GET();
    if (httpCode != 200 && queueIndex < 20) commandQueue[queueIndex++] = url;
    http.end();
  } else if (queueIndex < 20) {
    String url = "http://" + serverIP + "/update_status?store=" + String(storeState ? "1" : "0");
    url += "&lampe1=" + String(lampe1State ? "1" : "0");
    url += "&lampe2=" + String(lampe2State ? "1" : "0");
    commandQueue[queueIndex++] = url;
  }
}

void processQueue() {
  if (WiFi.status() == WL_CONNECTED && queueIndex > 0) {
    WiFiClient client;
    HTTPClient http;
    for (int i = 0; i < queueIndex; i++) {
      http.begin(client, commandQueue[i]);
      http.setTimeout(500);
      http.GET();
      http.end();
    }
    queueIndex = 0;
  }
}

void stopMotor() { digitalWrite(RELAY_OUVRIR, HIGH); digitalWrite(RELAY_FERMER, HIGH); }

void updateMotor() {
  if (motorRunning && millis() - motorStartTime >= TEMPS_MOTEUR) {
    stopMotor(); motorRunning = false; motorState = IDLE;
    digitalWrite(RELAY_LAMPE1, lampe1State ? LOW : HIGH);
    digitalWrite(RELAY_LAMPE2, lampe2State ? LOW : HIGH);
    sendStatusToServer();
  }
}

void ouvrirStore() { if (motorState == IDLE) {
  digitalWrite(RELAY_FERMER, HIGH);
  digitalWrite(RELAY_OUVRIR, LOW);
  motorStartTime = millis(); motorRunning = true; motorState = OPENING; storeState = true;
}}

void fermerStore() { if (motorState == IDLE) {
  digitalWrite(RELAY_OUVRIR, HIGH);
  digitalWrite(RELAY_FERMER, LOW);
  motorStartTime = millis(); motorRunning = true; motorState = MOTOR_CLOSING; storeState = false;
}}

void allumerLampe1() { digitalWrite(RELAY_LAMPE1, LOW); lampe1State = true; }
void eteindreLampe1() { digitalWrite(RELAY_LAMPE1, HIGH); lampe1State = false; }
void allumerLampe2() { digitalWrite(RELAY_LAMPE2, LOW); lampe2State = true; }
void eteindreLampe2() { digitalWrite(RELAY_LAMPE2, HIGH); lampe2State = false; }

void handleOuvrir() { ouvrirStore(); server.send(200, "text/plain", "OK"); }
void handleFermer() { fermerStore(); server.send(200, "text/plain", "OK"); }
void handleLampe1On() { allumerLampe1(); sendStatusToServer(); server.send(200, "text/plain", "OK"); }
void handleLampe1Off() { eteindreLampe1(); sendStatusToServer(); server.send(200, "text/plain", "OK"); }
void handleLampe2On() { allumerLampe2(); sendStatusToServer(); server.send(200, "text/plain", "OK"); }
void handleLampe2Off() { eteindreLampe2(); sendStatusToServer(); server.send(200, "text/plain", "OK"); }

void syncWithServer() {
  if (WiFi.status() == WL_CONNECTED) {
    WiFiClient client;
    HTTPClient http;
    String url = "http://" + serverIP + "/status";
    http.begin(client, url); http.setTimeout(500);
    int httpCode = http.GET();
    if (httpCode == 200) {
      String payload = http.getString();
      storeState = payload.indexOf("OUVERT") != -1;
      lampe1State = payload.indexOf("lampe1\":\"ALLUM") != -1;
      lampe2State = payload.indexOf("lampe2\":\"ALLUM") != -1;
      digitalWrite(RELAY_LAMPE1, lampe1State ? LOW : HIGH);
      digitalWrite(RELAY_LAMPE2, lampe2State ? LOW : HIGH);
    }
    http.end();
  }
}

void setupWiFiOrFallback() {
  WiFi.mode(WIFI_STA);
  WiFi.begin(ssid_1, pass_1);
  WiFi.config(IPAddress(192,168,1,170), IPAddress(192,168,1,1), IPAddress(255,255,255,0));
  unsigned long start = millis();
  while (WiFi.status() != WL_CONNECTED && millis() - start < 7000) { delay(500); Serial.print("."); }
  if (WiFi.status() == WL_CONNECTED) { Serial.println("\n✅ Wi-Fi principal connecté"); serverIP = "192.168.1.164"; syncWithServer(); return; }

  WiFi.begin(ssid_2, pass_2);
  WiFi.config(IPAddress(192,168,4,2), IPAddress(192,168,4,1), IPAddress(255,255,255,0));
  start = millis();
  while (WiFi.status() != WL_CONNECTED && millis() - start < 7000) { delay(500); Serial.print("."); }
  if (WiFi.status() == WL_CONNECTED) { Serial.println("\n✅ Mode secours ESP32_PFE connecté"); serverIP = "192.168.4.1"; syncWithServer(); } else {
    Serial.println("\n❌ Aucun réseau disponible !");
  }
}

void checkIRCommands() {
  if (irrecv.decode(&results)) {
    switch (results.value) {
      case IR_CODE_OUVRIR: ouvrirStore(); break;
      case IR_CODE_FERMER: fermerStore(); break;
      case IR_CODE_LAMPE1: lampe1State ? eteindreLampe1() : allumerLampe1(); break;
      case IR_CODE_LAMPE2: lampe2State ? eteindreLampe2() : allumerLampe2(); break;
    }
    sendStatusToServer(); irrecv.resume();
  }
}

void setup() {
  Serial.begin(115200);
  pinMode(RELAY_OUVRIR, OUTPUT);
  pinMode(RELAY_FERMER, OUTPUT);
  pinMode(RELAY_LAMPE1, OUTPUT);
  pinMode(RELAY_LAMPE2, OUTPUT);
  stopMotor(); digitalWrite(RELAY_LAMPE1, HIGH); digitalWrite(RELAY_LAMPE2, HIGH);
  irrecv.enableIRIn();
  setupWiFiOrFallback();
  server.on("/", []() { server.send(200, "text/plain", "ESP8266 Client prêt"); });
  server.on("/ouvrir", handleOuvrir);
  server.on("/fermer", handleFermer);
  server.on("/lampe1_on", handleLampe1On);
  server.on("/lampe1_off", handleLampe1Off);
  server.on("/lampe2_on", handleLampe2On);
  server.on("/lampe2_off", handleLampe2Off);
  server.begin();
  Serial.println("📡 Serveur HTTP lancé");
}

void loop() {
  server.handleClient();
  updateMotor();
  processQueue();
  checkIRCommands();
}
