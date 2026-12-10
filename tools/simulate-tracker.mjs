#!/usr/bin/env node
/**
 * Simule un boîtier GPS : fait rouler un bus virtuel le long d'une ligne et
 * envoie ses positions à l'appli, exactement comme le vrai boîtier le fera.
 * Sert à vérifier toute la chaîne (réception -> base -> carte) SANS matériel.
 *
 * Utilisation (Node 18+) :
 *   node tools/simulate-tracker.mjs --device BUS-01 --token LE_JETON --line L1
 *
 * Options :
 *   --url       adresse d'envoi (défaut : l'appli déployée)
 *   --speed     vitesse en km/h (défaut 25)
 *   --interval  secondes entre deux envois (défaut 5)
 *   --once      envoie une seule position puis s'arrête (test rapide)
 */

const args = Object.fromEntries(
  process.argv.slice(2).reduce((acc, a, i, all) => {
    if (a.startsWith("--")) acc.push([a.slice(2), all[i + 1] && !all[i + 1].startsWith("--") ? all[i + 1] : true]);
    return acc;
  }, []),
);

const URL_INGEST = args.url || "https://tanstack-start-ts.dzunyetoyaogabriel.workers.dev/api/ingest";
const SUPABASE_URL = args["supabase-url"] || "https://iggrqzpsurokhbpbwptt.supabase.co";
const SUPABASE_KEY = args["supabase-key"] || "sb_publishable_4_x_qKPsf5V_xX1BRDepyA_Ch9z-p12";
const device = args.device;
const token = args.token;
const line = args.line;
const speed = Number(args.speed || 25);
const interval = Number(args.interval || 5);

if (!device || !token || !line) {
  console.error("Il manque --device, --token ou --line.\nExemple : node tools/simulate-tracker.mjs --device BUS-01 --token xxxx --line L1");
  process.exit(1);
}

const rad = (d) => (d * Math.PI) / 180;
function km(a, b) {
  const h = Math.sin(rad(b[0] - a[0]) / 2) ** 2 + Math.cos(rad(a[0])) * Math.cos(rad(b[0])) * Math.sin(rad(b[1] - a[1]) / 2) ** 2;
  return 2 * 6371 * Math.asin(Math.sqrt(h));
}
function bearing(a, b) {
  const y = Math.sin(rad(b[1] - a[1])) * Math.cos(rad(b[0]));
  const x = Math.cos(rad(a[0])) * Math.sin(rad(b[0])) - Math.sin(rad(a[0])) * Math.cos(rad(b[0])) * Math.cos(rad(b[1] - a[1]));
  return ((Math.atan2(y, x) * 180) / Math.PI + 360) % 360;
}

const res = await fetch(`${SUPABASE_URL}/rest/v1/bus_lines?code=eq.${encodeURIComponent(line)}&select=code,shape`, {
  headers: { apikey: SUPABASE_KEY },
});
const rows = await res.json();
const shape = rows?.[0]?.shape;
if (!Array.isArray(shape) || shape.length < 2) {
  console.error(`Ligne "${line}" introuvable ou sans tracé. Lignes disponibles : voir la table bus_lines.`);
  process.exit(1);
}

const cums = [0];
for (let i = 1; i < shape.length; i++) cums.push(cums[i - 1] + km(shape[i - 1], shape[i]));
const total = cums[cums.length - 1];

function at(distance) {
  const d = distance % total;
  let i = 1;
  while (i < cums.length - 1 && cums[i] < d) i++;
  const a = shape[i - 1];
  const b = shape[i];
  const span = cums[i] - cums[i - 1] || 1;
  const t = (d - cums[i - 1]) / span;
  return { lat: a[0] + (b[0] - a[0]) * t, lng: a[1] + (b[1] - a[1]) * t, heading: bearing(a, b) };
}

console.log(`Bus virtuel ${device} sur la ligne ${line} (${total.toFixed(1)} km), ${speed} km/h, un envoi toutes les ${interval} s. Ctrl+C pour arrêter.`);

let travelled = 0;
for (;;) {
  const p = at(travelled);
  const body = { device_id: device, token, lat: p.lat, lng: p.lng, speed_kmh: speed, heading: p.heading };
  try {
    const r = await fetch(URL_INGEST, { method: "POST", headers: { "Content-Type": "application/json" }, body: JSON.stringify(body) });
    console.log(`${new Date().toLocaleTimeString()}  ${p.lat.toFixed(5)}, ${p.lng.toFixed(5)}  ->  ${r.status} ${await r.text()}`);
  } catch (e) {
    console.log("Envoi impossible :", e.message);
  }
  if (args.once) break;
  travelled += (speed * interval) / 3600;
  await new Promise((ok) => setTimeout(ok, interval * 1000));
}
