#ifndef WATER_LEVEL_H
#define WATER_LEVEL_H

#include <stdint.h>

// Wasserebene im Behaelter: Darueber liegt trockenes, gut messbares Salz. Ist das Salz bis zum Wasser
// verbraucht, gilt "nachfuellen"; die Messung auf Wasser ist schwach (Status 2) und kaum aussagekraeftig.
namespace WaterLevel {

constexpr float kToleranceMm = 8.0f;     // so weit oberhalb der Wasserebene gilt sie schon als erreicht
constexpr float kWeakBelowMm = 60.0f;    // schwache Werte weiter unterhalb sind unplausibel
constexpr float kRefillMarginCm = 1.0f;  // Nachfuellschwelle mindestens so weit ueber dem Wasser

// Abstand Sensor -> Wasserebene. waterCm ist die tatsaechliche Hoehe ueber dem Behaelterboden, 0 = nicht eingestellt
// (Rueckgabe 0). Der Offset gehoert nicht dazu: Er verschiebt nur die Fuellstandsanzeige.
inline float distanceMm(float heightCm, float waterCm) {
    if (!(waterCm > 0.0f) || waterCm >= heightCm) {
        return 0.0f;
    }
    return (heightCm - waterCm) * 10.0f;
}

// Fuellstand in der Anzeige (Hoehe + Offset - Abstand), wenn die Wasserebene erreicht ist.
inline float displayLevelCm(float offsetCm, float waterCm) {
    return waterCm + offsetCm;
}

inline bool isReached(float measuredMm, float waterDistanceMm) {
    return waterDistanceMm > 0.0f && measuredMm >= waterDistanceMm - kToleranceMm;
}

// Schwacher Einzelwert, der fuer die Wasserebene spricht (braucht keinen frueheren Messwert).
inline bool isWeakWaterSample(uint8_t status, uint16_t measuredMm, float waterDistanceMm) {
    return status == 2 && measuredMm < 4000 && isReached(measuredMm, waterDistanceMm)
        && measuredMm <= waterDistanceMm + kWeakBelowMm;
}

// Schwelle fuer "nachfuellen" in Prozent: die eingestellte, aber nie unterhalb der Wasserebene.
inline float refillPercent(float configuredPercent, float heightCm, float offsetCm, float waterCm) {
    if (!(waterCm > 0.0f) || !(heightCm > 0.0f) || waterCm >= heightCm) {
        return configuredPercent;
    }
    const float waterPercent = (displayLevelCm(offsetCm, waterCm) + kRefillMarginCm) / heightCm * 100.0f;
    const float percent = waterPercent > configuredPercent ? waterPercent : configuredPercent;
    return percent > 100.0f ? 100.0f : percent;
}

}  // namespace WaterLevel

#endif  // WATER_LEVEL_H
