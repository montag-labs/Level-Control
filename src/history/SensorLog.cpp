#include "SensorLog.h"
#include "CrashCapture.h"

#include <Arduino.h>
#include <LittleFS.h>
#include <esp_heap_caps.h>
#include <esp_system.h>
#include <time.h>

#include <algorithm>

namespace {
constexpr const char* kPath = "/sensorlog.csv";
constexpr const char* kOldPath = "/sensorlog-alt.csv";
constexpr const char* kHeader =
    "Zeit (UTC);Laufzeit_s;Zyklen;Fehlerzyklen;Median_mm;Min_mm;Max_mm;Einzelmessungen;Gueltig;"
    "Status2;Status2_Mittel_mm;Signal_MCPS;Fremdlicht_MCPS;ROI;Versatz;Modus;Messzeit_ms;Ersatz;Heap_frei;Heap_min;Heap_Block;Wasser;Ereignis";

// Leer, solange die Uhr noch nicht per NTP gestellt ist.
void formatTime(char* out, size_t size) {
    out[0] = '\0';
    const time_t now = time(nullptr);
    if (now <= 1000000000L) {
        return;
    }
    struct tm info;
    gmtime_r(&now, &info);
    strftime(out, size, "%d.%m.%Y %H:%M:%S", &info);
}

// Dezimalkomma fuer Excel mit deutschen Einstellungen.
void formatDecimal(char* out, size_t size, float value) {
    snprintf(out, size, "%.2f", value);
    for (char* c = out; *c != '\0'; ++c) {
        if (*c == '.') *c = ',';
    }
}
}  // namespace

SensorLog& SensorLog::getInstance() {
    static SensorLog instance;
    return instance;
}

void SensorLog::init() {
    initialized_ = true;
    resetWindow();
    windowMs_ = kFirstWindowMs;
    rotateIfHeaderChanged();

    char timeText[24];
    formatTime(timeText, sizeof(timeText));
    char crash[480];
    const bool crashed = CrashCapture::takeReport(crash, sizeof(crash));
    char line[580];
    snprintf(line, sizeof(line), "%s;%lu;;;;;;;;;;;;;;;;;;;;;Neustart (Grund %d)%s%s",
             timeText, millis() / 1000UL, static_cast<int>(esp_reset_reason()), crashed ? " " : "", crashed ? crash : "");
    writeLine(line);
}

void SensorLog::addSample(uint16_t distanceMm, uint8_t status, float signalMcps, float ambientMcps) {
    samples_++;
    signalSum_ += signalMcps;
    ambientSum_ += ambientMcps;
    if (status == 0) {
        validSamples_++;
    } else if (status == 2) {
        signalFailSamples_++;
        signalFailSumMm_ += distanceMm;
    }
}

void SensorLog::addCycle(bool valid, bool fallback, float medianMm, int roiSize, int roiShift, int distanceMode, int timingBudgetMs,
                         bool water) {
    cycles_++;
    if (fallback) fallbackCycles_++;
    if (water) waterCycles_++;
    roiSize_ = roiSize;
    roiShift_ = roiShift;
    distanceMode_ = distanceMode;
    timingBudgetMs_ = timingBudgetMs;
    if (!valid) {
        errorCycles_++;
    } else if (medianCount_ < kMaxCycles) {
        medians_[medianCount_++] = static_cast<uint16_t>(medianMm + 0.5f);
    }
}

void SensorLog::tick() {
    if (!initialized_ || millis() - windowStartMs_ < windowMs_) {
        return;
    }
    windowMs_ = kWindowMs;
    if (cycles_ == 0) {
        resetWindow();
        return;
    }

    char distance[24] = ";;";  // Median;Min;Max
    if (medianCount_ > 0) {
        std::sort(medians_, medians_ + medianCount_);
        snprintf(distance, sizeof(distance), "%u;%u;%u",
                 medians_[medianCount_ / 2], medians_[0], medians_[medianCount_ - 1]);
    }
    char signalFailMm[12] = "";
    if (signalFailSamples_ > 0) {
        snprintf(signalFailMm, sizeof(signalFailMm), "%lu",
                 static_cast<unsigned long>(signalFailSumMm_ / signalFailSamples_));
    }
    char signalText[16] = "";
    char ambientText[16] = "";
    if (samples_ > 0) {
        formatDecimal(signalText, sizeof(signalText), signalSum_ / samples_);
        formatDecimal(ambientText, sizeof(ambientText), ambientSum_ / samples_);
    }

    char timeText[24];
    formatTime(timeText, sizeof(timeText));
    char line[200];
    snprintf(line, sizeof(line), "%s;%lu;%lu;%lu;%s;%lu;%lu;%lu;%s;%s;%s;%d;%d;%d;%d;%lu;%lu;%lu;%lu;%lu;",
             timeText, millis() / 1000UL, static_cast<unsigned long>(cycles_),
             static_cast<unsigned long>(errorCycles_), distance, static_cast<unsigned long>(samples_),
             static_cast<unsigned long>(validSamples_), static_cast<unsigned long>(signalFailSamples_),
             signalFailMm, signalText, ambientText, roiSize_, roiShift_, distanceMode_, timingBudgetMs_,
             static_cast<unsigned long>(fallbackCycles_),
             static_cast<unsigned long>(ESP.getFreeHeap()), static_cast<unsigned long>(ESP.getMinFreeHeap()),
             static_cast<unsigned long>(heap_caps_get_largest_free_block(MALLOC_CAP_8BIT)),
             static_cast<unsigned long>(waterCycles_));
    writeLine(line);
    resetWindow();
}

void SensorLog::writeLine(const char* line) {
    if (LittleFS.totalBytes() == 0) {
        return;  // nicht eingehaengt
    }

    File file = LittleFS.open(kPath, "a");
    if (file && file.size() >= kMaxFileBytes) {
        file.close();
        rotate();
        file = LittleFS.open(kPath, "a");
    }
    if (!file) {
        return;
    }
    if (LittleFS.totalBytes() - LittleFS.usedBytes() >= kMinFreeBytes) {
        if (file.size() == 0) {
            file.println(kHeader);
        }
        file.println(line);
    }
    file.close();
}

void SensorLog::rotate() {
    LittleFS.remove(kOldPath);
    LittleFS.rename(kPath, kOldPath);
}

// Nach einem Firmware-Update mit neuen Spalten die alte Datei beiseitelegen, damit die Kopfzeile passt.
void SensorLog::rotateIfHeaderChanged() {
    if (!LittleFS.exists(kPath)) {
        return;
    }
    File file = LittleFS.open(kPath, "r");
    if (!file) {
        return;
    }
    String header = file.readStringUntil('\n');
    file.close();
    header.trim();
    if (header != kHeader) {
        rotate();
    }
}

void SensorLog::resetWindow() {
    windowStartMs_ = millis();
    medianCount_ = 0;
    cycles_ = errorCycles_ = fallbackCycles_ = waterCycles_ = 0;
    samples_ = validSamples_ = signalFailSamples_ = signalFailSumMm_ = 0;
    signalSum_ = ambientSum_ = 0.0f;
}
