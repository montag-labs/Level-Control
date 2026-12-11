#ifndef CRASH_CAPTURE_H
#define CRASH_CAPTURE_H

#include <stddef.h>

/**
 * Merkt sich beim Absturz (Panic), wo im Programm er passiert ist. Die Angaben liegen im RTC-Speicher,
 * der den Neustart uebersteht, und landen danach in der Startzeile der Sensor-Aufzeichnung.
 *
 * Eingehaengt ueber die Linker-Optionen --wrap=esp_panic_handler und --wrap=panic_abort (platformio.ini).
 * Die Adressen lassen sich nur mit der firmware.elf desselben Builds aufloesen (addr2line).
 */
namespace CrashCapture {

// Schreibt den Bericht zum letzten Absturz nach out (ohne ';' und Zeilenumbrueche) und verwirft ihn.
// false = seit dem letzten Aufruf wurde kein Absturz festgehalten.
bool takeReport(char* out, size_t size);

}  // namespace CrashCapture

#endif // CRASH_CAPTURE_H
