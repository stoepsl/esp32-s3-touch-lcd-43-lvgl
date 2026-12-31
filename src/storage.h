#pragma once

// Persistenter Speicher (NVS/Flash) für die Nullpunkt-Kalibrierung der
// Lage-Sensoren. Übersteht Stromausfall. Namespace "lage" in der
// NVS-Partition (20 KB, siehe default_8MB.csv).

// Initialisiert den NVS-Zugriff. Einmal in setup() aufrufen.
void storage_init();

// Lädt die gespeicherte Kalibrierung. Rückgabe true, wenn eine
// Kalibrierung vorhanden war (sonst werden 0/0 zurückgegeben).
bool storage_load_calibration(float *roll_offset, float *pitch_offset);

// Speichert die Kalibrierung (Offset in Grad, wird von den Rohwerten
// abgezogen). Schreibzugriff nur bei Button-Druck — Flash-Schonung.
void storage_save_calibration(float roll_offset, float pitch_offset);

// Löscht die gespeicherte Kalibrierung (gesamter Namespace).
void storage_erase_calibration();
