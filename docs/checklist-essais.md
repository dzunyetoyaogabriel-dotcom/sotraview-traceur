# SOTRAVIEW — checklist du traceur GPS

Ce qui est prêt côté appli : réception `/api/ingest`, jetons hachés, anti-rafale, affichage des bus
réels sur `/direct` et `/carte`, page de contrôle `/traceur`.
Ce qui n'a PAS été testé : le firmware sur un vrai ESP32 + modem, et la chaîne complète sur la base
déployée (à faire avec les étapes ci-dessous).

## 1. Base de données (une seule fois)
Dans l'éditeur SQL du projet, vérifier que la réception est installée :

```sql
select proname from pg_proc
where proname in ('ingest_position','create_bus_device','purge_old_positions');
-- doit renvoyer 3 lignes ; sinon lancer supabase/migrations/20261016230000_gps_ingest.sql
```

Choisir la ligne que le bus va réellement suivre, puis créer le bus et son jeton :

```sql
select code, name from bus_lines order by code;
select * from create_bus_device('BUS-02', 'Bus démo SOTRAVIEW', 'CODE_DE_LA_LIGNE', false);
-- le jeton n'est affiché QU'UNE FOIS : le copier tout de suite
```

Important : `simulated` = false. Si le véhicule ne roule pas sur le tracé de la ligne choisie, il
s'affiche sur la carte mais sans temps d'arrivée (« hors tracé », seuil 250 m).

## 2. Déployer l'appli
Déployer cette version, puis ouvrir `https://<appli>/traceur` : le bus BUS-02 doit apparaître avec
« Aucune position reçue ».

## 3. Tester sans matériel (la commande `node tools/check-chain.mjs --device BUS-02 --token LE_JETON` fait tout cela d'un coup)
```
curl -X POST https://<appli>/api/ingest -H "Content-Type: application/json" \
  -d '{"device_id":"BUS-02","token":"LE_JETON","lat":12.3714,"lng":-1.5197,"speed_kmh":20,"heading":90}'
```
Réponse attendue : `{"ok":true,"stored":true}`. `401 unauthorized` = mauvais identifiant ou jeton.
Ensuite, un bus qui roule : `node tools/simulate-tracker.mjs --device BUS-02 --token LE_JETON --line CODE_DE_LA_LIGNE`.
Vérifier : `/traceur` passe « En ligne », `/direct` affiche « GPS il y a x s ».

## 4. Option : téléphone avec Traccar Client (abandonné comme plan de secours)
- Identifiant de l'appareil : `BUS-02~LE_JETON` (le `~` sépare l'identifiant et le jeton)
- URL du serveur : `https://<appli>/api/ingest`
- Fréquence : 10 secondes, précision élevée, économie de batterie désactivée pour l'application.

## 5. Le boîtier (ESP32 + GPS + Wi-Fi et/ou modem)
Dossiers (chaque programme Arduino dans SON dossier, sinon l'IDE les mélange) :
- `tools/esp32-tracker/` : le programme du boîtier. SEUL `config.h` se modifie
  (identifiant, jeton, Wi-Fi, APN).
- `tools/modem-autotest/` : test automatique du modem, avec résumé et décision à la fin.
- `tools/modem-diagnostic/` : outil manuel (taper les commandes AT soi-même), en dépannage.

Ordre :
1. `modem-autotest` (modem branché, SIM insérée) : lire le RÉSUMÉ.
2. `esp32-tracker`, `config.h` : `FAKE_POSITION 1` à l'intérieur, vérifier « En ligne » sur `/traceur`.
3. `FAKE_POSITION 0`, dehors, ciel dégagé, puis dans un bus.
Le boîtier essaie le Wi-Fi puis le modem (ou l'inverse avec `PREFER_WIFI 0`), et bascule
tout seul sur l'autre voie après 2 échecs d'envoi.

## 6. Le jour de l'audition
- 30 minutes avant : ouvrir `/traceur` (réveille aussi la base), vérifier « En ligne ».
- Plan de secours : vidéo de l'essai en bus, puis simulateur annoncé comme simulation.
- De temps en temps : `select purge_old_positions(7);` pour garder la table légère.
