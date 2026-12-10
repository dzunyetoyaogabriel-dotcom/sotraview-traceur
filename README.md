# SOTRAVIEW — boîtier traceur GPS (prototype physique)

Boîtier embarqué qui **lit la position GPS d'un bus et l'envoie en temps réel** à l'application SOTRAVIEW (dépôt `sotraview-app`), pour que les usagers voient le bus bouger sur la carte. Projet **HackEPO 2026**.

## Principe

```
 Antenne GPS ─▶ NEO-6M ─(UART)─▶ ESP32 ─▶ Wi-Fi (partage de connexion d'un téléphone)
                                        └─▶ Modem SIM800L (carte SIM, 2G/GPRS)
                                                    │  HTTPS (JSON)
                                                    ▼
                               https://<appli>/api/ingest  ──▶  base de données  ──▶  carte de l'appli
```

Le boîtier essaie les voies activées (Wi-Fi, modem) et prend la première qui marche. Si l'envoi échoue deux fois de suite, il bascule sur l'autre voie ; après 6 échecs de suite, il redémarre.

## Matériel

| Élément                                                                    | Rôle                                                |
| -------------------------------------------------------------------------- | --------------------------------------------------- |
| Carte **ESP32 Dev Module**                                                 | Microcontrôleur (Wi-Fi intégré)                     |
| Module GPS **NEO-6M** + antenne                                            | Position, vitesse, cap                              |
| Modem **SIM800L** + carte SIM                                              | Envoi par réseau mobile quand il n'y a pas de Wi-Fi |
| Batteries Li-ion (2 × 1200 mAh en parallèle) + module de charge/protection | Alimentation autonome                               |
| Convertisseur (buck-boost XL6009 + LM2596S)                                | Adapter la tension à 5 V                            |
| Condensateur 1000 µF                                                       | Absorber les pointes de courant du modem            |
| LED de la carte (GPIO 2)                                                   | Voyant d'état                                       |

## Branchements (réglables dans `config.h`)

| Signal              | Broche ESP32                |
| ------------------- | --------------------------- |
| TX du GPS → ESP32   | GPIO 16 (RX2)               |
| RX du GPS ← ESP32   | GPIO 17 (TX2)               |
| TX du modem → ESP32 | GPIO 26                     |
| RX du modem ← ESP32 | GPIO 27                     |
| LED d'état          | GPIO 2                      |
| Masses (GND)        | communes à tous les modules |

Points d'attention sur l'alimentation (voir `docs/`) :

- Le SIM800L demande **3,4 à 4,4 V** et des pointes jusqu'à **2 A** : ne jamais l'alimenter par la broche 3,3 V de l'ESP32, et prévoir le condensateur de 1000 µF.
- Ne jamais mettre deux cellules **en série** sur le module ; en **parallèle**, elles doivent avoir la même tension (± 0,1 V) avant d'être reliées.
- Ne jamais brancher l'USB de l'ordinateur et une alimentation 5 V externe sur le même rail 5 V en même temps.
- L'antenne GPS doit voir le ciel (à l'extérieur ou contre un pare-brise, sans vitre teintée).

## Installation du firmware

1. Installer l'**Arduino IDE** et, dans le gestionnaire de cartes, le support **ESP32**. Choisir la carte _ESP32 Dev Module_.
2. Installer les bibliothèques : **TinyGPSPlus** ; et, pour le modem, **TinyGSM** et **ArduinoHttpClient**.
3. Ouvrir `firmware/esp32-tracker/esp32-tracker.ino`, puis **modifier uniquement `config.h`** :
   - `DEVICE_ID` et `TOKEN` : identifiant et jeton secret du bus (le jeton s'obtient à la création du bus dans la base, voir `docs/checklist-essais.md`) ;
   - `HOST` : adresse de l'appli déployée ;
   - `WIFI_SSID` / `WIFI_PASS` pour la voie Wi-Fi ; `APN` pour la voie modem ;
   - `SEND_MS` : intervalle d'envoi (le serveur ignore les positions plus rapprochées que **2 s**).
4. Téléverser. En cas d'échec de connexion : maintenir le bouton **BOOT** pendant `Connecting....`, et débrancher les fils GPS/modem pendant le téléversement.

## Voyant (LED)

| Signal                               | Signification                                   |
| ------------------------------------ | ----------------------------------------------- |
| 1 clignotement long                  | Position envoyée                                |
| 1 clignotement bref                  | Pas de position GPS (aller dehors, ciel dégagé) |
| 3 clignotements rapides              | Échec d'envoi                                   |
| 5 clignotements rapides au démarrage | Aucune voie réseau n'a marché                   |

## Interface avec l'appli

Le boîtier envoie une requête HTTPS à `/api/ingest` avec l'identifiant et le jeton du bus, la latitude, la longitude, la vitesse et le cap. Le serveur vérifie le jeton (stocké haché), refuse les positions hors zone, et limite à une position toutes les 2 s par bus. Un bus est affiché « en ligne » si sa dernière position a moins de 3 minutes.

## Outils de test

| Dossier / fichier            | Rôle                                                                                                                                                           |
| ---------------------------- | -------------------------------------------------------------------------------------------------------------------------------------------------------------- |
| `firmware/modem-autotest/`   | Test automatique du modem (≈ 2 min, résumé à la fin du moniteur série)                                                                                         |
| `firmware/modem-diagnostic/` | Diagnostic manuel du modem par commandes AT                                                                                                                    |
| `tools/simulate-tracker.mjs` | Simule un bus : envoie de fausses positions pour tester la chaîne sans matériel (`node tools/simulate-tracker.mjs --device BUS-01 --token LE_JETON --line L1`) |
| `docs/checklist-essais.md`   | Procédure complète des essais (base de données → boîtier → appli)                                                                                              |

## Documents

- `docs/cahier-des-charges-boitier.docx` : cahier des charges du boîtier (dimensions, contraintes, fonctions)
- `docs/guide-comprendre-et-monter.docx` : guide pas à pas pour comprendre et monter le boîtier
- `docs/fiche-de-mesures.docx` : fiche de relevés de mesures (tensions, courants)

## État du prototype

- ✅ Lecture GPS (NEO-6M) : le module capte les satellites à l'extérieur.
- ✅ Envoi des positions par Wi-Fi vers l'appli : le bus apparaît sur la carte.
- ✅ Voie modem SIM800L : Envoi des positions donnée mobile 2G vers l'appli
- ✅ Alimentation autonome par batteries
- ✅ Boîtier de protection (impression 3D) : réalisé à partir des dimensions du cahier des charges.

## Équipe et licence

Projet HackEPO 2026 — équipe SOTRAVIEW, Ouagadougou (Burkina Faso). Licence MIT (voir `LICENSE`).
