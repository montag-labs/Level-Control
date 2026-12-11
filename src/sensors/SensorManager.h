#ifndef SENSOR_MANAGER_H
#define SENSOR_MANAGER_H

#include <string>
#include <Wire.h>
#include <VL53L1X.h>
#include "ConfigStore.h"
#include "HardwareVariant.h"

class SensorManager {
public:
    // Diagnose: Rohdaten einer Einzelmessung des VL53L1X (auch ungueltige).
    struct TofSample {
        bool ready;          // false: kein Data-Ready bzw. Timeout, uebrige Werte ungueltig
        uint8_t status;      // VL53L1X::RangeStatus, 0 = gueltig
        uint16_t distanceMm;
        float signalMcps;    // Staerke des Nutzsignals
        float ambientMcps;   // Fremdlicht
    };
    static constexpr int kTofSampleCount = 5;

    // Kopiert die Einzelmessungen des letzten Messzyklus, Rueckgabe = Anzahl.
    int getTofSamples(TofSample (&out)[kTofSampleCount]);

    static SensorManager& getInstance();

    void init();
    void measure();

    // Gibt die Laser-Version als String zurück (z.B. "VL53L1X", "VL53L0X", "Unbekannt")
    std::string getLaserVersion();

    float getRawDistance() const { return rawDistance_; }
    float getDistanceCm() const { return distanceCm_; }
    float getDistancePercent() const { return distancePercent_; }
    unsigned int getLastPingUs() const { return lastPingUs_; }
    bool hasValidReading() const { return lastValid_; }

    void setBehaelterhoehe(float h) { behaelterhoehe_ = h; }
    void setOffset(float o) { offset_ = o; }
    void setWaterLevelCm(float cm) { waterLevelCm_ = cm; }
    // true: Der letzte gueltige Messwert liegt auf oder unter der Wasserebene.
    bool isWaterReached() const { return lastValid_ && waterReached_; }
    void setSampleIntervalSeconds(unsigned long seconds);
    void setSensorType(const std::string& type);
    void setTofRoiSize(int size) { tofRoiSize_ = size; }
    int getTofRoiSize() const { return tofRoiSize_; }
    void setTofRoiShift(int shift) { tofRoiShift_ = shift; }
    int getTofRoiShift() const { return tofRoiShift_; }
    void setTofDistanceMode(int mode) { tofDistanceMode_ = mode; }
    int getTofDistanceMode() const { return tofDistanceMode_; }
    void setTofTimingBudgetMs(int ms) { tofTimingBudgetMs_ = ms; }
    int getTofTimingBudgetMs() const { return tofTimingBudgetMs_; }
    float getBehaelterhoehe() const { return behaelterhoehe_; }
    float getOffset() const { return offset_; }
    unsigned long getSampleIntervalSeconds() const { return sampleIntervalMs_ / 1000UL; }
    unsigned long getSampleIntervalMs() const { return sampleIntervalMs_; }
    std::string getSensorType() const { return sensorType_; }

private:
    SensorManager();
    unsigned int ping();
    void initRcwl1670();
    void initVl53l1x();
    void measureRcwl1670();
    void measureVl53l1x();
    void updateLevel(float measuredDistanceCm);

    float rawDistance_ = 0.0;
    float distanceCm_ = 0.0;
    float distancePercent_ = 0.0;
    unsigned int lastPingUs_ = 0;
    bool lastValid_ = false;
    float behaelterhoehe_ = 95.0;
    float offset_ = 0.0;
    float waterLevelCm_ = 0.0f;
    bool waterReached_ = false;
    unsigned long sampleIntervalMs_ = 5000UL;
    // Fest durch die Hardware-Variante (Build) vorgegeben, siehe HardwareVariant.h
    std::string sensorType_ = HardwareVariant::kSensorType;
    int tofRoiSize_ = 16;
    int tofRoiShift_ = 0;
    int tofDistanceMode_ = 0;
    int tofTimingBudgetMs_ = 100;

    // Wird vom Webserver-Task gelesen, daher ueber tofSampleMux_ geschuetzt.
    TofSample tofSamples_[kTofSampleCount] = {};
    int tofSampleTotal_ = 0;
    portMUX_TYPE tofSampleMux_ = portMUX_INITIALIZER_UNLOCKED;

    // RCWL-1670 (ultrasonic) pins
    const int triggerPin_ = 4;
    const int echoPin_ = 5;

    // VL53L1X (ToF) pins
    static constexpr int kXshutPin = 1;
    // GPIO1 (interrupt output from VL53L1X) – reserved for future interrupt-driven reads
    static constexpr int kGpio1Pin = 2;
    static constexpr int kSdaPin = 3;
    static constexpr int kSclPin = 4;

    VL53L1X vl53l1x_;
    bool vl53l1xInitialized_ = false;

    // Selbstheilung: nach einem Reset kann der Sensor oder der I2C-Bus haengen (nur Power-Cycle half bisher).
    bool tryInitVl53l1x();
    void recoverI2cBus();
    int consecutiveInvalid_ = 0;
    // Letzter Messwert aus gueltigen Einzelmessungen, Bezug fuer den Ersatzwert (siehe TofFallback.h).
    uint16_t lastGoodMm_ = 0;
    unsigned long lastInitAttemptMs_ = 0;
};

#endif // SENSOR_MANAGER_H