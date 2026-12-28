// Tests der Prognose (ui/src/forecast.js): node scripts/test-forecast.mjs
import assert from 'node:assert/strict';
import { computeForecast, findSteps } from '../ui/src/forecast.js';

const DAY = 86400000;
const T0 = Date.UTC(2026, 0, 1);
// Verlauf im 15-Minuten-Raster aus einer Funktion (Tage -> Prozent)
const series = (days, level) =>
  Array.from({ length: days * 96 + 1 }, (_, i) => ({ ts: T0 + (i * DAY) / 96, value: level(i / 96) }));
// alle 10 Tage (ab Tag 2) eine Regeneration mit 10 Punkten, dazu etwas Rauschen
const stairs = (d) => 95 - 10 * Math.max(0, Math.floor((d - 2) / 10) + 1) + 0.2 * Math.sin(d * 40);
// 6-Stunden-Mittel wie im verdichteten Verlauf
const bucket = (points) => {
  const map = new Map();
  for (const p of points) {
    const key = Math.floor(p.ts / (DAY / 4));
    map.set(key, [...(map.get(key) || []), p]);
  }
  return [...map.values()].map((list) => ({
    ts: list.reduce((s, p) => s + p.ts, 0) / list.length,
    value: list.reduce((s, p) => s + p.value, 0) / list.length,
  }));
};

const check = (name, fn) => {
  fn();
  console.log(`Prognose OK: ${name}`);
};

check('Stufen werden erkannt, auch nach dem Verdichten', () => {
  const fine = series(17, stairs);
  for (const points of [fine, bucket(fine)]) {
    const steps = findSteps(points);
    assert.equal(steps.length, 2);
    assert.ok(steps.every((s) => Math.abs(s.size - 10) < 1));
  }
});

check('Verbrauch je Regeneration bestimmt Termin', () => {
  const points = series(17, stairs);
  const now = points.at(-1).ts;
  // 75 % -> 35,5 %: vier weitere Regenerationen an Tag 22, 32, 42, 52
  const result = computeForecast(points, 75, 35.5, now);
  assert.ok(Math.abs((result.dateMs - T0) / DAY - 52) < 0.1, String((result.dateMs - T0) / DAY));
  assert.equal(result.days, 35);
});

check('ueberfaellige Regeneration zaehlt ab jetzt', () => {
  const points = series(17, stairs);
  const now = T0 + 30 * DAY;
  assert.equal(computeForecast(points, 75, 35.5, now).days, 30);
});

check('Ausschlag nach oben oder unten ist keine Regeneration', () => {
  for (const offset of [8, -8]) {
    const points = series(10, (d) => (d > 5 && d < 5.03 ? 70 + offset : 70));
    assert.equal(findSteps(points).length, 0);
  }
});

check('nach dem Nachfuellen und bei gleichmaessigem Verbrauch linear', () => {
  const refilled = series(20, (d) => (d < 15 ? stairs(d) : 95 - (d - 15)));
  const result = computeForecast(refilled, 90, 30, refilled.at(-1).ts);
  assert.equal(result.days, 60);
  const linear = series(30, (d) => 90 - d);
  assert.equal(findSteps(linear).length, 0);
  assert.equal(computeForecast(linear, 60, 30, linear.at(-1).ts).days, 30);
});

check('zu wenig Daten und Schwelle erreicht', () => {
  assert.equal(computeForecast([], 50, 30), null);
  assert.equal(computeForecast(series(1, () => 50), 50, 30), null);
  assert.equal(computeForecast(series(1, () => 20), 20, 30).days, 0);
});
