#ifndef OTA_LOGICA_H
#define OTA_LOGICA_H

// Lógica de la auto-actualización que no depende del hardware. Está separada
// para poder probarla en un PC (ver test/ota_logica_test.cpp).

#ifdef ARDUINO
#include <Arduino.h>
#endif
#include <ArduinoJson.h>
#include <stdint.h>
#include <string.h>

struct VersionSemantica {
  uint32_t mayor = 0, menor = 0, parche = 0;

  int comparar(const VersionSemantica& o) const {
    if (mayor != o.mayor) return mayor > o.mayor ? 1 : -1;
    if (menor != o.menor) return menor > o.menor ? 1 : -1;
    if (parche != o.parche) return parche > o.parche ? 1 : -1;
    return 0;
  }
};

// Acepta solo "X.Y.Z" o "vX.Y.Z", con números de hasta 5 cifras. Cualquier otra
// cosa ("1.5", "v1.5.0-beta", "ultima") devuelve false y no se instala.
inline bool parsearVersion(const char* texto, VersionSemantica& v) {
  if (!texto) return false;
  if (*texto == 'v') texto++;
  uint32_t* campos[3] = { &v.mayor, &v.menor, &v.parche };
  for (int i = 0; i < 3; i++) {
    int cifras = 0;
    uint32_t n = 0;
    while (*texto >= '0' && *texto <= '9') {
      if (++cifras > 5) return false;
      n = n * 10 + (*texto++ - '0');
    }
    if (cifras == 0) return false;
    if (*texto != (i < 2 ? '.' : '\0')) return false;
    if (i < 2) texto++;
    *campos[i] = n;
  }
  return true;
}

// true solo si 'remota' es estrictamente mayor: nunca baja ni reinstala.
inline bool esMasNueva(const char* remota, const char* local) {
  VersionSemantica r, l;
  return parsearVersion(remota, r) && parsearVersion(local, l) && r.comparar(l) > 0;
}

struct ReleaseInfo {
  char tag[20] = "";
  char sha256[65] = "";   // hexadecimal en minúsculas
  size_t tamano = 0;
};

// Extrae de la respuesta de /releases/latest lo necesario para actualizar.
// El filtro descarta el resto al vuelo: las notas de la release pueden ser
// largas y no deben ocupar RAM. Devuelve nullptr si va bien, o el motivo.
template <typename Entrada>
const char* analizarRelease(Entrada& entrada, ReleaseInfo& info) {
  JsonDocument filtro;
  filtro["tag_name"] = true;
  filtro["draft"] = true;
  filtro["prerelease"] = true;
  filtro["assets"][0]["name"] = true;
  filtro["assets"][0]["size"] = true;
  filtro["assets"][0]["digest"] = true;

  JsonDocument doc;
  if (deserializeJson(doc, entrada, DeserializationOption::Filter(filtro))) {
    return "respuesta de GitHub ilegible";
  }
  if (doc["draft"] | false) return "la release es un borrador";
  if (doc["prerelease"] | false) return "la release es preliminar";

  const char* tag = doc["tag_name"] | "";
  VersionSemantica v;
  if (!parsearVersion(tag, v) || strlen(tag) >= sizeof(info.tag)) return "tag sin formato vX.Y.Z";
  strcpy(info.tag, tag);

  for (JsonObject asset : doc["assets"].as<JsonArray>()) {
    if (strcmp(asset["name"] | "", "firmware.bin") != 0) continue;
    info.tamano = asset["size"] | 0;
    const char* digest = asset["digest"] | "";
    if (strncmp(digest, "sha256:", 7) == 0 && strlen(digest) == 7 + 64) {
      strcpy(info.sha256, digest + 7);
    }
    break;
  }
  return nullptr;
}

// Recibe exactamente 'total' bytes y los pasa a 'destino(datos, n)', que
// devuelve false para abortar. En una conexión TLS es normal que no haya datos
// durante un rato: solo es un error si se cierra o pasa 'esperaMaxMs' sin nada.
// Devuelve nullptr si va bien, o el motivo del fallo.
template <typename Fuente, typename Destino>
const char* recibirFirmware(Fuente& fuente, size_t total, uint8_t* buf, size_t capacidad,
                            unsigned long esperaMaxMs, Destino destino) {
  size_t recibido = 0;
  unsigned long ultimoDato = millis();
  while (recibido < total) {
    int n = 0;
    int disponibles = fuente.available();
    if (disponibles > 0) {
      size_t pedir = total - recibido;
      if (pedir > capacidad) pedir = capacidad;
      if (pedir > (size_t)disponibles) pedir = disponibles;
      n = fuente.read(buf, pedir);
    }
    if (n <= 0) {
      if (!fuente.connected() && fuente.available() <= 0) return "descarga cortada";
      if (millis() - ultimoDato > esperaMaxMs) return "descarga detenida";
      delay(10);
      continue;
    }
    ultimoDato = millis();
    if (!destino(buf, (size_t)n)) return "error al escribir en flash";
    recibido += n;
  }
  return nullptr;
}

#endif
