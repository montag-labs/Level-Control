#include "HistoryManager.h"
#include "DebugLogger.h"
#include <Preferences.h>
#include <LittleFS.h>
#include <cmath>
#include <ctime>
#include <cstring>
#include <cstddef>
#include <cstdio>
#include <utility>
#include <algorithm>
#include <memory>

namespace {
bool mountLittleFsForLegacyMigration() {
    if (LittleFS.begin(false, "/littlefs", 10, "littlefs")) {
        return true;
    }
    return LittleFS.begin(false, "/littlefs", 10, "spiffs");
}
}

HistoryManager& HistoryManager::getInstance() {
    static HistoryManager instance;
    return instance;
}

bool HistoryManager::isTimeValid() {
    return time(nullptr) > 1000000000L; // nach Jahr 2001 => NTP synchronisiert
}

void HistoryManager::init() {
    std::lock_guard<std::mutex> lock(mutex_);
    if (initialized_) return;
    initialized_ = true;
    data_.magic = kMagic2;
    data_.count = 0;
    data_.reserved = 0;

    if (loadFromNvs()) {
        return;
    }

    if (loadLegacyFile()) {
        saveToNvs();
        LittleFS.remove(kLegacyPath);
        DebugLogger::getInstance().log(LogLevel::INFO,
            "HistoryManager: Legacy-Historie aus LittleFS nach NVS migriert");
    }
}

bool HistoryManager::loadFromNvs() {
    Preferences prefs;
    if (!prefs.begin(kNvsNamespace, true, kNvsPartitionLabel)) {
        DebugLogger::getInstance().log(LogLevel::WARN,
            "HistoryManager: NVS konnte nicht gelesen werden");
        return false;
    }

    const size_t len = prefs.getBytesLength(kNvsKey);
    if (len == 0) {
        prefs.end();
        return loadLegacyRing();
    }

    const size_t headerSize = offsetof(Persisted, records);
    if (len < headerSize || len > sizeof(Persisted)) {
        prefs.end();
        DebugLogger::getInstance().log(LogLevel::WARN,
            "HistoryManager: NVS-Format ungueltig, ignoriere Historie");
        return false;
    }

    // Direkt in den Speicher des Managers lesen: kein zweiter Puffer von 21 KB noetig.
    const size_t read = prefs.getBytes(kNvsKey, &data_, len);
    prefs.end();

    if (read != len || data_.magic != kMagic2 || data_.count > kCapacity
        || len != headerSize + static_cast<size_t>(data_.count) * sizeof(Record)) {
        data_.magic = kMagic2;
        data_.count = 0;
        DebugLogger::getInstance().log(LogLevel::WARN,
            "HistoryManager: NVS-Inhalt ungueltig, ignoriere Historie");
        return false;
    }

    DebugLogger::getInstance().log(LogLevel::INFO,
        "HistoryManager: " + std::to_string(data_.count) + " Eintraege aus NVS geladen");
    return true;
}

// Alter Ringpuffer (Schluessel "ring", 1460 Eintraege im 6-Stunden-Abstand): einmalig umsetzen.
bool HistoryManager::loadLegacyRing() {
    Preferences prefs;
    if (!prefs.begin(kNvsNamespace, true, kNvsPartitionLabel)) {
        return false;
    }
    const size_t len = prefs.getBytesLength(kNvsLegacyKey);
    if (len != sizeof(LegacyData)) {
        prefs.end();
        DebugLogger::getInstance().log(LogLevel::INFO,
            "HistoryManager: keine NVS-Historie vorhanden, pruefe Legacy-Datei");
        return false;
    }

    // Heap statt Stack: LegacyData ist 11 KB - zu gross fuer den Stack
    std::unique_ptr<LegacyData> legacy(new LegacyData());
    const size_t read = prefs.getBytes(kNvsLegacyKey, legacy.get(), sizeof(LegacyData));
    prefs.end();

    if (read != sizeof(LegacyData) || legacy->magic != kMagic || legacy->count > kLegacyCapacity
        || legacy->head >= kLegacyCapacity) {
        DebugLogger::getInstance().log(LogLevel::WARN,
            "HistoryManager: alter NVS-Inhalt ungueltig, ignoriere Historie");
        return false;
    }

    importLegacy(legacy->records, legacy->head, legacy->count);
    legacy.reset();
    if (saveToNvs()) {
        Preferences rw;
        if (rw.begin(kNvsNamespace, false, kNvsPartitionLabel)) {
            rw.remove(kNvsLegacyKey);
            rw.end();
        }
    }
    DebugLogger::getInstance().log(LogLevel::INFO,
        "HistoryManager: " + std::to_string(data_.count) + " Eintraege aus dem alten Ringpuffer uebernommen");
    return true;
}

void HistoryManager::importLegacy(const Record* ring, uint16_t head, uint16_t count) {
    data_.count = 0;
    for (uint16_t i = 0; i < count && data_.count < kCapacity; i++) {
        const Record& r = ring[(head + i) % kLegacyCapacity];
        if (data_.count > 0 && r.ts < data_.records[data_.count - 1].ts) continue;  // nur aufsteigende Zeit
        data_.records[data_.count++] = r;
    }
}

bool HistoryManager::loadLegacyFile() {
    if (!mountLittleFsForLegacyMigration()) {
        DebugLogger::getInstance().log(LogLevel::INFO,
            "HistoryManager: LittleFS fuer Legacy-Migration nicht verfuegbar, starte leer");
        return false;
    }

    File f = LittleFS.open(kLegacyPath, "r");
    if (!f) {
        DebugLogger::getInstance().log(LogLevel::INFO,
            "HistoryManager: keine Legacy-Datei vorhanden, starte leer");
        return false;
    }

    FileHeader hdr;
    if (f.read(reinterpret_cast<uint8_t*>(&hdr), sizeof(hdr)) != sizeof(hdr)) {
        f.close();
        DebugLogger::getInstance().log(LogLevel::WARN,
            "HistoryManager: Legacy-Header unlesbar, starte leer");
        return false;
    }

    if (hdr.magic != kMagic || hdr.count > kLegacyCapacity || hdr.head >= kLegacyCapacity) {
        f.close();
        DebugLogger::getInstance().log(LogLevel::WARN,
            "HistoryManager: ungueltige Legacy-Datei, starte leer");
        return false;
    }

    std::unique_ptr<Record[]> ring(new Record[kLegacyCapacity]);
    const size_t dataBytes = hdr.count * sizeof(Record);
    if (f.read(reinterpret_cast<uint8_t*>(ring.get()), dataBytes) != dataBytes) {
        f.close();
        DebugLogger::getInstance().log(LogLevel::WARN,
            "HistoryManager: Legacy-Daten unlesbar, starte leer");
        return false;
    }
    f.close();

    importLegacy(ring.get(), hdr.head, hdr.count);
    DebugLogger::getInstance().log(LogLevel::INFO,
        "HistoryManager: " + std::to_string(data_.count) + " Legacy-Eintraege geladen");
    return true;
}

bool HistoryManager::saveToNvs() {
    Preferences prefs;
    if (!prefs.begin(kNvsNamespace, false, kNvsPartitionLabel)) {
        DebugLogger::getInstance().log(LogLevel::ERROR,
            "HistoryManager: NVS konnte nicht geoeffnet werden");
        return false;
    }

    // Kopf und belegte Eintraege liegen hintereinander und werden ohne Zwischenkopie geschrieben.
    data_.magic = kMagic2;
    data_.reserved = 0;
    const size_t bytes = offsetof(Persisted, records) + static_cast<size_t>(data_.count) * sizeof(Record);
    const size_t written = prefs.putBytes(kNvsKey, &data_, bytes);
    prefs.end();

    if (written != bytes) {
        DebugLogger::getInstance().log(LogLevel::ERROR,
            "HistoryManager: NVS-Schreiben unvollstaendig");
        return false;
    }
    return true;
}

void HistoryManager::compactLocked(uint32_t now) {
    data_.count = static_cast<uint16_t>(HistoryCompaction::compact(data_.records, data_.count, now));
}

void HistoryManager::addSample(float value) {
    if (!isTimeValid())  return;

    const uint32_t now = static_cast<uint32_t>(time(nullptr));

    std::lock_guard<std::mutex> lock(mutex_);
    if (!initialized_) return;

    // Intervall-Check: letzten gespeicherten Punkt pruefen
    if (data_.count > 0) {
        const uint32_t lastTs = data_.records[data_.count - 1].ts;
        if (now < lastTs) {
            return; // Uhr steht vor dem letzten Punkt: Reihenfolge nicht verletzen
        }
        if (now - lastTs < kSampleIntervalSec) {
            return; // Noch nicht 15 Minuten her
        }
    }

    // Im Normalfall bleibt die Kapazitaet nach dem Zusammenfassen weit unter dem Maximum.
    if (data_.count >= kCapacity) {
        std::memmove(&data_.records[0], &data_.records[1], (kCapacity - 1) * sizeof(Record));
        data_.count = kCapacity - 1;
    }
    data_.records[data_.count++] = {now, value};
    compactLocked(now);

    saveToNvs();
    DebugLogger::getInstance().log(LogLevel::INFO,
        "HistoryManager: Datenpunkt gespeichert, total=" + std::to_string(data_.count) +
        " pct=" + std::to_string(static_cast<int>(value)));
}

std::vector<HistoryEntry> HistoryManager::getHistory() const {
    std::lock_guard<std::mutex> lock(mutex_);
    std::vector<HistoryEntry> result;
    result.reserve(data_.count);
    for (uint16_t i = 0; i < data_.count; i++) {
        result.push_back({data_.records[i].ts, data_.records[i].value});
    }
    return result;
}

size_t HistoryManager::size() const {
    std::lock_guard<std::mutex> lock(mutex_);
    return data_.count;
}

bool HistoryManager::entryAt(size_t index, HistoryEntry& out) const {
    std::lock_guard<std::mutex> lock(mutex_);
    if (index >= data_.count) return false;
    out = {data_.records[index].ts, data_.records[index].value};
    return true;
}

bool HistoryManager::refillForecast(float percent, float threshold, uint32_t& dateEpoch) {
    if (!isTimeValid() || !std::isfinite(percent)) return false;

    std::lock_guard<std::mutex> lock(mutex_);
    const uint32_t lastTs = data_.count > 0 ? data_.records[data_.count - 1].ts : 0;
    if (!forecastCached_ || lastTs != forecastLastTs_ || data_.count != forecastCount_
        || threshold != forecastThreshold_) {
        forecast_ = Forecast::compute(data_.records, data_.count, percent, threshold,
                                      static_cast<uint32_t>(time(nullptr)));
        forecastCached_ = true;
        forecastLastTs_ = lastTs;
        forecastCount_ = data_.count;
        forecastThreshold_ = threshold;
    }
    if (!forecast_.valid) return false;
    dateEpoch = static_cast<uint32_t>(forecast_.dateSec);
    return true;
}

void HistoryManager::clear() {
    std::lock_guard<std::mutex> lock(mutex_);
    data_.count = 0;
    Preferences prefs;
    if (prefs.begin(kNvsNamespace, false, kNvsPartitionLabel)) {
        prefs.remove(kNvsKey);
        prefs.remove(kNvsLegacyKey);
        prefs.end();
    }
    LittleFS.remove(kLegacyPath);
    DebugLogger::getInstance().log(LogLevel::INFO, "HistoryManager: Verlaufsdaten gelöscht");
}

bool HistoryManager::removeByTimestamp(uint32_t timestamp) {
    std::lock_guard<std::mutex> lock(mutex_);
    for (uint16_t i = 0; i < data_.count; i++) {
        if (data_.records[i].ts != timestamp) continue;
        std::memmove(&data_.records[i], &data_.records[i + 1], (data_.count - i - 1) * sizeof(Record));
        data_.count--;
        saveToNvs();
        DebugLogger::getInstance().log(LogLevel::INFO,
            "HistoryManager: Datenpunkt entfernt, total=" + std::to_string(data_.count));
        return true;
    }
    return false;
}

void HistoryManager::restore(HistoryCompaction::Point* entries, size_t count) {
    std::lock_guard<std::mutex> lock(mutex_);
    forecastCached_ = false;
    data_.count = 0;
    // Backups koennen unsortiert sein; das Zusammenfassen braucht aufsteigende Zeitstempel.
    std::sort(entries, entries + count, [](const Record& a, const Record& b) { return a.ts < b.ts; });
    // Bei zu vielen Eintraegen bleiben die neuesten erhalten.
    const size_t skip = count > kCapacity ? count - kCapacity : 0;
    const uint16_t n = static_cast<uint16_t>(count - skip);
    for (uint16_t i = 0; i < n; i++) {
        data_.records[i] = entries[skip + i];
    }
    data_.count = n;
    if (n > 0) {
        // Neuere Backups sind schon zusammengefasst, aeltere (nur 6-Stunden-Werte) bleiben unveraendert.
        const uint32_t now = isTimeValid() ? static_cast<uint32_t>(time(nullptr)) : data_.records[n - 1].ts;
        compactLocked(now);
    }
    saveToNvs();
    DebugLogger::getInstance().log(LogLevel::INFO,
        "HistoryManager: " + std::to_string(data_.count) + " Eintraege importiert");
}

// ------------------------------------------------------------------ JSON in Stuecken

HistoryManager::JsonStream::JsonStream(std::string head, std::string tail)
    : head_(std::move(head)), tail_(std::move(tail)) {}

size_t HistoryManager::JsonStream::read(uint8_t* buffer, size_t maxLen) {
    size_t n = 0;
    while (n < maxLen && stage_ != Stage::Done) {
        if (stage_ == Stage::Head) {
            if (headPos_ < head_.size()) {
                const size_t take = std::min(maxLen - n, head_.size() - headPos_);
                std::memcpy(buffer + n, head_.data() + headPos_, take);
                headPos_ += take;
                n += take;
            } else {
                stage_ = Stage::Entries;
            }
        } else if (stage_ == Stage::Entries) {
            if (piecePos_ < pieceLen_) {
                const size_t take = std::min(maxLen - n, pieceLen_ - piecePos_);
                std::memcpy(buffer + n, piece_ + piecePos_, take);
                piecePos_ += take;
                n += take;
            } else {
                HistoryEntry entry;
                if (!HistoryManager::getInstance().entryAt(next_, entry)) {
                    stage_ = Stage::Tail;
                    continue;
                }
                const int len = snprintf(piece_, sizeof(piece_), "%s{\"ts\":%lu,\"v\":%.1f}",
                                         next_ > 0 ? "," : "", static_cast<unsigned long>(entry.timestamp), entry.value);
                pieceLen_ = len > 0 ? std::min(static_cast<size_t>(len), sizeof(piece_) - 1) : 0;
                piecePos_ = 0;
                next_++;
            }
        } else {  // Tail
            if (tailPos_ < tail_.size()) {
                const size_t take = std::min(maxLen - n, tail_.size() - tailPos_);
                std::memcpy(buffer + n, tail_.data() + tailPos_, take);
                tailPos_ += take;
                n += take;
            } else {
                stage_ = Stage::Done;
            }
        }
    }
    return n;
}
