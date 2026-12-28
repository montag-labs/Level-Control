#ifndef HISTORY_MANAGER_H
#define HISTORY_MANAGER_H

#include <cstddef>
#include <cstdint>
#include <mutex>
#include <string>
#include <vector>

#include "Forecast.h"
#include "HistoryCompaction.h"

struct HistoryEntry {
    uint32_t timestamp; ///< Unix-Zeit in Sekunden
    float    value;     ///< Level-Control in Prozent (0..100)
};

/**
 * HistoryManager – speichert Level-Control-Messwerte dauerhaft in NVS.
 *
 * Historie liegt in einem separaten NVS-Namespace und bleibt damit bei
 * Firmware- und LittleFS-Uploads erhalten. Falls alte Daten noch als
 * /history.bin in LittleFS oder als Ringpuffer ("ring") in NVS liegen, werden diese beim Start einmalig migriert.
 *
 * Aufloesung : alle 15 Minuten ein Punkt; je aelter, desto mehr Punkte werden zu einem Mittelwert
 *              zusammengefasst (bis 7 Tage 15 min, bis 30 Tage 1 h, danach 6 h; siehe HistoryCompaction.h)
 * Retention  : Eintraege aelter als 365 Tage werden automatisch verworfen
 * Kapazitaet : rund 2600 Punkte im unguenstigsten Fall (21 KB)
 */
class HistoryManager {
public:
    static HistoryManager& getInstance();

    /**
     * LittleFS ist nur noch fuer Legacy-Migration relevant.
     * Fuer neue Daten wird ausschliesslich NVS genutzt.
     */
    void init();

    /**
     * Fuegt einen Messwert hinzu, falls:
     *  - NTP-Zeit gueltig (> Jahr 2001)
     *  - seit dem letzten gespeicherten Punkt >= 15 Minuten vergangen
     */
    void addSample(float value);

    /** Gibt alle gespeicherten Eintraege in chronologischer Reihenfolge zurueck (Kopie, nur fuer Tests und Import). */
    std::vector<HistoryEntry> getHistory() const;

    /** Anzahl gespeicherter Eintraege. */
    size_t size() const;

    /** Eintrag Nummer index (chronologisch); false, wenn es ihn nicht gibt. */
    bool entryAt(size_t index, HistoryEntry& out) const;

    /**
     * Termin, zu dem der Fuellstand die Schwelle erreicht (Unix-Zeit), direkt auf den gespeicherten Daten
     * berechnet. Neu gerechnet wird nur, wenn sich Verlauf oder Schwelle geaendert haben.
     * false: Uhr ungueltig, kein Messwert (percent = NAN) oder Daten reichen nicht.
     */
    bool refillForecast(float percent, float threshold, uint32_t& dateEpoch);

    /** Loescht alle Daten (RAM + NVS). */
    void clear();

    /** Entfernt den Eintrag mit genau diesem Zeitstempel (zum Beispiel eine Fehlmessung); false, wenn es ihn nicht gibt. */
    bool removeByTimestamp(uint32_t timestamp);

    /** Ersetzt alle gespeicherten Eintraege durch die uebergebenen (fuer Import). Sortiert entries in place. */
    void restore(HistoryCompaction::Point* entries, size_t count);

    /** Gibt true zurueck, wenn die Systemzeit gueltig (NTP synchronisiert) ist. */
    static bool isTimeValid();

    /**
     * Schreibt den Verlauf stueckweise als JSON-Array ([{"ts":...,"v":...},...]) in vorgegebene Puffer, damit auch
     * 2600 Eintraege (rund 70 KB) nie am Stueck im Speicher stehen. head/tail umschliessen das Array
     * (zum Beispiel "[" und "]"). Fuer beginChunkedResponse gedacht.
     */
    class JsonStream {
    public:
        JsonStream(std::string head, std::string tail);
        /** Fuellt buffer mit bis zu maxLen Bytes; 0 = fertig. */
        size_t read(uint8_t* buffer, size_t maxLen);

    private:
        std::string head_;
        std::string tail_;
        char piece_[48] = {};
        size_t pieceLen_ = 0;
        size_t piecePos_ = 0;
        size_t next_ = 0;
        enum class Stage { Head, Entries, Tail, Done } stage_ = Stage::Head;
        size_t headPos_ = 0;
        size_t tailPos_ = 0;
    };

    static constexpr uint16_t kCapacity          = 2700;
    static constexpr uint32_t kSampleIntervalSec = 15UL * 60UL;   ///< 15 Minuten
    static constexpr uint32_t kRetentionSec      = HistoryCompaction::kRetentionSec; ///< 12 Monate

private:
    HistoryManager() = default;

    using Record = HistoryCompaction::Point;

    // Altes Format (Ringpuffer mit 1460 Eintraegen), nur noch zum Einlesen.
    static constexpr uint16_t kLegacyCapacity = 1460;
    struct LegacyData {
        uint32_t magic;
        uint16_t head;
        uint16_t count;
        Record records[kLegacyCapacity];
    };
    struct FileHeader {
        uint32_t magic;
        uint16_t head;
        uint16_t count;
    };

    // Neues Format: Kopf, danach nur die belegten Eintraege. Wird ohne Zwischenkopie gelesen und geschrieben.
    struct Persisted {
        uint32_t magic;
        uint16_t count;
        uint16_t reserved;
        Record records[kCapacity];
    };

    static constexpr uint32_t kMagic    = 0x53414C54UL; // 'SALT' (altes Format)
    static constexpr uint32_t kMagic2   = 0x53414C32UL; // 'SAL2'
    static constexpr const char* kLegacyPath = "/history.bin";
    static constexpr const char* kNvsNamespace = "history";
    static constexpr const char* kNvsPartitionLabel = "histnvs";
    static constexpr const char* kNvsKey = "ring2";
    static constexpr const char* kNvsLegacyKey = "ring";

    bool initialized_ = false;
    // Zwischenspeicher der Prognose
    bool forecastCached_ = false;
    uint32_t forecastLastTs_ = 0;
    uint16_t forecastCount_ = 0;
    float forecastThreshold_ = 0.0f;
    Forecast::Result forecast_ = {false, 0.0};
    mutable std::mutex mutex_;
    Persisted data_ = {};

    bool loadFromNvs();
    bool loadLegacyRing();
    bool loadLegacyFile();
    void importLegacy(const Record* ring, uint16_t head, uint16_t count);
    bool saveToNvs();
    void compactLocked(uint32_t now);
};

#endif // HISTORY_MANAGER_H
