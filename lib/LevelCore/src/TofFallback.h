#ifndef TOF_FALLBACK_H
#define TOF_FALLBACK_H

#include <stddef.h>
#include <stdint.h>

#include <algorithm>

// Ersatzwert, wenn ein Messzyklus des VL53L1X keine gueltige Einzelmessung hat: Werte mit "Signal zu
// schwach" (Status 2) liegen im Behaelter nur wenige Millimeter neben den gueltigen.
namespace TofFallback {

constexpr uint8_t kSignalFailStatus = 2;
constexpr int kMinSamples = 3;
constexpr int kToleranceMm = 25;  // Abstand zum letzten gueltigen Messwert
constexpr int kMaxSamples = 8;

// true, wenn der Wert als Ersatz in Frage kommt. referenceMm = letzter Zyklus mit gueltigen Werten, 0 = keiner.
inline bool isPlausible(uint8_t status, uint16_t distanceMm, uint16_t referenceMm) {
    if (referenceMm == 0 || status != kSignalFailStatus || distanceMm < 40 || distanceMm >= 4000) {
        return false;
    }
    const int delta = static_cast<int>(distanceMm) - static_cast<int>(referenceMm);
    return delta >= -kToleranceMm && delta <= kToleranceMm;
}

// Median der plausiblen Werte (sortiert das Array), 0 = zu wenige.
inline uint16_t median(uint16_t* plausibleMm, int count) {
    if (count < kMinSamples) {
        return 0;
    }
    std::sort(plausibleMm, plausibleMm + count);
    return plausibleMm[count / 2];
}

}  // namespace TofFallback

#endif  // TOF_FALLBACK_H
