// SOTRAVIEW — réglages du boîtier. C'EST LE SEUL FICHIER À MODIFIER.
// (esp32-tracker.ino ne se modifie pas.)
#pragma once

// ===================== 1. IDENTITÉ DU BUS (obligatoire) =====================
#define DEVICE_ID   "BUS-02"              // le même que dans create_bus_device()
#define TOKEN       "COLLER_LE_JETON"     // le jeton secret de ce bus (64 caractères)
#define HOST        "tanstack-start-ts.dzunyetoyaogabriel.workers.dev"
#define PATH        "/api/ingest"
#define SEND_MS     10000UL               // un envoi toutes les 10 secondes

// Test sans GPS, à l'intérieur : 1 = envoie un point fixe. TOUJOURS 0 pour un vrai bus !
#define FAKE_POSITION 0
#define FAKE_LAT      12.3714
#define FAKE_LNG      (-1.5197)

// ===================== 2. LES DEUX VOIES D'ENVOI =====================
// Le boîtier essaie les voies activées et prend la première qui marche. Si
// l'envoi échoue deux fois de suite, il bascule tout seul sur l'autre voie.
#define ENABLE_WIFI   1      // partage de connexion d'un téléphone (2,4 GHz)
#define ENABLE_MODEM  1      // carte SIM (modem SIM800L, SIM7600…)
#define PREFER_WIFI   1      // 1 = essayer le Wi-Fi d'abord, 0 = le modem d'abord

// ---- Voie Wi-Fi ----
#define WIFI_SSID   "NOM_DU_PARTAGE"
#define WIFI_PASS   "MOT_DE_PASSE"

// ---- Voie modem ----
#define MODEM_MODEL  800     // 800 = SIM800L/SIM800C, 808 = SIM808, 7600 = SIM7600/A7670
#define APN          "internet"   // à demander à l'opérateur de la SIM
#define APN_USER     ""
#define APN_PASS     ""
// Adresse utilisée par le MODEM. Par défaut : la même que HOST, en HTTPS.
// Si le test montre que le SIM800L ne sait pas faire de HTTPS, mettre ici
// l'adresse d'un domaine personnel sur Cloudflare et MODEM_HTTPS à 0.
#define MODEM_HOST   HOST
#define MODEM_HTTPS  1
#define SEND_METHOD  0       // 0 = bibliothèque TinyGSM (POST), 1 = HTTP du modem par AT (SIM7600/A7670 seulement)

// ===================== 3. BRANCHEMENTS (changer seulement si le câblage diffère) =====================
#define MODEM_RX     26      // broche ESP32 reliée au TX du modem
#define MODEM_TX     27      // broche ESP32 reliée au RX du modem
#define MODEM_BAUD   9600    // SIM800L : 9600 ; SIM7600 : 115200
#define MODEM_POWER_PIN   (-1)  // broche qui alimente le modem (-1 = aucune)
#define MODEM_PWRKEY_PIN  (-1)  // broche PWRKEY (-1 = aucune)
#define PWRKEY_ACTIVE_HIGH 1
#define GPS_RX       16      // broche ESP32 reliée au TX du NEO-6M
#define GPS_TX       17      // broche ESP32 reliée au RX du NEO-6M
#define LED_PIN      2       // LED de la carte ESP32
