#define BLYNK_TEMPLATE_ID "your id"
#define BLYNK_TEMPLATE_NAME "your projet name"
#define BLYNK_AUTH_TOKEN "your token"
#include <WiFi.h>
#include <HTTPClient.h>
#include <BlynkSimpleEsp32.h>
#include <Wire.h>
#include <RTClib.h>
#include <WebServer.h> 
char auth[] = BLYNK_AUTH_TOKEN;
char ssid[] = "your wifi";
char pass[] = "your password";
String clientIP = "your ip";
#define LDR1_PIN 34
#define LDR2_PIN 35
#define LDR3_PIN 32
#define LDR4_PIN 33

#define LDR_VPIN V2
#define BTN_OUVRIR V0
#define BTN_FERMER V1
#define BTN_LAMPE1 V3
#define BTN_LAMPE2 V4
#define BTN_MODE_AUTO V5
#define TIME_VPIN V6

int ldrValue = 0;
bool modeAuto = true;
bool lampe1State = false;
bool lampe2State = false;
bool storeState = false;
bool rtcDetected = true;
bool isAPMode = false;  // Suivre si on est en mode AP
bool startupDelayPassed = false;
String commandQueue[20];
unsigned long startupTime = 0;
int queueIndex = 0;
const unsigned long startupDelay = 5000;
String commandQueue[20];
int queueIndex = 0;
String blynkQueue[20];
int blynkQueueIndex = 0;

BlynkTimer timer;
WebServer server(80);
HTTPClient http;
RTC_DS3231 rtc;

unsigned long lastConnectionCheck = 0;
const unsigned long connectionCheckInterval = 10000;

void setupWiFiOrAP() {
  Serial.begin(115200);
  Serial.println("🔍 Début connexion Wi-Fi");
  IPAddress local_IP(192, 168, 1, 164);
  IPAddress gateway(192, 168, 1, 1);
  IPAddress subnet(255, 255, 255, 0);
  IPAddress dns(8, 8, 8, 8);
  WiFi.config(local_IP, gateway, subnet, dns);
  Serial.print("Connexion au Wi-Fi ");
  WiFi.begin(ssid, pass);
  unsigned long start = millis();
  while (WiFi.status() != WL_CONNECTED && millis() - start < 3000) {  // Réduit à 3 secondes
    delay(500);
    Serial.print(".");
  }
  if (WiFi.status() == WL_CONNECTED) {
    Serial.println("\n✅ Connecté : " + WiFi.localIP().toString());
    Serial.print("Force du signal (RSSI) : ");
    Serial.println(WiFi.RSSI());
    isAPMode = false;
    clientIP = "192.168.1.170";  // IP du client en mode Wi-Fi
  } else {
    Serial.println("\n⚠️ Échec. Mode AP activé.");
    WiFi.mode(WIFI_AP);  // S'assurer qu'on est en mode AP uniquement
    WiFi.softAP("ESP32_PFE", "12345678");
    delay(100);  // Attendre que l'AP soit prêt
    Serial.println("🔗 SSID: ESP32_PFE | IP: " + WiFi.softAPIP().toString());
    isAPMode = true;
    clientIP = "192.168.4.2";  // IP du client en mode AP
  }
}

void checkConnection() {
  if (millis() - lastConnectionCheck < connectionCheckInterval) return;
  
  if (WiFi.status() != WL_CONNECTED && !isAPMode) {
    Serial.println("❌ Wi-Fi déconnecté, tentative de reconnexion...");
    WiFi.disconnect();
    WiFi.begin(ssid, pass);
    unsigned long start = millis();
    while (WiFi.status() != WL_CONNECTED && millis() - start < 2000) {  // Réduit à 2 secondes
      delay(500);
      Serial.print(".");
    }
    if (WiFi.status() == WL_CONNECTED) {
      Serial.println("\n✅ Wi-Fi reconnecté ! IP : " + WiFi.localIP().toString());
      isAPMode = false;
      clientIP = "192.168.1.170";
    } else {
      Serial.println("\n❌ Échec de reconnexion Wi-Fi, activation du mode AP...");
      WiFi.mode(WIFI_AP);  // Passer en mode AP
      WiFi.softAP("ESP32_PFE", "12345678");
      delay(100);
      Serial.println("🔗 SSID: ESP32_PFE | IP: " + WiFi.softAPIP().toString());
      isAPMode = true;
      clientIP = "192.168.4.2";
    }
  } else if (WiFi.status() == WL_CONNECTED && isAPMode) {
    Serial.println("✅ Wi-Fi principal reconnecté, désactivation du mode AP...");
    WiFi.mode(WIFI_STA);  // Revenir en mode Station
    WiFi.begin(ssid, pass);
    unsigned long start = millis();
    while (WiFi.status() != WL_CONNECTED && millis() - start < 2000) {
      delay(500);
      Serial.print(".");
    }
    if (WiFi.status() == WL_CONNECTED) {
      Serial.println("\n✅ Connecté : " + WiFi.localIP().toString());
      isAPMode = false;
      clientIP = "192.168.1.170";
    }
  }
  lastConnectionCheck = millis();
}

void sendCommandToClient(String action) {
  if (WiFi.status() == WL_CONNECTED || isAPMode) {
    unsigned long start = millis();
    String url = "http://" + clientIP + "/" + action;
    http.begin(url);
    http.addHeader("Connection", "keep-alive");
    http.setTimeout(500);
    int httpCode = http.GET();
    if (httpCode == 200) {
      Serial.println("✅ Commande envoyée : " + action + " | Temps : " + String(millis() - start) + " ms");
    } else {
      Serial.println("❌ Erreur HTTP : " + action + " | Code : " + String(httpCode));
      if (queueIndex < 20) commandQueue[queueIndex++] = action;
    }
    http.end();
  } else {
    Serial.println("❌ Pas de connexion, commande mise en file : " + action);
    if (queueIndex < 20) commandQueue[queueIndex++] = action;
  }
}

void processQueue() {
  if ((WiFi.status() == WL_CONNECTED || isAPMode) && queueIndex > 0) {
    for (int i = 0; i < queueIndex; i++) {
      sendCommandToClient(commandQueue[i]);
    }
    queueIndex = 0;
  }
}

void updateBlynk() {
  if (Blynk.connected()) {
    Blynk.virtualWrite(BTN_OUVRIR, storeState ? 1 : 0);
    Blynk.virtualWrite(BTN_LAMPE1, lampe1State ? 1 : 0);
    Blynk.virtualWrite(BTN_LAMPE2, lampe2State ? 1 : 0);
    Serial.println("📡 Statuts envoyés à Blynk : Store=" + String(storeState ? "OUVERT" : "FERMÉ") +
                   ", Lampe1=" + String(lampe1State ? "ALLUMÉE" : "ÉTEINTE") +
                   ", Lampe2=" + String(lampe2State ? "ALLUMÉE" : "ÉTEINTE"));
  } else {
    Serial.println("❌ Blynk déconnecté, mise à jour mise en file d'attente");
    if (blynkQueueIndex < 20) {
      blynkQueue[blynkQueueIndex++] = "update";
    }
  }
}

void processBlynkQueue() {
  if (Blynk.connected() && blynkQueueIndex > 0) {
    for (int i = 0; i < blynkQueueIndex; i++) {
      updateBlynk();
    }
    blynkQueueIndex = 0;
    Serial.println("✅ File Blynk traitée");
  }
}

void handleOuvrir() {
  if (!modeAuto || !rtcDetected) {
    sendCommandToClient("ouvrir");
    storeState = true;
    updateBlynk();
    server.send(200, "text/plain", "OK");
    Serial.println("📡 Requête /ouvrir traitée");
  }
}

void handleFermer() {
  if (!modeAuto || !rtcDetected) {
    sendCommandToClient("fermer");
    storeState = false;
    updateBlynk();
    server.send(200, "text/plain", "OK");
    Serial.println("📡 Requête /fermer traitée");
  }
}

void handleLampe1On() {
  if (!modeAuto || !rtcDetected) {
    sendCommandToClient("lampe1_on");
    lampe1State = true;
    updateBlynk();
    server.send(200, "text/plain", "OK");
    Serial.println("📡 Requête /lampe1_on traitée");
  }
}

void handleLampe1Off() {
  if (!modeAuto || !rtcDetected) {
    sendCommandToClient("lampe1_off");
    lampe1State = false;
    updateBlynk();
    server.send(200, "text/plain", "OK");
    Serial.println("📡 Requête /lampe1_off traitée");
  }
}

void handleLampe2On() {
  if (!modeAuto || !rtcDetected) {
    sendCommandToClient("lampe2_on");
    lampe2State = true;
    updateBlynk();
    server.send(200, "text/plain", "OK");
    Serial.println("📡 Requête /lampe2_on traitée");
  }
}

void handleLampe2Off() {
  if (!modeAuto || !rtcDetected) {
    sendCommandToClient("lampe2_off");
    lampe2State = false;
    updateBlynk();
    server.send(200, "text/plain", "OK");
    Serial.println("📡 Requête /lampe2_off traitée");
  }
}

void handleToggleMode() {
  if (rtcDetected) {
    DateTime now = rtc.now();
    int hour = now.hour();
    if (hour >= 20 || hour < 8) {  // T5: Ignorer le changement
      Serial.println("📡 Mode non modifiable dans T5 (20h-8h), reste en Manuel");
      modeAuto = false;
      Blynk.virtualWrite(BTN_MODE_AUTO, 0);
    } else {
      modeAuto = !modeAuto;
      Blynk.virtualWrite(BTN_MODE_AUTO, modeAuto);
      Serial.println("📡 Mode changé : " + String(modeAuto ? "AUTO" : "MANUEL"));
      readLDR();  // Appeler immédiatement readLDR() pour appliquer les conditions automatiques
    }
    server.sendHeader("Location", "/");
    server.send(200);
  }
}

void handleStatus() {
  DateTime now = rtc.now();
  int hour = now.hour();
  String currentMode = (hour >= 20 || hour < 8) ? "MANUEL" : (modeAuto ? "AUTO" : "MANUEL");
  String json = "{\"store\":\"" + String(storeState ? "OUVERT" : "FERMÉ") +
                "\",\"lampe1\":\"" + String(lampe1State ? "ALLUMÉE" : "ÉTEINTE") +
                "\",\"lampe2\":\"" + String(lampe2State ? "ALLUMÉE" : "ÉTEINTE") +
                "\",\"mode\":\"" + currentMode +
                "\",\"luminosity\":\"" + String(ldrValue) + "\"}";
  server.sendHeader("Cache-Control", "max-age=5");
  server.send(200, "application/json", json);
  Serial.println("📡 Requête /status traitée avec mode : " + currentMode);
}

void sendTimeToBlynk() {
  if (rtcDetected && Blynk.connected()) {
    DateTime now = rtc.now();
    String timeStr = String(now.hour()) + ":" + (now.minute() < 10 ? "0" : "") + String(now.minute()) + ":" + (now.second() < 10 ? "0" : "") + String(now.second());
    Blynk.virtualWrite(TIME_VPIN, timeStr);
    Serial.println("⏰ Heure envoyée à Blynk : " + timeStr);
  }
}

void readLDR() {
  int val1 = 4095 - analogRead(LDR1_PIN);
  int val2 = 4095 - analogRead(LDR2_PIN);
  int val3 = 4095 - analogRead(LDR3_PIN);
  int val4 = 4095 - analogRead(LDR4_PIN);

  
  ldrValue = (val1 + val2 + val3 + val4) / 4;
  Serial.println("💡 LDR1: " + String(val1) + " | LDR2: " + String(val2) + " | LDR3: " + String(val3) + " | LDR4: " + String(val4) + " | Moyenne: " + String(ldrValue));
  if (Blynk.connected()) {
    Blynk.virtualWrite(LDR_VPIN, ldrValue);
    Serial.println("📡 Luminosité envoyée à Blynk");
  } else {
    Serial.println("❌ Blynk déconnecté");
  }

  if (!rtcDetected) {
    Serial.println("⚠️ T7: RTC non détecté, mode manuel forcé");
    return;
  }

  DateTime now = rtc.now();
  int hour = now.hour();
  bool wifiConnected = (WiFi.status() == WL_CONNECTED);

  if (now.year() < 2025 || now.year() > 2030) {
    Serial.println("❌ RTC désynchronisé (année=" + String(now.year()) + ")");
    rtcDetected = false;
    return;
  }

  if (!wifiConnected && !isAPMode) {
    Serial.println("⚠️ T6: Sans Internet, actions en file d'attente, accès local HTTP actif");
    processQueue();
    return;
  }

  if (hour >= 8 && hour < 17) {  // Période 8h-17h (T1-T3)
    if (modeAuto) {
      if (!storeState) {
        sendCommandToClient("ouvrir");
        storeState = true;
        updateBlynk();
        Serial.println("📅 T1-T3: Store ouvert (8h-17h)");
      }
      if (ldrValue > 2500) {  // T1
        if (lampe1State) {
          sendCommandToClient("lampe1_off");
          lampe1State = false;
          updateBlynk();
        }
        if (lampe2State) {
          sendCommandToClient("lampe2_off");
          lampe2State = false;
          updateBlynk();
        }
        Serial.println("📡 T1: Lampes éteintes (lum=" + String(ldrValue) + ")");
      } else if (ldrValue >= 2050 && ldrValue < 2500) {  // T2
        if (!lampe1State) {
          sendCommandToClient("lampe1_on");
          lampe1State = true;
          updateBlynk();
        }
        if (lampe2State) {
          sendCommandToClient("lampe2_off");
          lampe2State = false;
          updateBlynk();
        }
        Serial.println("📡 T2: Lampe 1 allumée, Lampe 2 éteinte (lum=" + String(ldrValue) + ")");
      } else if (ldrValue < 2000) {  // T3
        if (!lampe1State) {
          sendCommandToClient("lampe1_on");
          lampe1State = true;
          updateBlynk();
        }
        if (!lampe2State) {
          sendCommandToClient("lampe2_on");
          lampe2State = true;
          updateBlynk();
        }
        Serial.println("📡 T3: Lampes 1 et 2 allumées (lum=" + String(ldrValue) + ")");
      }
    }
  } else if (hour >= 17 && hour < 20) {  // Période 17h-20h (T4)
    if (modeAuto) {
      if (storeState) {
        sendCommandToClient("fermer");
        storeState = false;
        updateBlynk();
        Serial.println("📅 T4: Store fermé (17h-20h, Mode Auto)");
      }
      if (!lampe1State) {
        sendCommandToClient("lampe1_on");
        lampe1State = true;
        updateBlynk();
        Serial.println("📡 T4: Lampe 1 allumée");
      }
      if (!lampe2State) {
        sendCommandToClient("lampe2_on");
        lampe2State = true;
        updateBlynk();
        Serial.println("📡 T4: Lampe 2 allumée");
      }
      Serial.println("📡 T4: Store fermé, lampes 1 et 2 allumées (Mode Auto)");
    }
  } else {  // Période 20h-8h (T5)
    modeAuto = false;
    Blynk.virtualWrite(BTN_MODE_AUTO, 0);
    Serial.println("📡 T5: Mode Manuel forcé, contrôle via boutons Blynk (20h-8h)");
  }
}

BLYNK_WRITE(BTN_OUVRIR) {
  if ((!modeAuto || (rtc.now().hour() >= 20 || rtc.now().hour() < 8)) && param.asInt() && rtcDetected) {
    sendCommandToClient("ouvrir");
    storeState = true;
    Serial.println("📡 BLYNK_WRITE(V0): Ouvrir");
  }
}

BLYNK_WRITE(BTN_FERMER) {
  if ((!modeAuto || (rtc.now().hour() >= 20 || rtc.now().hour() < 8)) && param.asInt() && rtcDetected) {
    sendCommandToClient("fermer");
    storeState = false;
    updateBlynk();
    Serial.println("📡 BLYNK_WRITE(V1): Fermer");
  }
}

BLYNK_WRITE(BTN_LAMPE1) {
  if ((!modeAuto || (rtc.now().hour() >= 20 || rtc.now().hour() < 8)) && rtcDetected) {
    lampe1State = param.asInt();
    sendCommandToClient(lampe1State ? "lampe1_on" : "lampe1_off");
    Serial.println("📡 BLYNK_WRITE(V3): Lampe 1 " + String(lampe1State ? "ON" : "OFF"));
  }
}

BLYNK_WRITE(BTN_LAMPE2) {
  if ((!modeAuto || (rtc.now().hour() >= 20 || rtc.now().hour() < 8)) && rtcDetected) {
    lampe2State = param.asInt();
    sendCommandToClient(lampe2State ? "lampe2_on" : "lampe2_off");
    Serial.println("📡 BLYNK_WRITE(V4): Lampe 2 " + String(lampe2State ? "ON" : "OFF"));
  }
}

BLYNK_WRITE(BTN_MODE_AUTO) {
  if (rtcDetected) {
    DateTime now = rtc.now();
    int hour = now.hour();
    if (hour >= 20 || hour < 8) {
      Serial.println("📡 Mode non modifiable dans T5 (20h-8h), reste en Manuel");
      modeAuto = false;
      Blynk.virtualWrite(BTN_MODE_AUTO, 0);
    } else {
      modeAuto = param.asInt();
      Serial.println("📡 BLYNK_WRITE(V5): Mode " + String(modeAuto ? "AUTO" : "MANUEL"));
      readLDR();
    }
  }
}

void handleRoot() {
  Serial.println("📡 Requête / reçue (handleRoot)");
  String html = R"rawliteral(
<!DOCTYPE html>
<html lang="fr">
<head>
  <meta charset="UTF-8">
  <meta name="viewport" content="width=device-width, initial-scale=1.0">
  <title>Contrôle Store & Lampes</title>
  <style>
    * { margin: 0; padding: 0; box-sizing: border-box; }
    body { font-family: system-ui, sans-serif; background: linear-gradient(135deg, #c8d2e3, #e2ecf8); color: #1a1a2e; min-height: 100vh; padding: 20px; transition: background 0.5s, color 0.5s; }
    body.dark { background: linear-gradient(135deg, #2e2e4a, #4a4a6a); color: #e2ecf8; }
    .container { max-width: 1200px; margin: 0 auto; }
    .header { text-align: center; margin-bottom: 2rem; position: relative; }
    .title { font-size: 2.2rem; font-weight: 700; background: linear-gradient(90deg, #5b4ce6, #00c4c9); -webkit-background-clip: text; color: transparent; }
    .subtitle { font-size: 1rem; opacity: 0.7; }
    .time-display { font-size: 1rem; margin-top: 0.5rem; opacity: 0.7; background: rgba(255,255,255,0.2); padding: 0.3rem 0.8rem; border-radius: 5px; display: inline-block; }
    .theme-toggle { position: absolute; top: 0; right: 0; cursor: pointer; padding: 0.5rem; }
    .grid { display: grid; grid-template-columns: repeat(auto-fit, minmax(300px, 1fr)); gap: 1rem; max-width: 1000px; margin: 0 auto; box-shadow: 0 4px 20px rgba(0,0,0,0.05); padding: 1rem; border-radius: 12px; background: rgba(255,255,255,0.1); }
    .card { background: rgba(255,255,255,0.35); border: 1px solid rgba(255,255,255,0.2); border-radius: 12px; padding: 1.5rem; box-shadow: 0 3px 12px rgba(0,0,0,0.1); transition: transform 0.3s, box-shadow 0.3s; }
    .card:hover { transform: translateY(-3px); box-shadow: 0 6px 18px rgba(0,0,0,0.15); }
    .card.mode-card { max-width: 220px; }
    .card-header { display: flex; align-items: center; margin-bottom: 1rem; }
    .card-icon { width: 40px; height: 40px; border-radius: 8px; display: flex; align-items: center; justify-content: center; margin-right: 1rem; background: linear-gradient(135deg, #5b4ce6, #8b7dfe); }
    .card-title { font-size: 1.2rem; font-weight: 600; }
    .btn-group { display: grid; grid-template-columns: 1fr 1fr; gap: 0.8rem; }
    .btn { padding: 0.8rem; border: none; border-radius: 8px; font-weight: 600; cursor: pointer; color: #fff; transition: all 0.3s; display: flex; align-items: center; justify-content: center; position: relative; overflow: hidden; }
    .btn:hover { transform: translateY(-2px); box-shadow: 0 3px 8px rgba(0,0,0,0.2); }
    .btn.active { animation: pulse 2s infinite; }
    .btn-success { background: linear-gradient(135deg, #00a876, #4ce6a8); }
    .btn-danger { background: linear-gradient(135deg, #c22526, #ff5e5e); }
    .btn:disabled { opacity: 0.5; cursor: not-allowed; }
    .toggle { position: relative; display: inline-block; width: 50px; height: 24px; }
    .toggle input { opacity: 0; width: 0; height: 0; }
    .slider { position: absolute; top: 0; left: 0; right: 0; bottom: 0; background: #ccc; border-radius: 24px; transition: 0.3s; }
    .slider:before { position: absolute; content: ""; height: 20px; width: 20px; left: 2px; bottom: 2px; background: #fff; border-radius: 50%; transition: 0.3s; }
    input:checked + .slider { background: linear-gradient(135deg, #5b4ce6, #8b7dfe); }
    input:checked + .slider:before { transform: translateX(26px); }
    .status { background: rgba(255,255,255,0.35); border: 1px solid rgba(255,255,255,0.2); border-radius: 12px; padding: 1.5rem; margin-top: 1rem; grid-column: span 2; }
    .status-grid { display: grid; grid-template-columns: repeat(auto-fit, minmax(200px, 1fr)); gap: 1rem; }
    .status-item { background: rgba(255,255,255,0.9); border-radius: 8px; padding: 1rem; transition: transform 0.3s; }
    .status-item:hover { transform: scale(1.02); }
    .status-label { font-size: 0.9rem; opacity: 0.7; display: flex; align-items: center; }
    .status-value { font-size: 1.2rem; font-weight: 600; background: linear-gradient(90deg, #5b4ce6, #00c4c9); -webkit-background-clip: text; color: transparent; }
    .graph { margin-top: 1rem; }
    .graph-header { display: flex; justify-content: space-between; font-size: 0.9rem; margin-bottom: 0.5rem; }
    .graph-container { height: 8px; background: rgba(0,0,0,0.1); border-radius: 4px; overflow: hidden; box-shadow: inset 0 1px 3px rgba(0,0,0,0.1); }
    .graph-level { height: 100%; background: linear-gradient(90deg, #00c4c9, #5b4ce6); transition: width 1s ease-out; }
    .notification { position: fixed; bottom: 1rem; left: 50%; transform: translateX(-50%); background: #1a1a2e; color: #fff; padding: 0.8rem 1.5rem; border-radius: 8px; box-shadow: 0 3px 10px rgba(0,0,0,0.2); opacity: 0; transition: opacity 0.4s; }
    .notification.show { opacity: 1; }
    .notification.success { background: #00a876; }
    .notification.error { background: #c22526; }
    .loader { display: inline-block; width: 16px; height: 16px; border: 2px solid rgba(255,255,255,0.3); border-radius: 50%; border-top-color: #fff; animation: spin 1s infinite; margin-left: 0.5rem; }
    @keyframes spin { to { transform: rotate(360deg); } }
    @keyframes pulse { 0%, 100% { transform: scale(1); } 50% { transform: scale(1.05); } }
    @media (max-width: 768px) {
      .container { padding: 15px; }
      .title { font-size: 1.8rem; }
      .btn-group { grid-template-columns: 1fr; }
      .card { padding: 1.2rem; }
      .card.mode-card { max-width: 200px; }
      .status { grid-column: span 1; }
    }
    @media (min-width: 1200px) {
      .title { font-size: 2.5rem; }
      .subtitle { font-size: 1.1rem; }
      .card-icon { width: 44px; height: 44px; }
      .card-title { font-size: 1.3rem; }
      .btn { padding: 0.9rem; font-size: 1rem; }
      .status-label { font-size: 1rem; }
      .status-value { font-size: 1.3rem; }
    }
  </style>
</head>
<body>
  <div class="container">
    <header class="header">
      <h1 class="title">Contrôle Store & Lampes</h1>
      <p class="subtitle">Contrôle intelligent de votre store et éclairage</p>
      <div class="time-display" id="current-time">-</div>
      <div class="theme-toggle" onclick="toggleTheme()">
        <svg width="20" height="20" viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-width="2">
          <path d="M12 3a6 6 0 0 0 9 9 9 9 0 1 1-9-9z"/>
        </svg>
      </div>
    </header>
    <div class="grid">
      <div class="card">
        <div class="card-header">
          <div class="card-icon">
            <svg width="20" height="20" viewBox="0 0 24 24" fill="none" stroke="#fff" stroke-width="2">
              <path d="M12 19V5M5 12l7-7 7 7"/>
            </svg>
          </div>
          <h2 class="card-title">Store</h2>
        </div>
        <div class="btn-group">
          <button class="btn btn-success" onclick="sendCommand('/ouvrir')" id="btn-open">
            <svg width="16" height="16" viewBox="0 0 24 24" fill="none" stroke="#fff" stroke-width="2">
              <path d="M12 19V5"/>
            </svg>
            Ouvrir
          </button>
          <button class="btn btn-danger" onclick="sendCommand('/fermer')" id="btn-close">
            <svg width="16" height="16" viewBox="0 0 24 24" fill="none" stroke="#fff" stroke-width="2">
              <path d="M12 5v14"/>
            </svg>
            Fermer
          </button>
        </div>
      </div>
      <div class="card">
        <div class="card-header">
          <div class="card-icon" style="background: linear-gradient(135deg, #f06292, #ff8ab8);">
            <svg width="20" height="20" viewBox="0 0 24 24" fill="none" stroke="#fff" stroke-width="2">
              <path d="M12 8a4 4 0 0 0-4 4c0 2.76 4 6 4 6s4-3.24 4-6a4 4 0 0 0-4-4z"/>
            </svg>
          </div>
          <h2 class="card-title">Lampe 1</h2>
        </div>
        <div class="btn-group">
          <button class="btn btn-success" onclick="sendCommand('/lampe1_on')" id="btn-lamp1-on">
            <svg width="16" height="16" viewBox="0 0 24 24" fill="none" stroke="#fff" stroke-width="2">
              <path d="M12 2v2M12 20v2M4.93 4.93l1.41 1.41M17.66 17.66l1.41 1.41M2 12h2M20 12h2M6.34 17.66l-1.41 1.41M19.07 4.93l-1.41 1.41M12 8a4 4 0 0 0-4 4c0 2.76 4 6 4 6s4-3.24 4-6a4 4 0 0 0-4-4z"/>
            </svg>
            Allumer
          </button>
          <button class="btn btn-danger" onclick="sendCommand('/lampe1_off')" id="btn-lamp1-off">
            <svg width="16" height="16" viewBox="0 0 24 24" fill="none" stroke="#fff" stroke-width="2">
              <path d="M12 8a4 4 0 0 0-4 4c0 2.76 4 6 4 6s4-3.24 4-6a4 4 0 0 0-4-4z"/>
            </svg>
            Éteindre
          </button>
        </div>
      </div>
      <div class="card">
        <div class="card-header">
          <div class="card-icon" style="background: linear-gradient(135deg, #f06292, #ff8ab8);">
            <svg width="20" height="20" viewBox="0 0 24 24" fill="none" stroke="#fff" stroke-width="2">
              <path d="M12 8a4 4 0 0 0-4 4c0 2.76 4 6 4 6s4-3.24 4-6a4 4 0 0 0-4-4z"/>
            </svg>
          </div>
          <h2 class="card-title">Lampe 2</h2>
        </div>
        <div class="btn-group">
          <button class="btn btn-success" onclick="sendCommand('/lampe2_on')" id="btn-lamp2-on">
            <svg width="16" height="16" viewBox="0 0 24 24" fill="none" stroke="#fff" stroke-width="2">
              <path d="M12 2v2M12 20v2M4.93 4.93l1.41 1.41M17.66 17.66l1.41 1.41M2 12h2M20 12h2M6.34 17.66l-1.41 1.41M19.07 4.93l-1.41 1.41M12 8a4 4 0 0 0-4 4c0 2.76 4 6 4 6s4-3.24 4-6a4 4 0 0 0-4-4z"/>
            </svg>
            Allumer
          </button>
          <button class="btn btn-danger" onclick="sendCommand('/lampe2_off')" id="btn-lamp2-off">
            <svg width="16" height="16" viewBox="0 0 24 24" fill="none" stroke="#fff" stroke-width="2">
              <path d="M12 8a4 4 0 0 0-4 4c0 2.76 4 6 4 6s4-3.24 4-6a4 4 0 0 0-4-4z"/>
            </svg>
            Éteindre
          </button>
        </div>
      </div>
      <div class="card mode-card">
        <div class="card-header">
          <div class="card-icon" style="background: linear-gradient(135deg, #00c4c9, #00e5e5);">
            <svg width="20" height="20" viewBox="0 0 24 24" fill="none" stroke="#fff" stroke-width="2">
              <path d="M12 2a10 10 0 0 0-9 6h18a10 10 0 0 0-9-6z"/>
            </svg>
          </div>
          <h2 class="card-title">Mode</h2>
        </div>
        <label class="toggle">
          <input type="checkbox" id="mode-toggle" onclick="sendCommand('/mode_toggle')" disabled>
          <span class="slider"></span>
        </label>
      </div>
      <div class="status">
        <div class="status-grid">
          <div class="status-item">
            <span class="status-label">
              <svg width="16" height="16" viewBox="0 0 24 24" fill="none" stroke="#1a1a2e" stroke-width="2">
                <path d="M12 2v2M12 20v2M4.93 4.93l1.41 1.41M17.66 17.66l1.41 1.41M2 12h2M20 12h2M6.34 17.66l-1.41 1.41M19.07 4.93l-1.41 1.41"/>
              </svg>
              Luminosité
            </span>
            <span class="status-value" id="lum-value">0</span>
          </div>
          <div class="status-item">
            <span class="status-label">
              <svg width="16" height="16" viewBox="0 0 24 24" fill="none" stroke="#1a1a2e" stroke-width="2">
                <path d="M12 19V5"/>
              </svg>
              Store
            </span>
            <span class="status-value" id="store">-</span>
          </div>
          <div class="status-item">
            <span class="status-label">
              <svg width="16" height="16" viewBox="0 0 24 24" fill="none" stroke="#1a1a2e" stroke-width="2">
                <path d="M12 8a4 4 0 0 0-4 4c0 2.76 4 6 4 6s4-3.24 4-6a4 4 0 0 0-4-4z"/>
              </svg>
              Lampe 1
            </span>
            <span class="status-value" id="lampe1">-</span>
          </div>
          <div class="status-item">
            <span class="status-label">
              <svg width="16" height="16" viewBox="0 0 24 24" fill="none" stroke="#1a1a2e" stroke-width="2">
                <path d="M12 8a4 4 0 0 0-4 4c0 2.76 4 6 4 6s4-3.24 4-6a4 4 0 0 0-4-4z"/>
              </svg>
              Lampe 2
            </span>
            <span class="status-value" id="lampe2">-</span>
          </div>
          <div class="status-item">
            <span class="status-label">
              <svg width="16" height="16" viewBox="0 0 24 24" fill="none" stroke="#1a1a2e" stroke-width="2">
                <path d="M12 2a10 10 0 0 0-9 6h18a10 10 0 0 0-9-6z"/>
              </svg>
              Mode
            </span>
            <span class="status-value" id="mode">-</span>
          </div>
        </div>
        <div class="graph">
          <div class="graph-header">
            <span>Niveau de Luminosité</span>
            <span id="lum-percentage">0%</span>
          </div>
          <div class="graph-container">
            <div class="graph-level" id="lum-bar"></div>
          </div>
        </div>
      </div>
    </div>
    <div class="notification" id="notification">
      <span id="notification-message">Notification</span>
    </div>
  </div>
  <script>
    let isProcessing = false;
    let isDarkMode = false;
    function toggleTheme() {
      isDarkMode = !isDarkMode;
      document.body.classList.toggle('dark', isDarkMode);
      localStorage.setItem('theme', isDarkMode ? 'dark' : 'light');
    }
    function sendCommand(endpoint) {
      if (isProcessing) return;
      const btn = event.currentTarget;
      const orig = btn ? btn.innerHTML : '';
      try {
        isProcessing = true;
        if (btn) {
          btn.innerHTML = orig + '<span class="loader"></span>';
          btn.disabled = true;
        }
        fetch(endpoint).then(res => {
          if (!res.ok) throw new Error('Erreur réseau');
          updateStatus();
          showNotification('Action réussie', 'success');
        }).catch(err => {
          console.error('Erreur:', err);
          showNotification('Erreur lors de l\'action', 'error');
        }).finally(() => {
          if (btn) {
            btn.innerHTML = orig;
            btn.disabled = false;
          }
          isProcessing = false;
        });
      } catch (err) {
        showNotification('Erreur', 'error');
        if (btn) {
          btn.innerHTML = orig;
          btn.disabled = false;
        }
        isProcessing = false;
      }
    }
    function updateStatus() {
      fetch('/status').then(res => res.json()).then(data => {
        document.getElementById('store').textContent = data.store;
        document.getElementById('lampe1').textContent = data.lampe1;
        document.getElementById('lampe2').textContent = data.lampe2;
        document.getElementById('mode').textContent = data.mode;
        const now = new Date();
        const hour = now.getHours();
        if (hour >= 20 || hour < 8) {
          document.getElementById('mode').textContent = 'MANUEL';
          document.getElementById('mode-toggle').checked = false;
          document.getElementById('mode-toggle').disabled = true;
        } else {
          document.getElementById('mode-toggle').disabled = false;
          document.getElementById('mode-toggle').checked = data.mode === 'AUTO';
        }
        const lum = parseInt(data.luminosity);
        document.getElementById('lum-value').textContent = lum;
        const perc = Math.round((lum / 4095) * 100);
        document.getElementById('lum-percentage').textContent = `${perc}%`;
        document.getElementById('lum-bar').style.width = `${perc}%`;
        document.getElementById('btn-open').classList.toggle('active', data.store === 'OUVERT');
        document.getElementById('btn-close').classList.toggle('active', data.store === 'FERMÉ');
        document.getElementById('btn-lamp1-on').classList.toggle('active', data.lampe1 === 'ALLUMÉE');
        document.getElementById('btn-lamp1-off').classList.toggle('active', data.lampe1 === 'ÉTEINTE');
        document.getElementById('btn-lamp2-on').classList.toggle('active', data.lampe2 === 'ALLUMÉE');
        document.getElementById('btn-lamp2-off').classList.toggle('active', data.lampe2 === 'ÉTEINTE');
        fetchTime();
      }).catch(err => {
        console.error('Erreur:', err);
        showNotification('Erreur de mise à jour', 'error');
      });
    }
    function fetchTime() {
      const now = new Date();
      document.getElementById('current-time').textContent = now.toLocaleTimeString('fr-FR', { hour: '2-digit', minute: '2-digit', second: '2-digit' });
    }
    function showNotification(msg, type) {
      const notif = document.getElementById('notification');
      notif.className = `notification ${type}`;
      document.getElementById('notification-message').textContent = msg;
      notif.classList.add('show');
      setTimeout(() => notif.classList.remove('show'), 3000);
    }
    document.addEventListener('DOMContentLoaded', () => {
      updateStatus();
      const savedTheme = localStorage.getItem('theme');
      if (savedTheme === 'dark') {
        isDarkMode = true;
        document.body.classList.add('dark');
      }
    });
    setInterval(updateStatus, 3000);
    setInterval(fetchTime, 1000);
  </script>
</body>
</html>
)rawliteral";
  server.sendHeader("Cache-Control", "max-age=3600");
  server.send(200, "text/html", html);
  Serial.println("📡 Page web servie");
}

void handleUpdateStatus() {
  if (server.hasArg("store")) storeState = (server.arg("store") == "1");
  if (server.hasArg("lampe1")) lampe1State = (server.arg("lampe1") == "1");
  if (server.hasArg("lampe2")) lampe2State = (server.arg("lampe2") == "1");
  updateBlynk();
  server.send(200, "text/plain", "Statut mis à jour");
  Serial.println("📡 Requête /update_status traitée");
}

void setup() {
  startupTime = millis();
  Serial.begin(115200);
  Serial.println("🔍 Début setup");
  pinMode(LDR1_PIN, INPUT);
  pinMode(LDR2_PIN, INPUT);
  pinMode(LDR3_PIN, INPUT);
  pinMode(LDR4_PIN, INPUT);

  Serial.println("🔍 Pins LDR configurés");

  Wire.begin(21, 22);
  if (!rtc.begin()) {
    Serial.println("❌ RTC non détecté ! Passage en mode manuel forcé.");
    rtcDetected = fals
    modeAuto = false;
  } else {
    DateTime now = rtc.now();
    if (now.year() < 2025 || now.year() > 2030) {
      Serial.println("❌ RTC désynchronisé au démarrage (année=" + String(now.year()) + ")");
      Serial.println("🔄 Synchronisation RTC à l'heure actuelle...");
      rtc.adjust(DateTime(2025, 6, 1, 14, 27, 0));  // Synchronisation à 14:27 PM
      now = rtc.now();
      if (now.year() == 2025) {
        Serial.println("✅ RTC synchronisé : " + String(now.year()) + "-" + String(now.month()) + "-" + String(now.day()) + " " + String(now.hour()) + ":" + String(now.minute()) + ":" + String(now.second()));
        rtcDetected = true;
      } else {
        Serial.println("❌ Échec synchronisation RTC, mode manuel forcé.");
        rtcDetected = false;
        modeAuto = false;
      }
    } else {
      Serial.println("✅ RTC détecté : " + String(now.year()) + "-" + String(now.month()) + "-" + String(now.day()) + " " + String(now.hour()) + ":" + String(now.minute()) + ":" + String(now.second()));
    }
  }

  setupWiFiOrAP();
  Serial.println("🔍 Wi-Fi configuré");
  Blynk.config(auth);
  if (!Blynk.connect(10000)) {
    Serial.println("❌ Échec connexion Blynk");
  } else {
    Serial.println("✅ Blynk connecté");
  }
  server.on("/", handleRoot);
  server.on("/ouvrir", handleOuvrir);
  server.on("/fermer", handleFermer);
  server.on("/lampe1_on", handleLampe1On);
  server.on("/lampe1_off", handleLampe1Off);
  server.on("/lampe2_on", handleLampe2On);
  server.on("/lampe2_off", handleLampe2Off);
  server.on("/mode_toggle", handleToggleMode);
  server.on("/status", handleStatus);
  server.on("/update_status", handleUpdateStatus);
  server.begin();
  Serial.println("📡 Serveur HTTP lancé");
  timer.setInterval(5000L, readLDR);
  timer.setInterval(1000L, sendTimeToBlynk);
  Serial.println("🔍 Timer configuré");
}

void loop() {
  checkConnection();
  processBlynkQueue();
  if (WiFi.status() != WL_CONNECTED && !isAPMode) {
    Serial.println("❌ Wi-Fi déconnecté, mode local actif...");
    processQueue();
  }
  if (!Blynk.connected()) {
    Serial.println("❌ Blynk déconnecté, tentative de reconnexion...");
    Blynk.connect(5000);
  }
  Blynk.run();
  timer.run();
  server.handleClient();
}
