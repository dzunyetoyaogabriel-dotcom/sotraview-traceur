/*
 * SOTRAVIEW — test AUTOMATIQUE du modem (ESP32 + SIM800L / SIM808 / SIM7600)
 *
 * Téléverse ce programme, ouvre le moniteur série à 115200 bauds (« Nouvelle
 * ligne »). Il fait tout seul le test que le guide décrivait à la main, puis
 * affiche un RÉSUMÉ à la fin. Il dure environ 2 minutes.
 *
 * À copier-coller à l'assistant IA en cas de doute : tout le moniteur série
 * (les réponses brutes du modem y sont affichées).
 *
 * Réglages ci-dessous : seulement l'APN (à demander à l'opérateur de la SIM)
 * et, si le câblage diffère, les broches.
 *
 * Aucune bibliothèque à installer.
 */

// ---------------- RÉGLAGES ----------------
#define MODEM_FAMILY 800                 // 800 = SIM800L / SIM800C / SIM808 ;  7600 = SIM7600 / A7670
const char* APN  = "internet";           // APN de l'opérateur de la SIM
const char* HOST = "tanstack-start-ts.dzunyetoyaogabriel.workers.dev";
const int   MODEM_RX = 26;               // broche ESP32 reliée au TX du modem
const int   MODEM_TX = 27;               // broche ESP32 reliée au RX du modem
const int   MODEM_POWER_PIN  = -1;       // broche qui alimente le modem (-1 = aucune)
const int   MODEM_PWRKEY_PIN = -1;       // broche PWRKEY (-1 = aucune)
const bool  PWRKEY_ACTIVE_HIGH = true;
// ------------------------------------------

HardwareSerial SerialAT(1);

// Résultats du test : 0 = pas testé, 1 = bon, 2 = échec, 3 = à surveiller
int rAlim = 0, rModem = 0, rSim = 0, rSignal = 0, rReseau = 0, rData = 0, rClair = 0, rHttps = 0;
long voltageMv = 0;
int csq = -1;
int codeClair = -1, codeHttps = -1;

// ---------- utilitaires ----------
String sendAT(const String& cmd, unsigned long timeoutMs, const char* until = nullptr) {
  while (SerialAT.available()) SerialAT.read();     // vide les restes
  Serial.print("> ");
  Serial.println(cmd);
  SerialAT.print(cmd);
  SerialAT.print("\r\n");
  String resp = "";
  unsigned long t0 = millis();
  while (millis() - t0 < timeoutMs) {
    while (SerialAT.available()) resp += (char)SerialAT.read();
    if (until && resp.indexOf(until) >= 0) break;
    if (!until && (resp.indexOf("\r\nOK\r\n") >= 0 || resp.indexOf("ERROR") >= 0)) break;
    if (until && resp.indexOf("ERROR") >= 0) break;
    delay(20);
  }
  // laisse arriver la fin de la réponse
  delay(60);
  while (SerialAT.available()) resp += (char)SerialAT.read();
  String shown = resp;
  shown.trim();
  Serial.println(shown.length() ? shown : String("(aucune réponse)"));
  return resp;
}

bool hasOK(const String& r) { return r.indexOf("OK") >= 0 && r.indexOf("ERROR") < 0; }

// Premier nombre après le n-ième séparateur ',' d'une ligne qui contient `tag`
long fieldAfter(const String& resp, const char* tag, int commaIndex) {
  int p = resp.indexOf(tag);
  if (p < 0) return -1;
  int e = resp.indexOf('\n', p);
  String line = (e < 0) ? resp.substring(p) : resp.substring(p, e);
  int start = line.indexOf(':');
  if (start < 0) return -1;
  line = line.substring(start + 1);
  for (int i = 0; i < commaIndex; i++) {
    int c = line.indexOf(',');
    if (c < 0) return -1;
    line = line.substring(c + 1);
  }
  line.trim();
  return line.toInt();
}

// "+HTTPACTION: 0,401,72" -> 401 ; -1 si absent
int httpActionCode(const String& resp) { return (int)fieldAfter(resp, "+HTTPACTION:", 1); }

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

// Cherche la vitesse à laquelle le modem répond
long findBaud() {
  const long bauds[] = { 9600, 115200, 57600, 19200, 38400 };
  for (unsigned i = 0; i < sizeof(bauds) / sizeof(bauds[0]); i++) {
    SerialAT.begin(bauds[i], SERIAL_8N1, MODEM_RX, MODEM_TX);
    delay(300);
    for (int k = 0; k < 3; k++) {
      String r = sendAT("AT", 1000);
      if (hasOK(r)) return bauds[i];
    }
  }
  return 0;
}

const char* mark(int r) {
  switch (r) {
    case 1: return "BON      ";
    case 2: return "ECHEC    ";
    case 3: return "A VOIR   ";
    default: return "pas teste";
  }
}

void summary() {
  Serial.println();
  Serial.println("==================== RESUME ====================");
  Serial.print(mark(rModem));  Serial.println(" modem qui repond (branchement RX/TX, vitesse)");
  Serial.print(mark(rAlim));   Serial.print(" alimentation du modem : "); Serial.print((int)voltageMv); Serial.println(" mV (attendu 3600 a 4300)");
  Serial.print(mark(rSim));    Serial.println(" carte SIM reconnue");
  Serial.print(mark(rSignal)); Serial.print(" signal (CSQ = "); Serial.print(csq); Serial.println(", attendu 10 a 31)");
  Serial.print(mark(rReseau)); Serial.println(" enregistre sur le reseau de l'operateur");
  Serial.print(mark(rData));   Serial.println(" connexion data (GPRS) et adresse IP");
  Serial.print(mark(rClair));  Serial.print(" requete HTTP en clair (code "); Serial.print(codeClair); Serial.println(")");
  Serial.print(mark(rHttps));  Serial.print(" requete HTTPS vers l'appli (code "); Serial.print(codeHttps); Serial.println(", attendu 401)");
  Serial.println("------------------------------------------------");
  if (rModem != 1)            Serial.println("DECISION : le modem ne repond pas. Verifier l'alimentation (4,0 V au multimetre), le condensateur, TX/RX (ils se croisent), la masse commune.");
  else if (rAlim == 2)        Serial.println("DECISION : alimentation hors limites. Regler le MT3608 entre 3,8 et 4,1 V puis relancer.");
  else if (rSim != 1)         Serial.println("DECISION : SIM non reconnue. La reinserer, desactiver le code PIN, verifier qu'elle n'est pas pour une autre taille de support.");
  else if (rReseau != 1)      Serial.println("DECISION : pas de reseau. Verifier l'antenne, le signal (aller pres d'une fenetre), la couverture 2G de l'operateur.");
  else if (rData != 1)        Serial.println("DECISION : pas de data. L'APN est probablement faux : le demander a l'operateur, verifier qu'un forfait data est actif.");
  else if (rHttps == 1)       Serial.println("DECISION : TOUT MARCHE en HTTPS. Modem OK : config.h, MODEM_HTTPS 1, ENABLE_WIFI au choix.");
  else if (rClair == 1)       Serial.println("DECISION : data OK mais pas de HTTPS (cas frequent du SIM800L). Utiliser le Wi-Fi (ENABLE_WIFI 1) ou une adresse HTTP sur un domaine personnel (MODEM_HTTPS 0).");
  else                        Serial.println("DECISION : data OK mais aucune requete ne passe. Envoyer tout ce texte a l'assistant IA.");
  Serial.println("=================================================");
  Serial.println("Test termine. Copier TOUT le moniteur serie si besoin d'aide.");
}

// ---------- test SIM800 / SIM808 ----------
void testSim800() {
  String r = sendAT("ATE0", 1000);
  sendAT("ATI", 1000);

  r = sendAT("AT+CBC", 2000);                       // +CBC: 0,87,4012
  voltageMv = fieldAfter(r, "+CBC:", 2);
  if (voltageMv <= 0) rAlim = 3;
  else if (voltageMv >= 3600 && voltageMv <= 4300) rAlim = 1;
  else rAlim = 2;

  r = sendAT("AT+CPIN?", 3000);
  rSim = (r.indexOf("READY") >= 0) ? 1 : 2;
  if (rSim != 1) return;

  r = sendAT("AT+CSQ", 2000);                       // +CSQ: 18,0
  csq = (int)fieldAfter(r, "+CSQ:", 0);
  rSignal = (csq >= 10 && csq <= 31) ? 1 : ((csq >= 5 && csq < 10) ? 3 : 2);

  // enregistrement sur le réseau : jusqu'à 60 s
  rReseau = 2;
  for (int i = 0; i < 30; i++) {
    r = sendAT("AT+CREG?", 2000);                   // +CREG: 0,1 ou 0,5
    long stat = fieldAfter(r, "+CREG:", 1);
    if (stat == 1 || stat == 5) { rReseau = 1; break; }
    delay(2000);
  }
  sendAT("AT+COPS?", 3000);
  if (rReseau != 1) return;

  // data : porteuse GPRS
  sendAT("AT+SAPBR=0,1", 5000);                      // ferme une éventuelle ancienne porteuse
  sendAT("AT+SAPBR=3,1,\"Contype\",\"GPRS\"", 2000);
  sendAT(String("AT+SAPBR=3,1,\"APN\",\"") + APN + "\"", 2000);
  r = sendAT("AT+SAPBR=1,1", 40000);
  r = sendAT("AT+SAPBR=2,1", 3000);                  // +SAPBR: 1,1,"10.x.x.x"
  rData = (r.indexOf("+SAPBR: 1,1") >= 0 && r.indexOf("0.0.0.0") < 0) ? 1 : 2;
  if (rData != 1) return;

  // requête HTTP en clair (une redirection 301/302/308 prouve que la data marche)
  sendAT("AT+HTTPTERM", 2000);
  sendAT("AT+HTTPINIT", 3000);
  sendAT("AT+HTTPPARA=\"CID\",1", 2000);
  sendAT("AT+HTTPSSL=0", 2000);
  sendAT(String("AT+HTTPPARA=\"URL\",\"http://") + HOST + "/api/version\"", 2000);
  r = sendAT("AT+HTTPACTION=0", 60000, "+HTTPACTION:");
  codeClair = httpActionCode(r);
  rClair = (codeClair >= 200 && codeClair < 600) ? 1 : 2;
  sendAT("AT+HTTPTERM", 3000);

  // requête HTTPS vers l'appli : 401 = succès (faux jeton refusé)
  sendAT("AT+HTTPINIT", 3000);
  sendAT("AT+HTTPPARA=\"CID\",1", 2000);
  sendAT("AT+HTTPSSL=1", 2000);
  sendAT(String("AT+HTTPPARA=\"URL\",\"https://") + HOST + "/api/ingest?id=TEST&token=FAUX&lat=12.37&lon=-1.52\"", 2000);
  r = sendAT("AT+HTTPACTION=0", 60000, "+HTTPACTION:");
  codeHttps = httpActionCode(r);
  rHttps = (codeHttps == 401) ? 1 : 2;
  sendAT("AT+HTTPTERM", 3000);
  sendAT("AT+SAPBR=0,1", 5000);
}

// ---------- test SIM7600 / A7670 ----------
void testSim7600() {
  sendAT("ATE0", 1000);
  sendAT("ATI", 1000);
  rAlim = 3;                                         // pas de mesure simple de tension sur ce modem
  String r = sendAT("AT+CPIN?", 3000);
  rSim = (r.indexOf("READY") >= 0) ? 1 : 2;
  if (rSim != 1) return;
  r = sendAT("AT+CSQ", 2000);
  csq = (int)fieldAfter(r, "+CSQ:", 0);
  rSignal = (csq >= 10 && csq <= 31) ? 1 : ((csq >= 5 && csq < 10) ? 3 : 2);
  rReseau = 2;
  for (int i = 0; i < 30; i++) {
    r = sendAT("AT+CEREG?", 2000);                   // +CEREG: 0,1 ou 0,5
    long stat = fieldAfter(r, "+CEREG:", 1);
    if (stat != 1 && stat != 5) {
      r = sendAT("AT+CREG?", 2000);
      stat = fieldAfter(r, "+CREG:", 1);
    }
    if (stat == 1 || stat == 5) { rReseau = 1; break; }
    delay(2000);
  }
  sendAT("AT+COPS?", 3000);
  if (rReseau != 1) return;
  r = sendAT(String("AT+CGDCONT=1,\"IP\",\"") + APN + "\"", 2000);
  r = sendAT("AT+CGPADDR=1", 5000);                  // +CGPADDR: 1,"10.x.x.x"
  rData = (r.indexOf("+CGPADDR:") >= 0 && r.indexOf("0.0.0.0") < 0 && r.indexOf(".") >= 0) ? 1 : 2;

  sendAT("AT+HTTPTERM", 2000);
  sendAT("AT+HTTPINIT", 5000);
  sendAT(String("AT+HTTPPARA=\"URL\",\"http://") + HOST + "/api/version\"", 2000);
  r = sendAT("AT+HTTPACTION=0", 60000, "+HTTPACTION:");
  codeClair = httpActionCode(r);
  rClair = (codeClair >= 200 && codeClair < 600) ? 1 : 2;
  sendAT("AT+HTTPTERM", 3000);

  sendAT("AT+HTTPINIT", 5000);
  sendAT(String("AT+HTTPPARA=\"URL\",\"https://") + HOST + "/api/ingest?id=TEST&token=FAUX&lat=12.37&lon=-1.52\"", 2000);
  r = sendAT("AT+HTTPACTION=0", 60000, "+HTTPACTION:");
  codeHttps = httpActionCode(r);
  rHttps = (codeHttps == 401) ? 1 : 2;
  sendAT("AT+HTTPTERM", 3000);
}

void setup() {
  Serial.begin(115200);
  delay(1500);
  Serial.println("SOTRAVIEW - test automatique du modem");
  Serial.println("Patienter environ 2 minutes...");
  powerOnModem();
  delay(3000);

  long baud = findBaud();
  if (baud == 0) {
    rModem = 2;
    summary();
    return;
  }
  rModem = 1;
  Serial.print("Le modem repond a ");
  Serial.print((int)baud);
  Serial.println(" bauds (a reporter dans config.h : MODEM_BAUD).");

#if MODEM_FAMILY == 7600
  testSim7600();
#else
  testSim800();
#endif
  summary();
}

void loop() {}
