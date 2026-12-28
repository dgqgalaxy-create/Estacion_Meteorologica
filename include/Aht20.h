#ifndef AHT20_H
#define AHT20_H

#include <Arduino.h>
#include <Wire.h>

// Driver mínimo del AHT20. Sustituye a Adafruit_AHTX0 porque esa librería
// espera al sensor sin límite de tiempo: si se desconecta a mitad de una
// medición, el equipo queda bloqueado hasta que salta el watchdog.
// Aquí toda espera está acotada y todo fallo de I2C se comunica al llamador.
class Aht20 {
  private:
    static const uint8_t DIRECCION = 0x38;
    static const uint8_t BIT_OCUPADO = 0x80;
    static const uint8_t BIT_CALIBRADO = 0x08;
    static const unsigned long ESPERA_MAX_MS = 200; // una medición tarda ~80 ms

    bool escribir(const uint8_t* datos, size_t n) {
      Wire.beginTransmission(DIRECCION);
      Wire.write(datos, n);
      return Wire.endTransmission() == 0;
    }

    bool leerBytes(uint8_t* datos, size_t n) {
      if (Wire.requestFrom(DIRECCION, (uint8_t)n) != n) return false;
      for (size_t i = 0; i < n; i++) datos[i] = Wire.read();
      return true;
    }

    bool esperarListo(uint8_t& estado) {
      unsigned long inicio = millis();
      do {
        if (!leerBytes(&estado, 1)) return false;
        if (!(estado & BIT_OCUPADO)) return true;
        delay(10);
      } while (millis() - inicio < ESPERA_MAX_MS);
      return false;
    }

    // CRC-8 del fabricante: polinomio 0x31, valor inicial 0xFF
    static uint8_t crc8(const uint8_t* datos, size_t n) {
      uint8_t crc = 0xFF;
      for (size_t i = 0; i < n; i++) {
        crc ^= datos[i];
        for (int b = 0; b < 8; b++) crc = (crc & 0x80) ? (crc << 1) ^ 0x31 : crc << 1;
      }
      return crc;
    }

  public:
    bool iniciar() {
      const uint8_t reinicio[] = { 0xBA };
      const uint8_t calibrar[] = { 0xBE, 0x08, 0x00 };
      uint8_t estado;
      if (!escribir(reinicio, sizeof(reinicio))) return false;
      delay(20);
      if (!esperarListo(estado)) return false;
      escribir(calibrar, sizeof(calibrar)); // algunos AHT20 recientes no lo confirman
      delay(10);
      return esperarListo(estado) && (estado & BIT_CALIBRADO);
    }

    // Devuelve false, sin tocar t ni h, si la medición no es fiable.
    bool leer(float& t, float& h) {
      const uint8_t medir[] = { 0xAC, 0x33, 0x00 };
      uint8_t estado;
      uint8_t d[7];
      if (!escribir(medir, sizeof(medir))) return false;
      delay(80);
      if (!esperarListo(estado) || !leerBytes(d, sizeof(d))) return false;
      if (crc8(d, 6) != d[6]) return false;

      uint32_t crudoH = ((uint32_t)d[1] << 12) | ((uint32_t)d[2] << 4) | (d[3] >> 4);
      uint32_t crudoT = ((uint32_t)(d[3] & 0x0F) << 16) | ((uint32_t)d[4] << 8) | d[5];
      h = crudoH * 100.0f / 1048576.0f;
      t = crudoT * 200.0f / 1048576.0f - 50.0f;
      return true;
    }
};

#endif
