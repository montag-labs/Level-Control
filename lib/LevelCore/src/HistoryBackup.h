#ifndef HISTORY_BACKUP_H
#define HISTORY_BACKUP_H

#include <stddef.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#include "HistoryCompaction.h"

// Liest den Verlauf aus einem Backup ({"exportVersion":1,...,"history":[{"ts":...,"v":...},...]}), ohne den
// ganzen Text als JSON-Dokument aufzubauen: Ein Backup mit 2600 Eintraegen ist rund 70 KB gross, ein Dokument
// dazu waere mehr als doppelt so gross und passt nicht in den Speicher des Geraets.
namespace HistoryBackup {

// body muss mit '\0' enden. Schreibt bis zu maxCount Eintraege nach out und liefert deren Anzahl.
// found wird true, wenn das Feld "history" vorhanden ist (auch leer).
inline size_t parse(const char* body, HistoryCompaction::Point* out, size_t maxCount, bool* found) {
    if (found != nullptr) *found = false;
    const char* p = strstr(body, "\"history\"");
    if (p == nullptr) return 0;
    p = strchr(p, '[');
    if (p == nullptr) return 0;
    if (found != nullptr) *found = true;
    p++;

    size_t count = 0;
    while (count < maxCount) {
        while (*p != '\0' && *p != '{' && *p != ']') p++;
        if (*p != '{') break;
        const char* end = strchr(p, '}');
        if (end == nullptr) break;

        bool hasTs = false;
        bool hasValue = false;
        unsigned long ts = 0;
        float value = 0.0f;
        for (const char* q = p + 1; q < end; q++) {
            if (strncmp(q, "\"ts\"", 4) == 0) {
                const char* colon = strchr(q + 4, ':');
                if (colon != nullptr && colon < end) {
                    ts = strtoul(colon + 1, nullptr, 10);
                    hasTs = true;
                }
            } else if (strncmp(q, "\"v\"", 3) == 0) {
                const char* colon = strchr(q + 3, ':');
                if (colon != nullptr && colon < end) {
                    value = strtof(colon + 1, nullptr);
                    hasValue = true;
                }
            }
        }
        if (hasTs && ts > 0) {
            out[count].ts = static_cast<uint32_t>(ts);
            out[count].value = hasValue ? value : 0.0f;
            count++;
        }
        p = end + 1;
    }
    return count;
}

}  // namespace HistoryBackup

#endif  // HISTORY_BACKUP_H
