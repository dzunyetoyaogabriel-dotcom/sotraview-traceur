/*
 * SOTRAVIEW — diagnostic du modem (ESP32 + modem 4G/2G)
 *
 * À lancer AVANT esp32-tracker.ino, dès que le modem est branché.
 * Ce programme relie le clavier de l'ordinateur au modem : tout ce qu'on
 * tape dans le moniteur série (115200, « Nouvelle ligne » ou « NL et CR »)
 * est envoyé au modem, et ses réponses s'affichent.
 *
 * Aucune bibliothèque nécessaire. Règle MODEM_RX / MODEM_TX / MODEM_BAUD
 * comme dans esp32-tracker.ino.
 *
 * ---- TEST EN 6 ÉTAPES (modem SIM7600 / A7670) ----
 *   1. AT                     -> OK        (le modem répond ; sinon : alimentation,
 *                                           broches RX/TX inversées, ou vitesse)
 *   2. ATI                    -> nom du modèle
 *   3. AT+CPIN?               -> +CPIN: READY   (SIM reconnue, sans code PIN)
 *   4. AT+CSQ                 -> +CSQ: 10..31,x (signal ; 99 = pas de signal)
 *   5. AT+CEREG?              -> +CEREG: 0,1 ou 0,5  (enregistré sur la 4G)
 *                                (si CEREG échoue : AT+CREG?  -> ,1 ou ,5 en 2G)
 *      AT+CGDCONT=1,"IP","<APN>"       (règle l'APN de l'opérateur)
 *   6. TEST DE L'APPLI EN HTTPS :
 *        AT+HTTPINIT
 *        AT+HTTPPARA="URL","https://tanstack-start-ts.dzunyetoyaogabriel.workers.dev/api/ingest?id=TEST&token=FAUX&lat=12.37&lon=-1.52"
 *        AT+HTTPACTION=0
 *      Réponse attendue après quelques secondes :  +HTTPACTION: 0,401,...
 *        -> 401 = BON SIGNE : le modem a parlé en HTTPS à l'appli, qui a refusé
 *           le faux jeton. Le modem convient.
 *        -> 6xx (ex. 0,603) = le modem n'arrive pas à joindre l'appli en HTTPS
 *           (réseau, TLS ou SNI). Essayer SEND_METHOD 0 dans esp32-tracker.ino,
 *           sinon passer par une adresse en HTTP (voir le plan Word).
 *        AT+HTTPTERM            (pour terminer)
 *
 * ---- SIM800L / SIM808 (2G) ----
 *   Le service HTTPS de ces modems est trop ancien pour l'appli. Tester :
 *        AT+SAPBR=3,1,"Contype","GPRS"
 *        AT+SAPBR=3,1,"APN","<APN>"
 *        AT+SAPBR=1,1
 *        AT+HTTPINIT
 *        AT+HTTPPARA="CID",1
 *        AT+HTTPPARA="URL","http://<votre-domaine>/api/ingest?id=TEST&token=FAUX&lat=12.37&lon=-1.52"
 *        AT+HTTPACTION=0        -> +HTTPACTION: 0,401,...  = bon signe (HTTP en clair)
 *        AT+HTTPTERM
 *
 * Les AT+... sont à taper tels quels, une ligne à la fois.
 */

const int  MODEM_RX   = 26;      // broche ESP32 reliée au TX du modem
const int  MODEM_TX   = 27;      // broche ESP32 reliée au RX du modem
const long MODEM_BAUD = 115200;  // essayer 9600 si le modem ne répond pas
const int  MODEM_POWER_PIN  = -1;   // broche qui alimente le modem (-1 = aucune)
const int  MODEM_PWRKEY_PIN = -1;   // broche PWRKEY (-1 = aucune)
const bool PWRKEY_ACTIVE_HIGH = true;

HardwareSerial SerialAT(1);

void setup() {
  Serial.begin(115200);
  if (MODEM_POWER_PIN >= 0) { pinMode(MODEM_POWER_PIN, OUTPUT); digitalWrite(MODEM_POWER_PIN, HIGH); delay(500); }
  if (MODEM_PWRKEY_PIN >= 0) {
    pinMode(MODEM_PWRKEY_PIN, OUTPUT);
    digitalWrite(MODEM_PWRKEY_PIN, PWRKEY_ACTIVE_HIGH ? LOW : HIGH);
    delay(100);
    digitalWrite(MODEM_PWRKEY_PIN, PWRKEY_ACTIVE_HIGH ? HIGH : LOW);
    delay(1200);
    digitalWrite(MODEM_PWRKEY_PIN, PWRKEY_ACTIVE_HIGH ? LOW : HIGH);
  }
  SerialAT.begin(MODEM_BAUD, SERIAL_8N1, MODEM_RX, MODEM_TX);
  delay(3000);
  Serial.println("Diagnostic modem : tapez AT puis Entree (voir les etapes en haut du fichier).");
}

void loop() {
  while (Serial.available()) SerialAT.write(Serial.read());
  while (SerialAT.available()) Serial.write(SerialAT.read());
}
