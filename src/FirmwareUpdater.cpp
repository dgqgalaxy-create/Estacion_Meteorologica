#include "FirmwareUpdater.h"

#if AUTO_UPDATE_GITHUB

#include <HTTPClient.h>
#include <Preferences.h>
#include <Update.h>
#include <WiFi.h>
#include <WiFiClientSecure.h>
#include <esp_ota_ops.h>
#include <esp_task_wdt.h>
#include <esp_timer.h>
#include <mbedtls/sha256.h>
#include "OtaLogica.h"

#define REPO_GITHUB "dgqgalaxy-create/Estacion_Meteorologica"

// Certificados raíz de Mozilla que el core ya trae enlazados. Valen para
// api.github.com, github.com y el servidor al que redirige la descarga.
extern const uint8_t certificadosRaiz[] asm("_binary_x509_crt_bundle_start");

// Definidos en main.cpp
extern const char* firmwareVersion;
extern SemaphoreHandle_t mutexTls;
extern void registrarEvento(const String&);
extern void respaldarLecturasEnRam();
extern void aplicarFrecuenciaCpu();
extern void guardarFallo(const String&);
extern volatile bool redComprobada;

// Un firmware recién instalado queda "a prueba" hasta que Actualizador lo
// confirme. Sin esta función, el core lo daría por bueno antes de setup().
extern "C" bool verifyRollbackLater() { return true; }

namespace {

const unsigned long HORA = 3600UL * 1000UL;
const unsigned long INTERVALO_CONSULTA = 6 * HORA;
const unsigned long ESPERA_PRIMERA_CONSULTA = 2UL * 60UL * 1000UL;
const unsigned long SEPARACION_MINIMA = 5UL * 60UL * 1000UL;   // máx. 12 consultas/h (límite: 60)
const unsigned long TIEMPO_PARA_CONFIRMAR = 60UL * 1000UL;
const uint64_t LIMITE_SIN_CONFIRMAR_US = 10ULL * 60ULL * 1000000ULL;
const uint8_t INTENTOS_POR_VERSION = 2;
const size_t RAM_CONTIGUA_MINIMA = 45000;   // buffers TLS + margen

const char* volatile estadoActual = "Sin comprobar";
volatile int porcentaje = 0;
volatile bool tareaActiva = false;
volatile bool enDescarga = false;
volatile bool activa = true;
char tagVisto[20] = "";

bool peticionManual = false;     // solo se usa desde el loop
bool consultaManual = false;     // la fija el loop antes de crear la tarea
bool aPrueba = false;
String falloArranque;            // se guarda desde el loop, ya con la hora local
esp_timer_handle_t vigilante = nullptr;

// Se crea una instancia por uso: el objeto 'preferences' de main.cpp pertenece
// al loop y aquí se escribe también desde otra tarea.
const char* ESPACIO_NVS = "autoota";

void anotar(const String& texto) {
  Serial.println("[AutoOTA] " + texto);
  registrarEvento("AutoOTA: " + texto);
}

// Texto para el diagnóstico: un código negativo de HTTPClient solo dice que no
// hubo conexión; el error de TLS y el tiempo dicen por qué.
String describirFallo(int codigo, WiFiClientSecure& cliente, unsigned long inicio) {
  String texto = "HTTP " + String(codigo);
  if (codigo < 0) {
    char detalle[80] = "";
    int tls = cliente.lastError(detalle, sizeof(detalle));
    texto += ", TLS " + String(tls);
  }
  return texto + ", " + String(millis() - inicio) + " ms";
}

void configurarHttp(WiFiClientSecure& cliente, HTTPClient& http) {
  cliente.setCACertBundle(certificadosRaiz);
  cliente.setHandshakeTimeout(20);
  http.setConnectTimeout(10000);
  http.setTimeout(15000);
  http.setReuse(false);
  http.useHTTP10(true);   // evita la respuesta por trozos: se lee directa del socket
  // Con addHeader() HTTPClient descarta el User-Agent en silencio
  http.setUserAgent("Estacion-Meteorologica-ESP32");
}

bool consultarRelease(ReleaseInfo& info) {
  WiFiClientSecure cliente;
  HTTPClient http;
  configurarHttp(cliente, http);
  if (!http.begin(cliente, "https://api.github.com/repos/" REPO_GITHUB "/releases/latest")) {
    anotar("no se pudo preparar la consulta");
    return false;
  }
  http.addHeader("Accept", "application/vnd.github+json");
  http.addHeader("X-GitHub-Api-Version", "2022-11-28");

  unsigned long inicio = millis();
  int codigo = http.GET();
  if (codigo != HTTP_CODE_OK) {
    String fallo = describirFallo(codigo, cliente, inicio);
    http.end();
    anotar("GitHub no disponible (" + fallo + ")");
    return false;
  }
  const char* error = analizarRelease(http.getStream(), info);
  http.end();
  if (error) {
    anotar(error);
    return false;
  }
  return true;
}

// Una versión que ya falló varias veces al arrancar no se reinstala sola; si no,
// el equipo entraría en un ciclo de instalar y volver atrás.
bool versionDescartada(const char* tag) {
  Preferences nvs;
  nvs.begin(ESPACIO_NVS, true);
  bool descartada = nvs.getString("fallida", "") == tag && nvs.getUChar("fallos", 0) >= INTENTOS_POR_VERSION;
  nvs.end();
  return descartada;
}

// Descarga a la partición libre. La partición solo se activa si coinciden el
// tamaño y el SHA-256; hasta entonces la versión actual queda intacta.
const char* instalar(const ReleaseInfo& info) {
  // La URL se construye aquí: así nunca se descarga de otro repositorio.
  String url = "https://github.com/" REPO_GITHUB "/releases/download/" + String(info.tag) + "/firmware.bin";
  WiFiClientSecure cliente;
  HTTPClient http;
  configurarHttp(cliente, http);
  http.setFollowRedirects(HTTPC_STRICT_FOLLOW_REDIRECTS);   // GitHub responde 302 hacia su CDN
  if (!http.begin(cliente, url)) return "no se pudo preparar la descarga";

  unsigned long inicio = millis();
  int codigo = http.GET();
  if (codigo != HTTP_CODE_OK) {
    String fallo = describirFallo(codigo, cliente, inicio);
    http.end();
    anotar("descarga: " + fallo);
    return "descarga rechazada";
  }
  if (http.getSize() != (int)info.tamano) {
    http.end();
    return "el tamano no coincide con la release";
  }

  const size_t CAPACIDAD = 4096;
  uint8_t* buf = (uint8_t*)malloc(CAPACIDAD);
  if (!buf) {
    http.end();
    return "sin memoria";
  }
  if (!Update.begin(info.tamano, U_FLASH)) {
    free(buf);
    http.end();
    return "no se pudo abrir la particion OTA";
  }

  mbedtls_sha256_context sha;
  mbedtls_sha256_init(&sha);
  mbedtls_sha256_starts_ret(&sha, 0);

  size_t escrito = 0;
  int ultimoAviso = -1;
  esp_task_wdt_add(NULL);   // durante la descarga, esta tarea también se vigila
  const char* error = recibirFirmware(*http.getStreamPtr(), info.tamano, buf, CAPACIDAD, 20000,
    [&](uint8_t* datos, size_t n) {
      esp_task_wdt_reset();
      if (Update.write(datos, n) != n) return false;
      mbedtls_sha256_update_ret(&sha, datos, n);
      escrito += n;
      porcentaje = (int)((uint64_t)escrito * 100 / info.tamano);
      if (porcentaje / 10 != ultimoAviso) {
        ultimoAviso = porcentaje / 10;
        Serial.printf("[AutoOTA] Descargando %s: %d%% (%u de %u bytes)\n", info.tag, (int)porcentaje,
                      (unsigned)escrito, (unsigned)info.tamano);
      }
      return true;
    });
  esp_task_wdt_reset();
  free(buf);
  http.end();

  uint8_t hash[32];
  mbedtls_sha256_finish_ret(&sha, hash);
  mbedtls_sha256_free(&sha);

  if (!error) {
    char hex[65];
    for (int i = 0; i < 32; i++) sprintf(hex + 2 * i, "%02x", hash[i]);
    if (strcmp(hex, info.sha256) != 0) error = "SHA-256 incorrecto, descartado";
  }
  if (error) {
    Update.abort();
  } else {
    // Antes de activar: si se cortara la luz justo después, el arranque
    // siguiente ya debe saber qué versión está a prueba.
    Preferences nvs;
    nvs.begin(ESPACIO_NVS, false);
    nvs.putString("pend", info.tag);
    if (!Update.end()) {   // valida la imagen y cambia la partición de arranque
      nvs.remove("pend");
      Serial.printf("[AutoOTA] %s\n", Update.errorString());
      error = "imagen no valida";
    }
    nvs.end();
  }
  esp_task_wdt_delete(NULL);
  return error;
}

void comprobar() {
  estadoActual = "Buscando...";
  anotar("buscando actualizacion");
  ReleaseInfo info;
  if (!consultarRelease(info)) {
    estadoActual = "Error de consulta";
    return;
  }
  strcpy(tagVisto, info.tag);
  Serial.printf("[AutoOTA] Instalada %s, publicada %s\n", firmwareVersion, info.tag);

  if (!esMasNueva(info.tag, firmwareVersion)) {
    estadoActual = "Al día";
    anotar("sin version nueva (publicada " + String(info.tag) + ")");
    return;
  }
  if (!consultaManual && versionDescartada(info.tag)) {
    estadoActual = "Version descartada";
    anotar(String(info.tag) + " fallo al arrancar antes; no se reinstala");
    return;
  }
  const esp_partition_t* libre = esp_ota_get_next_update_partition(NULL);
  if (info.tamano == 0 || info.sha256[0] == '\0' || !libre || info.tamano > libre->size) {
    estadoActual = "Release no valida";
    anotar(String(info.tag) + " sin firmware.bin valido o con tamano excesivo");
    return;
  }
  if (ESP.getMaxAllocHeap() < RAM_CONTIGUA_MINIMA) {
    estadoActual = "Sin memoria";
    anotar("poca RAM libre; se reintentara");
    return;
  }

  porcentaje = 0;
  enDescarga = true;
  estadoActual = "Descargando...";
  anotar("descargando " + String(info.tag));
  const char* error = instalar(info);
  if (error) {
    enDescarga = false;
    estadoActual = "Error al actualizar";
    anotar("fallo: " + String(error) + "; sigue la version " + String(firmwareVersion));
    return;
  }
  estadoActual = "Reiniciando...";
  anotar(String(info.tag) + " verificada e instalada, reiniciando");
  delay(1000);                // deja que el panel muestre el estado
  respaldarLecturasEnRam();   // lo que no llegó a enviarse pasa a la cola offline
  ESP.restart();
}

void tareaActualizar(void*) {
  // Una sola conexión TLS a la vez: dos simultáneas pueden agotar la RAM.
  xSemaphoreTake(mutexTls, portMAX_DELAY);
  // GitHub envía cuatro certificados con claves P-384. Validarlos a 80 MHz (Modo
  // Eco) tarda tanto que el servidor puede cerrar la conexión. No usar 240 MHz:
  // obliga a reiniciar el PLL, que comparte con la radio, y se cae el WiFi.
  setCpuFrequencyMhz(160);
  comprobar();   // función aparte: sus objetos se destruyen antes de borrar la tarea
  aplicarFrecuenciaCpu();
  xSemaphoreGive(mutexTls);
  tareaActiva = false;
  vTaskDelete(NULL);
}

void confirmarArranque() {
  static unsigned long desde = millis();   // primera vuelta del loop
  if (millis() - desde < TIEMPO_PARA_CONFIRMAR || WiFi.status() != WL_CONNECTED || !redComprobada) return;

  esp_ota_mark_app_valid_cancel_rollback();
  if (vigilante) esp_timer_stop(vigilante);
  aPrueba = false;
  Preferences nvs;
  nvs.begin(ESPACIO_NVS, false);
  nvs.remove("pend");
  nvs.remove("fallida");
  nvs.remove("fallos");
  nvs.end();
  anotar("version " + String(firmwareVersion) + " confirmada");
}

}  // namespace

namespace Actualizador {

void iniciar() {
  Preferences nvs;
  nvs.begin(ESPACIO_NVS, false);
  activa = nvs.getBool("activa", true);
  String pendiente = nvs.getString("pend", "");
  if (pendiente.length() > 0) {
    VersionSemantica p, actual;
    bool arrancoNueva = parsearVersion(pendiente.c_str(), p) && parsearVersion(firmwareVersion, actual) &&
                        p.comparar(actual) == 0;
    if (!arrancoNueva) {
      uint8_t fallos = nvs.getString("fallida", "") == pendiente ? nvs.getUChar("fallos", 0) + 1 : 1;
      nvs.putString("fallida", pendiente);
      nvs.putUChar("fallos", fallos);
      nvs.remove("pend");
      String texto = pendiente + " no arranco bien; recuperada la version " + String(firmwareVersion);
      anotar(texto);
      falloArranque = texto;
    }
  }
  nvs.end();

  esp_ota_img_states_t estadoImagen;
  aPrueba = esp_ota_get_state_partition(esp_ota_get_running_partition(), &estadoImagen) == ESP_OK &&
            estadoImagen == ESP_OTA_IMG_PENDING_VERIFY;
  if (aPrueba) {
    anotar("version " + String(firmwareVersion) + " a prueba");
    // Mientras está a prueba, cualquier reinicio hace que el bootloader vuelva a
    // la versión anterior. Este temporizador cubre también un setup() colgado.
    esp_timer_create_args_t args = {};
    args.callback = [](void*) { esp_restart(); };
    args.name = "otaprueba";
    if (esp_timer_create(&args, &vigilante) == ESP_OK) {
      esp_timer_start_once(vigilante, LIMITE_SIN_CONFIRMAR_US);
    }
  }
}

void procesar() {
  if (falloArranque.length() > 0) {
    guardarFallo(falloArranque);
    falloArranque = "";
  }
  if (aPrueba) {
    confirmarArranque();
    return;
  }
  static unsigned long conectadoDesde = 0;
  static unsigned long ultimaConsulta = 0;
  static bool huboConsulta = false;

  if (WiFi.status() != WL_CONNECTED) {
    conectadoDesde = 0;
    return;
  }
  if (conectadoDesde == 0) conectadoDesde = max(1UL, millis());
  if (tareaActiva) return;

  unsigned long transcurrido = millis() - ultimaConsulta;
  bool automatica = activa && (huboConsulta ? transcurrido >= INTERVALO_CONSULTA
                                            : millis() - conectadoDesde >= ESPERA_PRIMERA_CONSULTA);
  bool manual = peticionManual && (!huboConsulta || transcurrido >= SEPARACION_MINIMA);
  if (peticionManual && !manual) anotar("espera 5 minutos entre busquedas");
  peticionManual = false;
  if (!automatica && !manual) return;

  consultaManual = manual;
  huboConsulta = true;
  ultimaConsulta = millis();
  tareaActiva = true;
  // La tarea existe solo mientras trabaja: su pila no ocupa RAM el resto del día
  if (xTaskCreatePinnedToCore(tareaActualizar, "autoota", 12288, NULL, 1, NULL, 1) != pdPASS) {
    tareaActiva = false;
    estadoActual = "Sin memoria";
    anotar("sin RAM para la tarea; se reintentara");
  }
}

bool descargando() { return enDescarga; }
bool habilitada() { return activa; }

void habilitar(bool nueva) {
  if (nueva == activa) return;
  Preferences nvs;
  nvs.begin(ESPACIO_NVS, false);
  nvs.putBool("activa", nueva);
  nvs.end();
  activa = nueva;
  anotar(nueva ? "activada" : "pausada");
}

void buscarAhora() { peticionManual = true; }
const char* estado() { return estadoActual; }
int progreso() { return porcentaje; }
String versionRemota() { return String(tagVisto); }

}  // namespace Actualizador

#else  // AUTO_UPDATE_GITHUB == 0

namespace Actualizador {
void iniciar() {}
void procesar() {}
bool descargando() { return false; }
bool habilitada() { return false; }
void habilitar(bool) {}
void buscarAhora() {}
const char* estado() { return "No incluida"; }
int progreso() { return 0; }
String versionRemota() { return ""; }
}

#endif
