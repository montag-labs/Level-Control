#include "CrashCapture.h"

#include <esp_attr.h>
#include <freertos/FreeRTOS.h>
#include <freertos/task.h>
#include <stdint.h>
#include <stdio.h>

extern "C" {
#include <esp_private/panic_internal.h>
#include <riscv/rvruntime-frames.h>
}

namespace {
constexpr uint32_t kMagic = 0x43524153UL;       // "CRAS"
constexpr uint32_t kAbortMagic = 0x41425254UL;  // "ABRT"
constexpr int kTextLength = 96;
constexpr int kTaskLength = 16;
constexpr int kCodeAddresses = 12;
constexpr int kStackWords = 256;

// ESP32-C3: interner RAM (Stacks), Programmcode im IRAM und im Flash.
constexpr uint32_t kRamStart = 0x3FC80000UL;
constexpr uint32_t kRamEnd = 0x3FCE0000UL;
constexpr uint32_t kIramStart = 0x4037C000UL;
constexpr uint32_t kIramEnd = 0x403E0000UL;
constexpr uint32_t kFlashStart = 0x42000000UL;
constexpr uint32_t kFlashEnd = 0x42800000UL;

struct Record {
    uint32_t magic;
    uint32_t abortMagic;
    uint32_t mepc;
    uint32_t ra;
    uint32_t sp;
    uint32_t mcause;
    uint32_t mtval;
    uint32_t addressCount;
    uint32_t addresses[kCodeAddresses];  // moegliche Ruecksprungadressen vom Stack
    char task[kTaskLength];
    char reason[kTextLength];
    char abortText[kTextLength];
};

RTC_NOINIT_ATTR Record record;

void IRAM_ATTR copyText(char* out, const char* in, int size) {
    int i = 0;
    if (in != nullptr) {
        for (; i < size - 1 && in[i] != '\0'; ++i) {
            out[i] = in[i];
        }
    }
    out[i] = '\0';
}

bool IRAM_ATTR isCode(uint32_t value) {
    return (value >= kFlashStart && value < kFlashEnd) || (value >= kIramStart && value < kIramEnd);
}

// Zuerst die Register, dann das Magic, erst danach die Texte: Scheitert ein spaeterer Zugriff
// (zweiter Fehler im Panic-Handler), bleibt das Wichtigste erhalten.
void IRAM_ATTR capture(const panic_info_t* info) {
    if (record.magic == kMagic || info == nullptr || info->frame == nullptr) {
        return;  // der erste Absturz zaehlt
    }
    const RvExcFrame* frame = static_cast<const RvExcFrame*>(info->frame);
    record.mepc = frame->mepc;
    record.ra = frame->ra;
    record.sp = frame->sp;
    record.mcause = frame->mcause;
    record.mtval = frame->mtval;
    record.addressCount = 0;
    record.task[0] = '\0';
    record.reason[0] = '\0';
    record.magic = kMagic;

    const uint32_t sp = frame->sp;
    if (sp >= kRamStart && sp < kRamEnd && (sp & 3U) == 0) {
        const uint32_t* stack = reinterpret_cast<const uint32_t*>(sp);
        for (int i = 0; i < kStackWords && sp + 4U * i < kRamEnd && record.addressCount < kCodeAddresses; ++i) {
            const uint32_t value = stack[i];
            if (isCode(value)) {
                record.addresses[record.addressCount] = value;
                record.addressCount = record.addressCount + 1;
            }
        }
    }

    TaskHandle_t task = xTaskGetCurrentTaskHandle();
    if (task != nullptr) {
        copyText(record.task, pcTaskGetName(task), kTaskLength);
    }
    copyText(record.reason, info->reason != nullptr ? info->reason : info->description, kTextLength);
}

// Text fuer die CSV-Zeile entschaerfen: Der Speicherinhalt ist nach einem Absturz nicht vertrauenswuerdig.
void clean(char* text, int size) {
    text[size - 1] = '\0';
    for (char* c = text; *c != '\0'; ++c) {
        if (*c == ';' || *c < 32 || *c > 126) {
            *c = ' ';
        }
    }
}
}  // namespace

extern "C" {
void __real_esp_panic_handler(panic_info_t* info);
void __real_panic_abort(const char* details) __attribute__((noreturn));

void IRAM_ATTR __wrap_esp_panic_handler(panic_info_t* info) {
    capture(info);
    __real_esp_panic_handler(info);
}

// abort()/assert(): Die Meldung nennt die aufrufende Stelle, die Register zeigen nur auf abort selbst.
void IRAM_ATTR __wrap_panic_abort(const char* details) {
    if (record.abortMagic != kAbortMagic) {
        copyText(record.abortText, details, kTextLength);
        record.abortMagic = kAbortMagic;
    }
    __real_panic_abort(details);
}
}

namespace CrashCapture {

bool takeReport(char* out, size_t size) {
    const bool crashed = record.magic == kMagic;
    const bool aborted = record.abortMagic == kAbortMagic;
    record.magic = 0;
    record.abortMagic = 0;
    if (!crashed || size == 0) {
        return false;
    }

    clean(record.task, kTaskLength);
    clean(record.reason, kTextLength);
    size_t used = snprintf(out, size, "Absturz Task=%s mepc=%08lx ra=%08lx sp=%08lx mcause=%lu mtval=%08lx Info=%s",
                           record.task, static_cast<unsigned long>(record.mepc), static_cast<unsigned long>(record.ra),
                           static_cast<unsigned long>(record.sp), static_cast<unsigned long>(record.mcause),
                           static_cast<unsigned long>(record.mtval), record.reason);
    if (aborted && used < size) {
        clean(record.abortText, kTextLength);
        used += snprintf(out + used, size - used, " Abort=%s", record.abortText);
    }
    if (used < size) {
        used += snprintf(out + used, size - used, " Stack=");
    }
    const uint32_t count = record.addressCount <= kCodeAddresses ? record.addressCount : 0;
    for (uint32_t i = 0; i < count && used < size; ++i) {
        used += snprintf(out + used, size - used, "%08lx ", static_cast<unsigned long>(record.addresses[i]));
    }
    return true;
}

}  // namespace CrashCapture
