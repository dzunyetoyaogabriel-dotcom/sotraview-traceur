/*
 * SOTRAVIEW — boîtier GPS (ESP32 + NEO-6M + Wi-Fi et/ou modem)        version 3
 *
 * NE PAS MODIFIER ce fichier : tous les réglages sont dans config.h (même dossier).
 *
 * Lit la position du GPS et l'envoie toutes les SEND_MS à l'appli (/api/ingest).
 * Deux voies d'envoi, essayées automatiquement :
 *   - le Wi-Fi (partage de connexion d'un téléphone), toujours en HTTPS ;
 *   - le modem à carte SIM (SIM800L, SIM808, SIM7600/A7670).
 * Si une voie ne marche pas au démarrage, l'autre est utilisée ; si l'envoi
 * échoue deux fois de suite en route, le boîtier bascule sur l'autre voie.
 *
 * LED : 1 long clignotement = position envoyée
 *       1 clignotement bref = pas de position GPS
 *       3 clignotements rapides = échec d'envoi
 *       5 clignotements rapides au démarrage = aucune voie réseau n'a marché
 *
 * Bibliothèques (Gestionnaire de bibliothèques) :
 *   TinyGPSPlus (Mikal Hart) ; si ENABLE_MODEM = 1 : TinyGSM et ArduinoHttpClient.
 * Carte : « ESP32 Dev Module ».
 *
 * État des essais : GPS (NEO-6M) et envoi par Wi-Fi validés sur ESP32 réel. La voie
 * modem (SIM800L) est à valider : lancer d'abord firmware/modem-autotest.
 */
#include "config.h"
#include <TinyGPSPlus.h>

#if !ENABLE_WIFI && !ENABLE_MODEM
  #error "Activer au moins une voie dans config.h (ENABLE_WIFI ou ENABLE_MODEM)"
#endif

#if ENABLE_WIFI
  #include <WiFi.h>
  #include <WiFiClientSecure.h>
  #include <HTTPClient.h>
#endif

#if ENABLE_MODEM
  #if MODEM_MODEL == 7600
    #define TINY_GSM_MODEM_SIM7600
  #elif MODEM_MODEL == 808
    #define TINY_GSM_MODEM_SIM808
  #elif MODEM_MODEL == 800
    #define TINY_GSM_MODEM_SIM800
  #else
    #error "MODEM_MODEL doit valoir 800, 808 ou 7600"
  #endif
  #define TINY_GSM_RX_BUFFER 1024
  #include <TinyGsmClient.h>
  #include <ArduinoHttpClient.h>
  HardwareSerial SerialAT(1);
  TinyGsm modem(SerialAT);
  #if MODEM_HTTPS
    TinyGsmClientSecure net(modem);
    const int MODEM_PORT = 443;
  #else
    TinyGsmClient net(modem);
    const int MODEM_PORT = 80;
  #endif
  bool modemStarted = false;
#endif

enum Route { ROUTE_NONE = 0, ROUTE_WIFI = 1, ROUTE_MODEM = 2 };
Route route = ROUTE_NONE;

TinyGPSPlus gps;
HardwareSerial SerialGPS(2);
unsigned long lastSend = 0;
int failures = 0;
const int MAX_FAILURES = 6;   // après 6 échecs de suite : redémarrage complet

const char* routeName(Route r) {
  return r == ROUTE_WIFI ? "Wi-Fi" : (r == ROUTE_MODEM ? "modem" : "aucune");
}

void led(bool on) { digitalWrite(LED_PIN, on ? HIGH : LOW); }
void blink(int times, int ms) {
  for (int i = 0; i < times; i++) { led(true); delay(ms); led(false); delay(ms); }
}

// ---------------- Voie Wi-Fi ----------------
#if ENABLE_WIFI
bool wifiConnect(unsigned long timeoutMs) {
  WiFi.mode(WIFI_STA);
  WiFi.begin(WIFI_SSID, WIFI_PASS);
  Serial.print("Wi-Fi");
  unsigned long t0 = millis();
  while (WiFi.status() != WL_CONNECTED && millis() - t0 < timeoutMs) { delay(500); Serial.print("."); }
  bool ok = WiFi.status() == WL_CONNECTED;
  Serial.println(ok ? " connecte" : " echec (nom, mot de passe, 2,4 GHz ?)");
  return ok;
}

int sendViaWifi(const char* body) {
  if (WiFi.status() != WL_CONNECTED) { WiFi.reconnect(); delay(3000); }
  if (WiFi.status() != WL_CONNECTED) return -1;
  WiFiClientSecure client;
  client.setInsecure();                      // pas de vérification du certificat (prototype)
  HTTPClient http;
  http.begin(client, String("https://") + HOST + PATH);
  http.setTimeout(15000);
  http.addHeader("Content-Type", "application/json");
  int code = http.POST(body);
  http.end();
  return code;
}
#endif

// ---------------- Voie modem ----------------
#if ENABLE_MODEM
void powerOnModem() {
  if (MODEM_POWER_PIN >= 0) { pinMode(MODEM_POWER_PIN, OUTPUT); digitalWrite(MODEM_POWER_PIN, HIGH); delay(500); }
  if (MODEM_PWRKEY_PIN >= 0) {
    pinMode(MODEM_PWRKEY_PIN, OUTPUT);
    digitalWrite(MODEM_PWRKEY_PIN, PWRKEY_ACTIVE_HIGH ? LOW : HIGH);
    delay(100);
    digitalWrite(MODEM_PWRKEY_PIN, PWRKEY_ACTIVE_HIGH ? HIGH : LOW);
    delay(1200);
    digitalWrite(MODEM_PWRKEY_PIN, PWRKEY_ACTIVE_HIGH ? LOW : HIGH);
  }
}

bool modemConnect() {
  if (!modemStarted) {
    powerOnModem();
    SerialAT.begin(MODEM_BAUD, SERIAL_8N1, MODEM_RX, MODEM_TX);
    delay(3000);
    Serial.println("Demarrage du modem...");
    if (!modem.restart()) { Serial.println("Modem muet : alimentation 4 V, broches RX/TX, vitesse (MODEM_BAUD) ?"); return false; }
    Serial.println(modem.getModemInfo());
    Serial.print("Reseau mobile...");
    if (!modem.waitForNetwork(90000L)) { Serial.println(" echec (SIM, couverture ?)"); return false; }
    Serial.print(" signal ");
    Serial.println(modem.getSignalQuality());
    modemStarted = true;
  }
  if (!modem.isGprsConnected() && !modem.gprsConnect(APN, APN_USER, APN_PASS)) {
    Serial.println("Data echec (APN ?)");
    return false;
  }
  Serial.println("Data connectee");
  return true;
}

#if SEND_METHOD == 1
// Service HTTP intégré au modem (SIM7600 / A7670) : requête GET.
int sendViaModemHttp(const String& url) {
  modem.sendAT(GF("+HTTPTERM"));
  modem.waitResponse(3000L);
  modem.sendAT(GF("+HTTPINIT"));
  if (modem.waitResponse(10000L) != 1) return -1;
  modem.sendAT(GF("+HTTPPARA=\"URL\",\""), url, GF("\""));
  if (modem.waitResponse(5000L) != 1) { modem.sendAT(GF("+HTTPTERM")); modem.waitResponse(3000L); return -1; }
  modem.sendAT(GF("+HTTPACTION=0"));
  int code = -1;
  if (modem.waitResponse(60000L, GF("+HTTPACTION:")) == 1) {
    SerialAT.readStringUntil(',');                 // méthode
    code = SerialAT.readStringUntil(',').toInt();  // code HTTP, ou 6xx = erreur réseau/TLS
  }
  modem.sendAT(GF("+HTTPTERM"));
  modem.waitResponse(3000L);
  return code;
}
#endif

int sendViaModem(const char* body, double lat, double lng, double speedKmh, double heading) {
  if (!modem.isGprsConnected() && !modem.gprsConnect(APN, APN_USER, APN_PASS)) return -1;
#if SEND_METHOD == 1
  char url[400];
  snprintf(url, sizeof(url),
    "%s://%s%s?id=%s&token=%s&lat=%.6f&lon=%.6f&speed_kmh=%.1f&bearing=%.0f",
    MODEM_HTTPS ? "https" : "http", MODEM_HOST, PATH, DEVICE_ID, TOKEN, lat, lng, speedKmh, heading);
  return sendViaModemHttp(String(url));
#else
  HttpClient http(net, MODEM_HOST, MODEM_PORT);
  http.setHttpResponseTimeout(15000);
  int err = http.post(PATH, "application/json", body);
  if (err != 0) { http.stop(); return -1; }
  int code = http.responseStatusCode();
  http.stop();
  return code;
#endif
}
#endif

// ---------------- Choix de la voie ----------------
bool connectRoute(Route r) {
#if ENABLE_WIFI
  if (r == ROUTE_WIFI) return wifiConnect(20000);
#endif
#if ENABLE_MODEM
  if (r == ROUTE_MODEM) return modemConnect();
#endif
  return false;
}

// Essaie les voies activées (sauf `avoid`) dans l'ordre de préférence. Retourne true si l'une marche.
bool connectAny(Route avoid) {
  Route order[2] = { ROUTE_WIFI, ROUTE_MODEM };
  if (!PREFER_WIFI) { order[0] = ROUTE_MODEM; order[1] = ROUTE_WIFI; }
  for (int i = 0; i < 2; i++) {
    Route r = order[i];
    if (r == avoid) continue;
    if (r == ROUTE_WIFI && !ENABLE_WIFI) continue;
    if (r == ROUTE_MODEM && !ENABLE_MODEM) continue;
    Serial.printf("Voie : %s\n", routeName(r));
    if (connectRoute(r)) { route = r; return true; }
  }
  return false;
}

// Code HTTP (200 = bien reçu), ou -1 en cas d'échec réseau.
int sendPosition(double lat, double lng, double speedKmh, double heading) {
  char body[256];
  snprintf(body, sizeof(body),
    "{\"device_id\":\"%s\",\"token\":\"%s\",\"lat\":%.6f,\"lng\":%.6f,\"speed_kmh\":%.1f,\"heading\":%.0f}",
    DEVICE_ID, TOKEN, lat, lng, speedKmh, heading);
#if ENABLE_WIFI
  if (route == ROUTE_WIFI) return sendViaWifi(body);
#endif
#if ENABLE_MODEM
  if (route == ROUTE_MODEM) return sendViaModem(body, lat, lng, speedKmh, heading);
#endif
  (void)body; (void)lat; (void)lng; (void)speedKmh; (void)heading;
  return -1;
}

// ---------------- Programme ----------------
void setup() {
  Serial.begin(115200);
  pinMode(LED_PIN, OUTPUT);
  SerialGPS.begin(9600, SERIAL_8N1, GPS_RX, GPS_TX);
  Serial.println("SOTRAVIEW boitier v3");
  int tries = 0;
  while (!connectAny(ROUTE_NONE)) {
    blink(5, 100);   // 5 clignotements rapides = aucune voie réseau
    if (++tries >= 3) { Serial.println("Aucune voie : redemarrage"); ESP.restart(); }
  }
  Serial.printf("Voie retenue : %s\n", routeName(route));
  blink(2, 300);
}

void loop() {
  while (SerialGPS.available()) gps.encode(SerialGPS.read());

  if (millis() - lastSend < SEND_MS) return;
  lastSend = millis();

#if FAKE_POSITION
  double lat = FAKE_LAT;
  double lng = FAKE_LNG;
  double speed = 0.0;
  double heading = 0.0;
  Serial.println("MODE TEST : position fixe (FAKE_POSITION = 1)");
#else
  if (!gps.location.isValid() || gps.location.age() > 5000) {
    Serial.printf("Pas de fix GPS (satellites : %d) - a l'exterieur, ciel degage\n", gps.satellites.value());
    blink(1, 60);    // clignotement bref = pas de position GPS
    return;
  }
  double lat = gps.location.lat();
  double lng = gps.location.lng();
  double speed = gps.speed.isValid() ? gps.speed.kmph() : 0.0;
  double heading = gps.course.isValid() ? gps.course.deg() : 0.0;
#endif

  int code = sendPosition(lat, lng, speed, heading);
  Serial.printf("[%s] Envoi %.5f, %.5f -> HTTP %d\n", routeName(route), lat, lng, code);

  if (code == 200) {
    failures = 0;
    blink(1, 250);   // LED allumée un instant = position envoyée
    return;
  }

  failures++;
  blink(3, 100);     // 3 clignotements = échec d'envoi
  if (failures == 2 || failures == 4) {
    Serial.println("Echecs repetes : essai de l'autre voie");
    Route old = route;
    if (!connectAny(old)) route = old;   // l'autre voie ne marche pas non plus : on reste
  }
  if (failures >= MAX_FAILURES) {
    Serial.println("Trop d'echecs : redemarrage");
    delay(500);
    ESP.restart();
  }
}
