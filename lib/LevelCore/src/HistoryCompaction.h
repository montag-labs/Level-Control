#ifndef HISTORY_COMPACTION_H
#define HISTORY_COMPACTION_H

#include <stddef.h>
#include <stdint.h>

// Verlauf mit abnehmender Aufloesung: Je aelter ein Messpunkt, desto mehr Punkte werden zu einem Mittelwert
// zusammengefasst. Die Zeitstempel muessen aufsteigend sortiert sein.
namespace HistoryCompaction {

struct Point {
    uint32_t ts;  // Unix-Zeit in Sekunden
    float value;  // Fuellstand in Prozent
};

constexpr uint32_t kDaySec = 24UL * 3600UL;
constexpr uint32_t kFineSec = 7UL * kDaySec;       // bis hierher bleibt jeder Messpunkt (alle 15 min)
constexpr uint32_t kMediumSec = 30UL * kDaySec;    // bis hierher Stundenwerte
constexpr uint32_t kMediumBucketSec = 3600UL;
constexpr uint32_t kCoarseBucketSec = 6UL * 3600UL;  // danach Werte je 6 Stunden
constexpr uint32_t kRetentionSec = 365UL * kDaySec;

// Laenge der Zusammenfassung fuer einen Punkt dieses Alters; 0 = nicht zusammenfassen.
inline uint32_t bucketLengthSec(uint32_t ageSec) {
    if (ageSec <= kFineSec) return 0;
    return ageSec <= kMediumSec ? kMediumBucketSec : kCoarseBucketSec;
}

// Entfernt zu alte Punkte und fasst aeltere zusammen (in place). Liefert die neue Anzahl.
inline size_t compact(Point* points, size_t count, uint32_t now) {
    size_t first = 0;
    while (first < count && now > points[first].ts && now - points[first].ts > kRetentionSec) {
        first++;
    }

    size_t out = 0;
    size_t i = first;
    while (i < count) {
        const uint32_t age = now > points[i].ts ? now - points[i].ts : 0;
        const uint32_t length = bucketLengthSec(age);
        if (length == 0) {
            points[out++] = points[i++];
            continue;
        }

        const uint32_t bucket = points[i].ts / length;
        double valueSum = 0.0;
        uint64_t tsSum = 0;
        size_t n = 0;
        while (i < count) {
            const uint32_t a = now > points[i].ts ? now - points[i].ts : 0;
            if (bucketLengthSec(a) != length || points[i].ts / length != bucket) break;
            valueSum += points[i].value;
            tsSum += points[i].ts;
            n++;
            i++;
        }
        Point merged;
        merged.ts = static_cast<uint32_t>(tsSum / n);
        merged.value = static_cast<float>(valueSum / static_cast<double>(n));
        points[out++] = merged;
    }
    return out;
}

}  // namespace HistoryCompaction

#endif  // HISTORY_COMPACTION_H
