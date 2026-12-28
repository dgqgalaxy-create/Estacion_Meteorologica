// Pruebas en PC de include/OtaLogica.h. Desde la raíz del repositorio, tras `pio run`:
//   g++ -std=c++17 -Wall -Iinclude -I.pio/libdeps/esp32dev/ArduinoJson/src test/ota_logica_test.cpp -o /tmp/t && /tmp/t
#include <cstdio>
#include <cstdlib>
#include <string>
#include <vector>

static unsigned long reloj = 0;
unsigned long millis() { return reloj; }
void delay(int ms) { reloj += ms; }

#include "OtaLogica.h"

#define COMPROBAR(c) do { if (!(c)) { printf("FALLO linea %d: %s\n", __LINE__, #c); exit(1); } } while (0)

// Conexión simulada: entrega trozos (0 = pausa de 10 ms sin datos) y se cierra.
struct Conexion {
  std::string datos;
  std::vector<int> trozos;
  size_t cortarEn;
  bool seCuelga = false;
  size_t pos = 0, paso = 0;
  int available() {
    if (pos >= cortarEn) return 0;
    int n = trozos[paso % trozos.size()];
    if (n == 0) { paso++; return 0; }
    return (int)std::min<size_t>(n, cortarEn - pos);
  }
  bool connected() { return seCuelga || pos < cortarEn; }
  int read(uint8_t* b, size_t n) {
    memcpy(b, datos.data() + pos, n);
    pos += n;
    paso++;
    return (int)n;
  }
};

const char* recibir(Conexion c, std::string& salida, size_t fallaEn = SIZE_MAX) {
  uint8_t buf[64];
  salida.clear();
  reloj = 0;
  return recibirFirmware(c, c.datos.size(), buf, sizeof(buf), 20000, [&](uint8_t* d, size_t n) {
    if (salida.size() + n > fallaEn) return false;
    salida.append((char*)d, n);
    return true;
  });
}

int main() {
  // Versiones: solo estrictamente mayores
  COMPROBAR(esMasNueva("v1.5.1", "1.5.0"));
  COMPROBAR(esMasNueva("v1.10.0", "1.9.9"));
  COMPROBAR(esMasNueva("v2.0.0", "1.99.99"));
  COMPROBAR(!esMasNueva("v1.1.5", "1.4.0"));   // la release publicada hoy
  COMPROBAR(!esMasNueva("v1.5.0", "1.5.0"));
  COMPROBAR(!esMasNueva("v1.4.9", "1.5.0"));
  for (const char* malo : { "", "v", "1.6", "v1.6.0-beta", "v1.6.0.1", "v1..0", "vv1.6.0", "ultima", "v1.6.0 ", "v999999.0.0", "v-1.6.0" }) {
    COMPROBAR(!esMasNueva(malo, "1.5.0"));
  }
  COMPROBAR(!esMasNueva(nullptr, "1.5.0"));

  // Respuesta de GitHub. Las notas imitan campos reales para intentar engañar.
  std::string sha(64, 'a');
  auto json = [&](const std::string& tag, const std::string& digest, const std::string& extra) {
    return "{\"tag_name\": \"" + tag + "\"," + extra + "\"body\":\"\\\"tag_name\\\":\\\"v9.9.9\\\"\",\"assets\":["
           "{\"name\":\"otro.bin\",\"size\":5,\"digest\":\"sha256:" + std::string(64, 'b') + "\"},"
           "{\"name\":\"firmware.bin\",\"size\":1194165,\"digest\":" + digest + "}]}";
  };
  {
    ReleaseInfo i;
    std::string j = json("v1.5.1", "\"sha256:" + sha + "\"", "");
    COMPROBAR(analizarRelease(j, i) == nullptr);
    COMPROBAR(std::string(i.tag) == "v1.5.1" && i.tamano == 1194165 && sha == i.sha256);
  }
  {
    ReleaseInfo i;
    std::string j = json("v1.5.1", "null", "");
    COMPROBAR(analizarRelease(j, i) == nullptr && i.sha256[0] == '\0');   // sin SHA no se instala
  }
  {
    ReleaseInfo i;
    std::string j = "{\"tag_name\":\"v1.5.1\",\"assets\":[]}";
    COMPROBAR(analizarRelease(j, i) == nullptr && i.tamano == 0);
  }
  for (std::string j : { std::string("<html>error</html>"), std::string(""), std::string("{\"tag_name\":\"v1.5"),
                         json("v1.5.1-rc1", "null", ""), json("v1.5.1", "null", "\"draft\":true,"),
                         json("v1.5.1", "null", "\"prerelease\":true,") }) {
    ReleaseInfo i;
    COMPROBAR(analizarRelease(j, i) != nullptr);
  }

  // Descarga
  std::string bin;
  for (int i = 0; i < 1000; i++) bin += (char)(i * 7);
  std::string out;
  COMPROBAR(recibir({ bin, { 100, 0, 0, 1, 0, 500 }, bin.size() }, out) == nullptr && out == bin);
  COMPROBAR(recibir({ bin, { 100, 0 }, 400 }, out) != nullptr && out.size() == 400);    // corte
  COMPROBAR(recibir({ bin, { 100 }, 400, true }, out) != nullptr);                      // red colgada
  COMPROBAR(reloj >= 20000 && reloj < 21000);
  COMPROBAR(recibir({ bin, { 100 }, bin.size() }, out, 300) != nullptr);                // error de flash

  puts("Pruebas de OtaLogica: OK");
}
