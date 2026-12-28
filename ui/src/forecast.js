// Prognose "reicht noch": Enthaerter verbrauchen das Salz in Stufen (je Regeneration), nicht gleichmaessig.
// Sind seit der letzten Nachfuellung mindestens zwei Stufen erkennbar, zaehlt der Verbrauch je Regeneration und
// ihr Abstand. Sonst (z. B. kurz nach dem Nachfuellen) wird linear aus dem Verlauf hochgerechnet.
// Die Firmware rechnet dasselbe fuer Home Assistant (lib/LevelCore/src/Forecast.h): beide gemeinsam aendern.
// Punkte: { ts: Unix-ms, value: Prozent }, aufsteigend nach Zeit.

const DAY_MS = 86400000;
const HOUR_MS = 3600000;

// Nachfuellung = Sprung nach oben um mehr als so viele Prozentpunkte zwischen zwei Punkten (ein 25-kg-Sack hebt rund 18)
export const REFILL_JUMP = 12;

const STEP_MIN = 4;                    // kleinste Stufe in Prozentpunkten (Rauschen und Nachsacken bleiben darunter)
const PLATEAU_MS = 12 * HOUR_MS;       // Zeitraum, dessen Median das Niveau vor bzw. nach der Stufe bildet
const MERGE_MS = 24 * HOUR_MS;         // naeher beieinander liegende Funde sind dieselbe Regeneration
const LOOKBACK_MS = 90 * DAY_MS;
const MAX_CYCLES = 4;

function median(values) {
  const sorted = [...values].sort((a, b) => a - b);
  const mid = Math.floor(sorted.length / 2);
  return sorted.length % 2 ? sorted[mid] : (sorted[mid - 1] + sorted[mid]) / 2;
}

function sinceLastRefill(points) {
  let start = points.length - 1;
  while (start > 0 && points[start].value - points[start - 1].value <= REFILL_JUMP) start--;
  return points.slice(start);
}

// Niveau der bis zu 12 h vor (step = -1) bzw. ab (step = 1) Index i; mindestens ein Punkt, falls vorhanden.
function plateau(points, i, step) {
  const values = [];
  for (let j = i; j >= 0 && j < points.length; j += step) {
    if (values.length && Math.abs(points[j].ts - points[i].ts) > PLATEAU_MS) break;
    values.push(points[j].value);
  }
  return values.length ? median(values) : null;
}

// Stufen nach unten: { ts, before, size }
export function findSteps(points) {
  const found = [];
  for (let i = 1; i < points.length; i++) {
    if (points[i].value >= points[i - 1].value) continue;
    const before = plateau(points, i - 1, -1);
    const after = plateau(points, i, 1);
    const size = before - after;
    if (size < STEP_MIN) continue;
    // Innerhalb eines Fensters zaehlt der groesste Einzelsprung als Zeitpunkt der Regeneration.
    const drop = points[i - 1].value - points[i].value;
    const last = found[found.length - 1];
    if (last && points[i].ts - last.ts < MERGE_MS) {
      if (drop > last.drop) Object.assign(last, { ts: points[i].ts, before, size, drop });
    } else {
      found.push({ ts: points[i].ts, before, size, drop });
    }
  }
  return found.map(({ ts, before, size }) => ({ ts, before, size }));
}

function linearForecast(points, percent, threshold, now) {
  const end = points[points.length - 1];
  const recent = points.filter((point) => point.ts >= end.ts - 21 * DAY_MS);
  const first = recent[0];
  const spanDays = (end.ts - first.ts) / DAY_MS;
  if (spanDays < 2) return null;
  const ratePerDay = (first.value - end.value) / spanDays;
  if (ratePerDay < 0.05) return null;
  const days = Math.max(0, Math.round((percent - threshold) / ratePerDay));
  return { days, dateMs: now + days * DAY_MS };
}

// Ergebnis: null (zu wenig Daten) oder { days, dateMs }.
export function computeForecast(points, percent, threshold, now = Date.now()) {
  if (points.length < 2 || !Number.isFinite(percent)) return null;
  if (percent <= threshold) return { days: 0, dateMs: now };

  const segment = sinceLastRefill(points);
  const end = segment[segment.length - 1];
  const steps = findSteps(segment.filter((point) => point.ts >= end.ts - LOOKBACK_MS)).slice(-(MAX_CYCLES + 1));
  if (steps.length >= 2) {
    const first = steps[0];
    const last = steps[steps.length - 1];
    const cycles = steps.length - 1;
    const perCycle = (first.before - last.before) / cycles;
    const interval = (last.ts - first.ts) / cycles;
    if (perCycle > 0) {
      const count = Math.ceil((percent - threshold) / perCycle);
      // Ist die naechste Regeneration ueberfaellig, zaehlt sie ab jetzt, nicht aus der Vergangenheit.
      const next = Math.max(last.ts + interval, now);
      const dateMs = next + (count - 1) * interval;
      return { days: Math.max(0, Math.round((dateMs - now) / DAY_MS)), dateMs };
    }
  }
  return linearForecast(segment, percent, threshold, now);
}
