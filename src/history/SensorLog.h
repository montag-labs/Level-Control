#ifndef SENSOR_LOG_H
#define SENSOR_LOG_H

#include <stddef.h>
#include <stdint.h>

/**
 * Diagnose-Aufzeichnung der Lasermessung als CSV im LittleFS, abrufbar unter /sensorlog.csv
 * (aeltere Daten unter /sensorlog-alt.csv). Jede Zeile fasst alle Messzyklen eines Zeitfensters zusammen.
 *
 * Firmware-Updates erhalten die Dateien, ein Web-UI-Upload ersetzt die Partition und loescht sie.
 * Alle Aufrufe kommen aus dem Hauptloop.
 */
class SensorLog {
public:
    static SensorLog& getInstance();

    // Nach dem LittleFS-Mount aufrufen; schreibt eine Startzeile mit dem Reset-Grund.
    void init();

    // Je Einzelmessung, die der Sensor geliefert hat (auch ungueltige).
    void addSample(uint16_t distanceMm, uint8_t status, float signalMcps, float ambientMcps);

    // Je Messzyklus; valid = false entspricht der Anzeige "Sensorfehler". fallback = Wert stammt aus
    // schwachen Einzelmessungen (Spalte "Ersatz"); er zaehlt in Median/Min/Max mit.
    // water = Wasserebene erreicht (Spalte "Wasser"), zaehlt dann nicht als "Ersatz".
    // Heap_frei/Heap_min/Heap_Block (Byte) am Fensterende dienen der Suche nach Speicherlecks.
    void addCycle(bool valid, bool fallback, float medianMm, int roiSize, int roiShift, int distanceMode, int timingBudgetMs,
                  bool water = false);

    // Schreibt eine Zeile, sobald das Zeitfenster abgelaufen ist.
    void tick();

private:
    SensorLog() = default;
    void writeLine(const char* line);
    void rotate();
    void rotateIfHeaderChanged();
    void resetWindow();

    static constexpr unsigned long kFirstWindowMs = 60UL * 1000UL;
    static constexpr unsigned long kWindowMs = 5UL * 60UL * 1000UL;
    static constexpr size_t kMaxFileBytes = 150 * 1024;  // zwei Dateien, zusammen rund 2 Wochen
    static constexpr size_t kMinFreeBytes = 32 * 1024;
    static constexpr int kMaxCycles = 128;

    bool initialized_ = false;
    unsigned long windowStartMs_ = 0;
    unsigned long windowMs_ = kFirstWindowMs;

    uint16_t medians_[kMaxCycles] = {};
    int medianCount_ = 0;
    uint32_t cycles_ = 0;
    uint32_t errorCycles_ = 0;
    uint32_t fallbackCycles_ = 0;
    uint32_t waterCycles_ = 0;
    uint32_t samples_ = 0;
    uint32_t validSamples_ = 0;
    uint32_t signalFailSamples_ = 0;  // Status 2
    uint32_t signalFailSumMm_ = 0;
    float signalSum_ = 0.0f;
    float ambientSum_ = 0.0f;
    int roiSize_ = 0;
    int roiShift_ = 0;
    int distanceMode_ = 0;
    int timingBudgetMs_ = 0;
};

#endif // SENSOR_LOG_H
