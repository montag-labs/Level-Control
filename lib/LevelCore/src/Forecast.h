#ifndef FORECAST_H
#define FORECAST_H

#include <math.h>
#include <stddef.h>
#include <stdint.h>

#include "HistoryCompaction.h"

// Prognose "Nachfuellen am". Gleiche Rechnung wie ui/src/forecast.js (dort fuer die Anzeige im Dashboard);
// Aenderungen immer an beiden Stellen machen.
namespace Forecast {

using HistoryCompaction::Point;

constexpr float kRefillJump = 12.0f;       // Sprung nach oben = nachgefuellt
constexpr float kStepMin = 4.0f;           // kleinste Stufe einer Regeneration in Prozentpunkten
constexpr uint32_t kDaySec = 86400UL;
constexpr uint32_t kPlateauSec = 12UL * 3600UL;
constexpr uint32_t kMergeSec = 24UL * 3600UL;
constexpr uint32_t kLookbackSec = 90UL * kDaySec;
constexpr size_t kMaxSteps = 5;            // vier Zyklen
constexpr size_t kPlateauPoints = 64;      // 12 h bei 15 min Abstand sind hoechstens 49 Punkte

struct Step {
    uint32_t ts;
    float before;
    float size;
    float drop;  // groesster Einzelsprung
};

struct Result {
    bool valid;
    double dateSec;  // Unix-Zeit, zu der die Schwelle erreicht wird
};

// Median der bis zu 12 h vor (step = -1) bzw. ab (step = 1) Index i.
inline float plateau(const Point* points, size_t count, size_t i, int step) {
    float values[kPlateauPoints];
    size_t n = 0;
    for (ptrdiff_t j = static_cast<ptrdiff_t>(i); j >= 0 && j < static_cast<ptrdiff_t>(count) && n < kPlateauPoints;
         j += step) {
        const uint32_t a = points[j].ts;
        const uint32_t b = points[i].ts;
        if (n > 0 && (a > b ? a - b : b - a) > kPlateauSec) break;
        // sortiert einfuegen
        size_t pos = n++;
        while (pos > 0 && values[pos - 1] > points[j].value) {
            values[pos] = values[pos - 1];
            pos--;
        }
        values[pos] = points[j].value;
    }
    if (n == 0) return 0.0f;
    return n % 2 ? values[n / 2] : (values[n / 2 - 1] + values[n / 2]) / 2.0f;
}

// Stufen nach unten; behaelt die letzten kMaxSteps. Liefert deren Anzahl.
inline size_t findSteps(const Point* points, size_t count, Step (&steps)[kMaxSteps]) {
    size_t n = 0;
    for (size_t i = 1; i < count; i++) {
        if (points[i].value >= points[i - 1].value) continue;
        const float before = plateau(points, count, i - 1, -1);
        const float size = before - plateau(points, count, i, 1);
        if (size < kStepMin) continue;
        const float drop = points[i - 1].value - points[i].value;
        const Step found = {points[i].ts, before, size, drop};
        if (n > 0 && points[i].ts - steps[n - 1].ts < kMergeSec) {
            if (drop > steps[n - 1].drop) steps[n - 1] = found;
            continue;
        }
        if (n == kMaxSteps) {
            for (size_t k = 1; k < kMaxSteps; k++) steps[k - 1] = steps[k];
            n--;
        }
        steps[n++] = found;
    }
    return n;
}

inline Result linear(const Point* points, size_t count, float percent, float threshold, double now) {
    const Result none = {false, 0.0};
    const Point& end = points[count - 1];
    size_t first = 0;
    while (first < count - 1 && end.ts - points[first].ts > 21UL * kDaySec) first++;
    const double spanDays = static_cast<double>(end.ts - points[first].ts) / kDaySec;
    if (spanDays < 2.0) return none;
    const double ratePerDay = (points[first].value - end.value) / spanDays;
    if (ratePerDay < 0.05) return none;
    double days = floor((percent - threshold) / ratePerDay + 0.5);
    if (days < 0.0) days = 0.0;
    const Result result = {true, now + days * kDaySec};
    return result;
}

// points aufsteigend nach Zeit. valid = false, wenn die Daten nicht reichen.
inline Result compute(const Point* points, size_t count, float percent, float threshold, uint32_t now) {
    const Result none = {false, 0.0};
    if (count < 2 || !isfinite(percent)) return none;
    if (percent <= threshold) {
        const Result reached = {true, static_cast<double>(now)};
        return reached;
    }

    size_t start = count - 1;
    while (start > 0 && points[start].value - points[start - 1].value <= kRefillJump) start--;
    const Point* segment = points + start;
    const size_t length = count - start;

    size_t from = 0;
    while (from < length - 1 && segment[length - 1].ts - segment[from].ts > kLookbackSec) from++;

    Step steps[kMaxSteps];
    const size_t n = findSteps(segment + from, length - from, steps);
    if (n >= 2) {
        const Step& first = steps[0];
        const Step& last = steps[n - 1];
        const double cycles = static_cast<double>(n - 1);
        const double perCycle = (first.before - last.before) / cycles;
        const double interval = (last.ts - first.ts) / cycles;
        if (perCycle > 0.0) {
            const double needed = ceil((percent - threshold) / perCycle);
            // Ist die naechste Regeneration ueberfaellig, zaehlt sie ab jetzt, nicht aus der Vergangenheit.
            double next = last.ts + interval;
            if (next < now) next = now;
            const Result result = {true, next + (needed - 1.0) * interval};
            return result;
        }
    }
    return linear(segment, length, percent, threshold, now);
}

// Ganze Tage bis zum Termin, nie negativ.
inline long daysUntil(double dateSec, uint32_t now) {
    const double days = floor((dateSec - now) / kDaySec + 0.5);
    return days > 0.0 ? static_cast<long>(days) : 0L;
}

}  // namespace Forecast

#endif  // FORECAST_H
