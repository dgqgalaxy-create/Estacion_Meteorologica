#include <Arduino.h>
#include <WiFi.h>
#include <WebServer.h>
#include <HTTPClient.h>
#include <WiFiClientSecure.h>
#include <Adafruit_BMP280.h>
#include <Wire.h>
#include <Preferences.h>
#include <ESPmDNS.h>
#include <WiFiUdp.h>
#include <ArduinoOTA.h>
#include <esp_task_wdt.h>
#include <esp_timer.h>
#include <LittleFS.h>
#include <ping/ping_sock.h>
#include "time.h" 
#include <WiFiManager.h>
#include <math.h>

#include "config.h"
#include "Aht20.h"
#include "FirmwareUpdater.h"
#include "StatusLed.h" 
#include "VigilanteRed.h"
#include "WebHandler.h" 

// La versión se define en una única fuente: platformio.ini (build_flags).
// Mantenerla aquí duplicada provocó releases desincronizadas.
#ifndef FIRMWARE_VERSION
#error "FIRMWARE_VERSION no esta definida: defínela en platformio.ini dentro de build_flags"
#endif

const char* firmwareVersion = FIRMWARE_VERSION;
const char* firmwareBuildDate = __DATE__ " " __TIME__;

// --- HARDWARE ---
Adafruit_BMP280 bmp; 
Aht20 aht;
bool ahtListo = false;
bool bmpListo = false;
uint8_t bmpDireccion = 0;

StatusLed ledWifi(12);
StatusLed ledSensor(14);
StatusLed ledError(27);

// --- VARIABLES GLOBALES ---
WebServer server(80);
Preferences preferences;

float temperature = 0.0;
float humidity = 0.0;
float pressure = 0.0;

float heatIndex = 0.0;
float dewPoint = 0.0;
float altitude = 0.0;

float tempMax = -100.0, tempMin = 100.0;
float humMax = 0.0, humMin = 100.0;
float presMax = 0.0, presMin = 2000.0;

volatile bool sendToSheetsEnabled = true;   // se persiste en NVS
unsigned long intervaloEnvio = 10000;

const char* ntpServer = "pool.ntp.org";
long        gmtOffset_sec = -21600;   // Offset UTC en segundos (configurable desde el panel web)
const int   daylightOffset_sec = 0;   // Sin horario de verano automático

float tempHistory[4][24]; 
float humHistory[4][24];  
int currentDay = -1;

// --- ENVÍO A GOOGLE SHEETS EN TAREA APARTE ---
// El handshake TLS de la petición HTTPS necesita varios KB de pila: hacerlo en
// el loopTask provocaba "Stack canary watchpoint triggered" y reinicios en
// bucle. El loop solo encola lecturas; la tarea 'envio' (12 KB de pila) hace
// las peticiones y el reenvío de la cola offline.
struct Lectura {
  time_t ts;   // marca de tiempo de la medición (ver marcaTiempo())
  float t;
  float h;
  float p;
};
QueueHandle_t colaEnvio = NULL;

// --- PROTECCIÓN DE DATOS ENTRE TAREAS ---
// El loop, la tarea 'envio' y los eventos WiFi se ejecutan en tareas distintas.
// Un String no puede leerse mientras otra tarea lo modifica (corrompe el heap).
SemaphoreHandle_t mutexDatos = NULL;   // log de eventos y URL de Sheets
SemaphoreHandle_t mutexCola = NULL;    // archivo de la cola y colaPendiente
SemaphoreHandle_t mutexTls = NULL;     // una sola conexión TLS a la vez (RAM)

class Bloqueo {
  private:
    SemaphoreHandle_t mutex;
  public:
    explicit Bloqueo(SemaphoreHandle_t m) : mutex(m) { xSemaphoreTake(mutex, portMAX_DELAY); }
    ~Bloqueo() { xSemaphoreGive(mutex); }
    Bloqueo(const Bloqueo&) = delete;
    Bloqueo& operator=(const Bloqueo&) = delete;
};

// --- CAUSAS DE ERROR (LED de error) ---
// Cada causa tiene su propio aviso: que el sensor lea bien no debe apagar un
// fallo de envío, ni al revés. El loop decide qué muestra el LED.
volatile bool errorSensor = false;
volatile bool errorEnvio = false;

void actualizarLedError() {
  if (errorSensor) ledError.parpadear(100);
  else if (errorEnvio) ledError.parpadear(200);
  else ledError.apagar();
  ledError.actualizar();
}

// --- VARIABLES DE ESTADO PARA LA WEB ---
// Punteros a textos constantes: asignarlos es atómico y no necesita mutex.
const char* volatile estadoWifiWeb = "Desconectado";
String estadoSensorWeb = "OK";
const char* volatile estadoSheetsWeb = "OK";

// --- LOG DE EVENTOS EN RAM (últimos eventos para diagnóstico web) ---
const int LOG_EVENTOS_MAX = 20;
String eventosLog[LOG_EVENTOS_MAX];
int eventosIdx = 0;
int eventosCount = 0;

// --- TENDENCIA DE PRESIÓN (anillo de muestras con época) ---
const int RING_PRES_MAX = 512;
time_t presTiempos[RING_PRES_MAX];
float presValores[RING_PRES_MAX];
int presN = 0;
int presIdx = 0;
float tendenciaActual = NAN;       // hPa por hora
String tendenciaEstadoWeb = "--";

// --- ALERTAS CONFIGURABLES (guardadas en NVS) ---
bool alertasEnabled = false;
float alertaTempMax = 35.0;
float alertaTempMin = 0.0;
float alertaHumMax = 85.0;
float alertaHumMin = 15.0;
String alertaWeb = "Sin alertas";

// --- DATOS PERSISTENTES PARA REINTENTOS Y RESPALDO ---
float lastTemp = 0.0, lastHum = 0.0, lastPres = 0.0;
bool lecturaValida = false;

// URL de Google Sheets en uso. Se persiste en NVS (configurable desde el panel);
// config.h solo se usa como valor inicial del primer arranque.
String sheetsUrlActual;

// --- FUNCIONES MATEMÁTICAS ---
float calcularDewPoint(float t, float h) {
  float a = 17.27;
  float b = 237.7;
  float alpha = ((a * t) / (b + t)) + log(h / 100.0);
  return (b * alpha) / (a - alpha);
}

float calcularHeatIndex(float t, float h) {
  float tf = t * 1.8 + 32; 
  float hi = 0.5 * (tf + 61.0 + ((tf - 68.0) * 1.2) + (h * 0.094));
  if (hi > 80) {
    hi = -42.379 + 2.04901523 * tf + 10.14333127 * h - .22475541 * tf * h - .00683783 * tf * tf - .05481717 * h * h + .00122874 * tf * tf * h + .00085282 * tf * h * h - .00000199 * tf * tf * h * h;
  }
  return (hi - 32) * 0.55555;
}

// --- GESTIÓN DEL TIEMPO Y RESET DIARIO ---
// La hora solo es válida tras sincronizar NTP; sin eso la fecha queda en 1970
// y rompería el historial/récords diarios con datos fantasma.
// No se usa getLocalTime(): sin hora válida bloquea hasta 5 s por llamada.
bool leerHoraLocal(struct tm* info) {
  time_t ahora = time(nullptr);
  localtime_r(&ahora, info);
  return info->tm_year >= (2024 - 1900);
}

bool tiempoSincronizado() {
  struct tm timeinfo;
  return leerHoraLocal(&timeinfo);
}

void verificarCambioDeDia() {
  struct tm timeinfo;
  if (!leerHoraLocal(&timeinfo)) return;

  if (currentDay != timeinfo.tm_mday) {
    currentDay = timeinfo.tm_mday;
    
    for(int d=3; d>0; d--) {
        for(int i=0; i<24; i++) {
            tempHistory[d][i] = tempHistory[d-1][i];
            humHistory[d][i] = humHistory[d-1][i];
        }
    }
    for(int i=0; i<24; i++) {
        tempHistory[0][i] = NAN;
        humHistory[0][i] = NAN;
    }
    
    tempMax = -100.0; tempMin = 100.0;
    humMax = 0.0; humMin = 100.0;
    presMax = 0.0; presMin = 2000.0;
    
    Serial.println("--- NUEVO DÍA: Récords y Gráficas reiniciados ---");
  }
}

// Segundos desde el arranque (a diferencia de millis(), no se desborda).
time_t segundosEncendido() {
  return (time_t)(esp_timer_get_time() / 1000000LL);
}

// Marca de una medición: época UTC si hay hora válida; si no, los segundos
// desde el arranque (siempre >= 1), que se convierten a época al enviar.
const time_t EPOCA_MINIMA = 1000000000;

time_t marcaTiempo() {
  return tiempoSincronizado() ? time(nullptr) : segundosEncendido() + 1;
}

// Convierte una marca a época UTC; devuelve 0 si todavía no es posible.
time_t resolverMarca(time_t marca) {
  if (marca >= EPOCA_MINIMA) return marca;
  if (marca <= 0 || !tiempoSincronizado()) return 0;
  return time(nullptr) - (segundosEncendido() + 1 - marca);
}

String obtenerHora() {
  struct tm timeinfo;
  if (!leerHoraLocal(&timeinfo)) return "--:--:--";
  char timeStringBuff[50];
  strftime(timeStringBuff, sizeof(timeStringBuff), "%H:%M:%S", &timeinfo);
  return String(timeStringBuff);
}

String obtenerFecha() {
  struct tm timeinfo;
  if (!leerHoraLocal(&timeinfo)) return "--/--/----";
  char buf[16];
  strftime(buf, sizeof(buf), "%d/%m/%Y", &timeinfo);
  return String(buf);
}

void registrarEvento(const String& e) {
  String hora = obtenerHora();
  String linea = (hora == "--:--:--") ? e : hora + "  " + e;
  Bloqueo b(mutexDatos);
  eventosLog[eventosIdx] = linea;
  eventosIdx = (eventosIdx + 1) % LOG_EVENTOS_MAX;
  if (eventosCount < LOG_EVENTOS_MAX) eventosCount++;
}

String obtenerLogEventos() {
  String out;
  Bloqueo b(mutexDatos);
  for (int i = 0; i < eventosCount; i++) {
    int idx = (eventosIdx - eventosCount + i + LOG_EVENTOS_MAX) % LOG_EVENTOS_MAX;
    out += eventosLog[idx];
    out += '\n';
  }
  return out;
}

void guardarIntervalo(unsigned long nuevoIntervalo) {
  preferences.begin("config", false);
  preferences.putULong("intervalo", nuevoIntervalo);
  preferences.end();
  intervaloEnvio = nuevoIntervalo;
}

void guardarEnvioActivo(bool activo) {
  preferences.begin("config", false);
  preferences.putBool("enviar", activo);
  preferences.end();
  sendToSheetsEnabled = activo;
}

// --- ZONA HORARIA (persistida en NVS, configurable desde el panel) ---
void cargarZonaHoraria() {
  preferences.begin("tz", true);
  gmtOffset_sec = preferences.getLong("offset", -21600);
  preferences.end();
}

void guardarZonaHoraria(long offsetSeg) {
  preferences.begin("tz", false);
  preferences.putLong("offset", offsetSeg);
  preferences.end();
  gmtOffset_sec = offsetSeg;
  configTime(gmtOffset_sec, daylightOffset_sec, ntpServer);
  registrarEvento("Zona horaria: UTC " + String(offsetSeg >= 0 ? "+" : "") +
                  String(offsetSeg / 3600.0, 1) + " h");
}

void guardarSheetsUrl(const String& url) {
  String limpia = url;
  limpia.trim();
  if (!limpia.startsWith("https://") && !limpia.startsWith("http://")) {
    Serial.println("URL de Google Sheets invalida; se ignora");
    return;
  }
  {
    Bloqueo b(mutexDatos);
    sheetsUrlActual = limpia;
  }
  preferences.begin("sheets", false);
  preferences.putString("url", limpia);
  preferences.end();
  registrarEvento("Sheets: URL configurada");
  Serial.println("URL de Google Sheets guardada en NVS");
}

String obtenerSheetsUrl() {
  Bloqueo b(mutexDatos);
  if (sheetsUrlActual.length() > 0) return sheetsUrlActual;
  return String(GOOGLE_SCRIPT_URL);
}

// --- CREDENCIALES DEL PANEL Y DE LA OTA LOCAL ---
// Viven en NVS. Un config.h con valores (carga por cable u OTA local) los
// guarda o actualiza; las releases públicas se compilan con valores vacíos y
// por eso conservan los del equipo.
String webUsuario;
String webClave;

String cargarCredencial(const char* clave, const char* compilada) {
  String guardada = preferences.getString(clave, "");
  if (strlen(compilada) == 0 || guardada == compilada) return guardada;
  preferences.putString(clave, compilada);
  return compilada;
}

void cargarCredenciales() {
  preferences.begin("cred", false);
  webUsuario = cargarCredencial("usuario", WEB_USERNAME);
  if (webUsuario.length() == 0) webUsuario = "admin";
  webClave = cargarCredencial("clave", WEB_PASSWORD);
  if (webClave.length() == 0) {
    // Equipo sin configurar con un binario público: nunca una clave conocida
    char aleatoria[17];
    snprintf(aleatoria, sizeof(aleatoria), "%08lx%08lx", (unsigned long)esp_random(), (unsigned long)esp_random());
    webClave = aleatoria;
    preferences.putString("clave", webClave);
    preferences.putString("aleatoria", webClave);
  }
  bool generada = preferences.getString("aleatoria", "") == webClave;
  preferences.end();
  // Solo se muestra la generada, y solo por el puerto serie (acceso físico)
  if (generada) Serial.printf("Panel web: usuario '%s', clave generada '%s'\n", webUsuario.c_str(), webClave.c_str());
}

// --- GESTIÓN DE ENERGÍA Y MODO ECO ---
bool modoEco = false;

// Frecuencia normal según el modo elegido. El actualizador la sube mientras usa
// TLS y la restaura con esta función.
void aplicarFrecuenciaCpu() {
  setCpuFrequencyMhz(modoEco ? 80 : 160);
}

void aplicarModoEco() {
  aplicarFrecuenciaCpu();
  if (modoEco) {
    registrarEvento("Energía: Modo Eco activado (80 MHz, Modem-Sleep)");
  } else {
    registrarEvento("Energía: Modo Estándar (160 MHz, Modem-Sleep)");
  }
}

void cargarModoEco() {
  preferences.begin("power", true);
  modoEco = preferences.getBool("eco", false);
  preferences.end();
  aplicarModoEco();
}

void guardarModoEco(bool eco) {
  preferences.begin("power", false);
  preferences.putBool("eco", eco);
  preferences.end();
  modoEco = eco;
  aplicarModoEco();
}

void actualizarHistorial(float t, float h) {
  struct tm timeinfo;
  if (leerHoraLocal(&timeinfo)) {
      int hora = timeinfo.tm_hour;
      if(hora >= 0 && hora <= 23) {
          tempHistory[0][hora] = t;
          humHistory[0][hora] = h;
      }
  }
}

void actualizarRecords(float t, float h, float p) {
    if (t > tempMax) tempMax = t;
    if (t < tempMin) tempMin = t;
    if (h > humMax) humMax = h;
    if (h < humMin) humMin = h;
    if (p > presMax) presMax = p;
    if (p < presMin) presMin = p;
}

// --- TENDENCIA DE PRESIÓN ---
// Variación en hPa/hora entre la muestra más reciente y otra con >= 20 min
// de antigüedad (busca la primera que ya supere la ventana).
float tendenciaPresionHora() {
  if (presN < 2) return NAN;
  int ultimo = (presIdx - 1 + RING_PRES_MAX) % RING_PRES_MAX;
  time_t tUlt = presTiempos[ultimo];
  float pUlt = presValores[ultimo];
  for (int k = 0; k < presN; k++) {
    int i = (presIdx - 1 - k + 2 * RING_PRES_MAX) % RING_PRES_MAX;
    double dt = difftime(tUlt, presTiempos[i]);
    if (dt >= 1200) { // 20 minutos
      return (pUlt - presValores[i]) / (float)(dt / 3600.0);
    }
  }
  return NAN;
}

void registrarMuestraPres(float p) {
  if (!tiempoSincronizado()) return;
  presTiempos[presIdx] = time(nullptr);
  presValores[presIdx] = p;
  presIdx = (presIdx + 1) % RING_PRES_MAX;
  if (presN < RING_PRES_MAX) presN++;

  tendenciaActual = tendenciaPresionHora();
  if (isnan(tendenciaActual)) {
    tendenciaEstadoWeb = "--";
  } else if (tendenciaActual >= 0.30) {
    tendenciaEstadoWeb = "Subiendo";
  } else if (tendenciaActual <= -0.30) {
    tendenciaEstadoWeb = "Bajando";
  } else {
    tendenciaEstadoWeb = "Estable";
  }
}

// --- ALERTAS CONFIGURABLES ---
void cargarAlertas() {
  preferences.begin("alerts", true);
  alertasEnabled = preferences.getBool("enabled", false);
  alertaTempMax = preferences.getFloat("tmax", 35.0);
  alertaTempMin = preferences.getFloat("tmin", 0.0);
  alertaHumMax = preferences.getFloat("hmax", 85.0);
  alertaHumMin = preferences.getFloat("hmin", 15.0);
  preferences.end();
}

void guardarAlertas() {
  preferences.begin("alerts", false);
  preferences.putBool("enabled", alertasEnabled);
  preferences.putFloat("tmax", alertaTempMax);
  preferences.putFloat("tmin", alertaTempMin);
  preferences.putFloat("hmax", alertaHumMax);
  preferences.putFloat("hmin", alertaHumMin);
  preferences.end();
}

void evaluarAlertas() {
  String nueva = "Sin alertas";
  if (alertasEnabled) {
    if (temperature > alertaTempMax) nueva = "Temperatura alta (" + String(temperature, 1) + " C)";
    else if (temperature < alertaTempMin) nueva = "Temperatura baja (" + String(temperature, 1) + " C)";
    else if (humidity > alertaHumMax) nueva = "Humedad alta (" + String(humidity, 0) + " %)";
    else if (humidity < alertaHumMin) nueva = "Humedad baja (" + String(humidity, 0) + " %)";
  }
  if (nueva != alertaWeb) {
    if (nueva != "Sin alertas") registrarEvento("Alerta: " + nueva);
    else registrarEvento("Alerta: condiciones normales");
    alertaWeb = nueva;
  }
}

// --- COLA OFFLINE DE LECTURAS (LittleFS) ---
// Si el WiFi está caído o el envío falla, las lecturas se guardan aquí y se
// reenvían automáticamente cuando hay red y el envío está activado.
#define COLA_ARCHIVO "/cola.csv"
#define COLA_TEMPORAL "/cola.tmp"
const int COLA_MAX = 200;
bool fsListo = false;
volatile int colaPendiente = 0;
// Primeras líneas de la cola que vienen de un arranque anterior: si no tienen
// época, su marca relativa ya no puede convertirse a hora real.
int colaHeredada = 0;

int contarCola() {
  if (!fsListo) return 0;
  File f = LittleFS.open(COLA_ARCHIVO, "r");
  if (!f) return 0;
  int n = 0;
  while (f.available()) {
    String linea = f.readStringUntil('\n');
    linea.trim();
    if (linea.length() > 0) n++;
  }
  f.close();
  return n;
}

bool inicializarFS() {
  fsListo = LittleFS.begin(true, "/littlefs", 8, "spiffs");
  if (fsListo) {
    colaPendiente = contarCola();
    colaHeredada = colaPendiente;
    Serial.printf("LittleFS listo (%d lecturas pendientes)\n", colaPendiente);
  } else {
    Serial.println("Fallo al montar LittleFS");
  }
  return fsListo;
}

// Formato de cada línea: marca,temp,hum,pres
void encolarLectura(const Lectura& lec) {
  if (!fsListo) return;
  Bloqueo b(mutexCola);
  if (colaPendiente >= COLA_MAX) {
    registrarEvento("Cola: llena, se descarta lectura");
    return;
  }
  File f = LittleFS.open(COLA_ARCHIVO, FILE_APPEND);
  if (f) {
    f.printf("%lu,%.1f,%.1f,%.1f\n", (unsigned long)lec.ts, lec.t, lec.h, lec.p);
    f.close();
    colaPendiente = colaPendiente + 1;
  }
}

// Interpreta una línea de la cola. Acepta también el formato de firmwares
// anteriores (temp,hum,pres), que no guardaba la hora.
bool parsearLineaCola(const char* linea, Lectura& lec) {
  unsigned long ts = 0;
  if (sscanf(linea, "%lu,%f,%f,%f", &ts, &lec.t, &lec.h, &lec.p) == 4) {
    lec.ts = (time_t)ts;
    return true;
  }
  lec.ts = 0;
  return sscanf(linea, "%f,%f,%f", &lec.t, &lec.h, &lec.p) == 3;
}

void marcarSenalRed();   // vigilancia de la red, más abajo

// Decide si la respuesta confirma que la lectura quedó registrada.
// Apps Script contesta 302 hacia script.googleusercontent.com cuando doPost
// terminó y devolvió una respuesta. Un 302 a otro sitio es la pantalla de
// login (el despliegue no es público) y un 200 es una página de error.
// Otros servidores confirman con cualquier 2xx.
bool respuestaConfirmada(const String& url, int codigo, const String& destino) {
  if (url.startsWith("https://script.google.com/")) {
    return codigo == 302 && destino.startsWith("https://script.googleusercontent.com/");
  }
  return codigo >= 200 && codigo < 300;
}

void hacerPost(const String& url, const Lectura& lec, int& codigo, String& destino) {
  HTTPClient http;
  codigo = -1;
  if (!http.begin(url)) return;
  http.addHeader("Content-Type", "application/x-www-form-urlencoded");
  http.setTimeout(8000);
  http.setFollowRedirects(HTTPC_DISABLE_FOLLOW_REDIRECTS);
  http.setReuse(false);          // 🔒 Protección contra fugas de sockets a largo plazo
  String postData = "temp=" + String(lec.t, 1) + "&hum=" + String(lec.h, 1) + "&pres=" + String(lec.p, 1);
  time_t ts = resolverMarca(lec.ts);
  if (ts > 0) postData += "&ts=" + String((unsigned long)ts);
  codigo = http.POST(postData);
  destino = http.getLocation();
  http.end();
}

// Envía UNA lectura y devuelve true solo si quedó confirmada; si no, deja la
// causa en 'motivo' (código HTTP negativo = error de transporte; p. ej. -1
// sin conexión, -11 timeout).
// IMPORTANTE: NO hay que seguir la redirección de Apps Script (añade un
// segundo salto TLS a otro host que en redes débiles se cuelga); basta con
// mirar a dónde apunta.
bool enviarLecturaHttp(const Lectura& lec, String& motivo) {
  motivo = "sin conexion";
  if (WiFi.status() != WL_CONNECTED) return false;
  motivo = "URL invalida";
  String url = obtenerSheetsUrl();
  if (url.length() < 15) return false;

  // Turno para usar TLS. Si empieza la descarga de un firmware no se espera: la
  // lectura pasa a la cola offline.
  while (xSemaphoreTake(mutexTls, pdMS_TO_TICKS(200)) != pdTRUE) {
    if (Actualizador::descargando()) {
      motivo = "actualizacion en curso";
      return false;
    }
  }
  int codigo;
  String destino;
  hacerPost(url, lec, codigo, destino);
  xSemaphoreGive(mutexTls);

  if (respuestaConfirmada(url, codigo, destino)) {
    marcarSenalRed();
    return true;
  }
  motivo = "HTTP " + String(codigo);
  if (codigo == 302) motivo += ", redirige a otro sitio: revisar acceso publico del script";
  else if (codigo == 200) motivo += ", pagina de error del script";
  return false;
}

// Quita de la cola las primeras 'lineas' lecturas, que ocupan 'bytes'. Relee
// el archivo en vez de reescribir una copia antigua, para conservar lo que el
// loop haya añadido durante el envío. El cambio por rename es atómico: un corte
// de luz deja la cola anterior o la nueva, nunca una a medias.
void recortarCola(size_t bytes, int lineas) {
  Bloqueo b(mutexCola);
  bool ok = false;
  bool vacia = false;
  File origen = LittleFS.open(COLA_ARCHIVO, "r");
  if (!origen) return;
  if (bytes >= origen.size()) {
    vacia = true;
    origen.close();
    ok = LittleFS.remove(COLA_ARCHIVO);
  } else {
    File destino = LittleFS.open(COLA_TEMPORAL, "w");
    if (destino) {
      uint8_t buf[256];
      size_t n;
      ok = origen.seek(bytes);
      while (ok && (n = origen.read(buf, sizeof(buf))) > 0) {
        ok = destino.write(buf, n) == n;
      }
      destino.close();
    }
    origen.close();
    if (ok) ok = LittleFS.rename(COLA_TEMPORAL, COLA_ARCHIVO);
  }
  if (!ok) {
    registrarEvento("Cola: no se pudo actualizar el archivo");
    return;
  }
  colaPendiente = vacia ? 0 : max(0, colaPendiente - lineas);
  colaHeredada = max(0, colaHeredada - lineas);
}

// Reenvía un lote de lecturas pendientes de la cola offline. El archivo solo
// se bloquea al leer el lote y al recortarlo, nunca durante la red.
const int LOTE_MAX = 5;

void drenarLotePendientes() {
  if (!fsListo || colaPendiente <= 0) return;

  Lectura lote[LOTE_MAX];
  bool valida[LOTE_MAX];
  size_t fin[LOTE_MAX];   // posición en el archivo tras cada línea
  int leidas = 0;
  {
    Bloqueo b(mutexCola);
    File f = LittleFS.open(COLA_ARCHIVO, "r");
    if (!f) return;
    while (leidas < LOTE_MAX && f.available()) {
      String linea = f.readStringUntil('\n');
      valida[leidas] = parsearLineaCola(linea.c_str(), lote[leidas]);
      if (leidas < colaHeredada && lote[leidas].ts < EPOCA_MINIMA) lote[leidas].ts = 0;
      fin[leidas] = f.position();
      leidas++;
    }
    f.close();
    if (leidas == 0) {
      colaPendiente = 0;
      return;
    }
  }

  int hechas = 0;    // enviadas o descartadas por ilegibles
  int enviadas = 0;
  bool fallo = false;
  while (hechas < leidas) {
    if (valida[hechas]) {
      estadoSheetsWeb = "Enviando...";
      ledSensor.encender();
      String motivo;
      bool ok = enviarLecturaHttp(lote[hechas], motivo);
      ledSensor.apagar();
      if (!ok) {
        estadoSheetsWeb = "Error envío";
        errorEnvio = true;
        registrarEvento("Cola: envio bloqueado (" + motivo + ")");
        fallo = true;
        break; // se reintenta desde esta lectura en el próximo ciclo
      }
      enviadas++;
    }
    hechas++;
  }

  if (hechas > 0) {
    recortarCola(fin[hechas - 1], hechas);
    registrarEvento("Cola: reenviadas " + String(enviadas) + " (" + String(colaPendiente) + " pendientes)");
  }
  if (!fallo) {
    estadoSheetsWeb = "OK";
    errorEnvio = false;
  }
}

// Petición de reenvío inmediato desde el panel (botón "Reintentar Envío")
volatile bool reenviarYa = false;

// Tarea dedicada a los envíos: pila propia (12 KB) para el handshake TLS.
void tareaEnvio(void* param) {
  Lectura lec;
  unsigned long ultimoDrenaje = 0;
  bool envioFallando = false;
  unsigned long conectadoDesde = 0;   // 0 = sin conexión

  for (;;) {
    if (!sendToSheetsEnabled) {
      estadoSheetsWeb = "Pausado";
      errorEnvio = false;
      reenviarYa = false;
      vTaskDelay(pdMS_TO_TICKS(500));
      continue;
    }
    if (Actualizador::descargando()) {   // las lecturas esperan en la cola
      vTaskDelay(pdMS_TO_TICKS(500));
      continue;
    }
    if (WiFi.status() != WL_CONNECTED) {
      conectadoDesde = 0;
      vTaskDelay(pdMS_TO_TICKS(1000));
      continue;
    }
    if (conectadoDesde == 0) conectadoDesde = max(1UL, millis());
    // Dar hasta 60 s a NTP: con la hora válida, las lecturas tomadas sin ella
    // se envían con su hora real. Si NTP no responde se envían sin fecha.
    if (!tiempoSincronizado() && millis() - conectadoDesde < 60000) {
      vTaskDelay(pdMS_TO_TICKS(500));
      continue;
    }

    // 1) Lectura recién tomada por el loop
    if (colaEnvio && xQueueReceive(colaEnvio, &lec, pdMS_TO_TICKS(1000)) == pdTRUE) {
      estadoSheetsWeb = "Enviando...";
      ledSensor.encender();
      String motivo;
      bool ok = false;
      for (int intento = 0; intento < 3 && !ok; intento++) {
        ok = enviarLecturaHttp(lec, motivo);
        if (!ok) vTaskDelay(pdMS_TO_TICKS(3000));
      }
      ledSensor.apagar();
      if (ok) {
        if (envioFallando) {
          registrarEvento("Sheets: envio recuperado");
          envioFallando = false;
        }
        errorEnvio = false;
        estadoSheetsWeb = "OK";
      } else {
        if (!envioFallando) {
          registrarEvento("Sheets: fallo de envio (" + motivo + ")");
          envioFallando = true;
        }
        estadoSheetsWeb = "Error envío";
        errorEnvio = true;
        encolarLectura(lec); // conservar la lectura
      }
      continue;
    }

    // 2) Sin lecturas nuevas: reenviar lote pendiente cada 15 s
    if (colaPendiente > 0 && (reenviarYa || millis() - ultimoDrenaje >= 15000)) {
      reenviarYa = false;
      ultimoDrenaje = millis();
      drenarLotePendientes();
    }
  }
}

// Encola una lectura para que la tarea de envío la publique.
void encolarParaEnvio(const Lectura& lec) {
  if (!sendToSheetsEnabled) return;
  if (!colaEnvio || xQueueSend(colaEnvio, &lec, 0) != pdTRUE) {
    encolarLectura(lec); // cola en RAM llena: respaldo en LittleFS
  }
}

// Pasa a LittleFS las lecturas que esperan en RAM, antes de un reinicio.
void respaldarLecturasEnRam() {
  Lectura lec;
  while (colaEnvio && xQueueReceive(colaEnvio, &lec, 0) == pdTRUE) encolarLectura(lec);
}

// Toda lectura cuyo envío falla queda en la cola offline, así que reintentar es
// vaciarla ya, sin esperar al próximo ciclo ni repetir lecturas ya enviadas.
void reintentarEnvioAhora() {
  if (!sendToSheetsEnabled) return;
  if (colaPendiente <= 0) {
    registrarEvento("Reintento: no hay lecturas pendientes");
    return;
  }
  reenviarYa = true;
  estadoSheetsWeb = "Reintentando...";
}

// --- VIGILANCIA DE LA RED ---
// El WiFi puede figurar como conectado sin que llegue nada. Cada minuto se hace
// ping al router; también cuenta como señal un envío confirmado o una visita al
// panel. Los límites están en VigilanteRed.h.
volatile bool senalRed = false;          // desde la última comprobación
volatile bool redComprobada = false;     // alguna vez desde el arranque
volatile bool routerRespondio = false;
String ultimoFallo = "Ninguno";          // se conserva en NVS

void marcarSenalRed() {
  senalRed = true;
  redComprobada = true;
}

// A diferencia del registro de eventos, sobrevive a los apagones. Solo se llama
// desde setup() y loop().
void guardarFallo(const String& texto) {
  ultimoFallo = obtenerFecha() + " " + obtenerHora() + "  " + texto;
  Preferences nvs;
  nvs.begin("red", false);
  nvs.putString("fallo", ultimoFallo);
  nvs.end();
}

void enviarPing() {
  esp_ping_config_t cfg = ESP_PING_DEFAULT_CONFIG();
  cfg.count = 4;
  cfg.target_addr.type = IPADDR_TYPE_V4;
  cfg.target_addr.u_addr.ip4.addr = (uint32_t)WiFi.gatewayIP();
  esp_ping_callbacks_t avisos = {};
  avisos.on_ping_success = [](esp_ping_handle_t, void*) {
    routerRespondio = true;
    marcarSenalRed();
  };
  avisos.on_ping_end = [](esp_ping_handle_t sesion, void*) { esp_ping_delete_session(sesion); };
  esp_ping_handle_t sesion;
  if (esp_ping_new_session(&cfg, &avisos, &sesion) == ESP_OK) esp_ping_start(sesion);
}

void vigilarRed() {
  static VigilanteRed vigilante;
  static bool leido = false, routerFiable = false, yaReinicio = false;
  static bool pingEnviado = false;
  static unsigned long ultima = 0;

  if (WiFi.status() != WL_CONNECTED || Actualizador::descargando()) {
    pingEnviado = false;
    return;
  }
  if (pingEnviado && millis() - ultima < 60000) return;
  ultima = millis();

  if (!leido) {
    leido = true;
    Preferences nvs;
    nvs.begin("red", true);
    routerFiable = nvs.getBool("ping", false);
    yaReinicio = nvs.getBool("reinicio", false);
    nvs.end();
  }
  if (pingEnviado) {
    bool senal = senalRed;
    if ((routerRespondio && !routerFiable) || (senal && yaReinicio)) {
      // Si tras reiniciar hay red pero el router sigue callado, es que no
      // contesta a los ping (se cambió de router): deja de ser referencia.
      routerFiable = routerRespondio;
      if (senal) yaReinicio = false;
      Preferences nvs;
      nvs.begin("red", false);
      nvs.putBool("ping", routerFiable);
      nvs.putBool("reinicio", yaReinicio);
      nvs.end();
    }
    AccionRed accion = vigilante.comprobar(senal, routerFiable, yaReinicio);
    if (accion == AccionRed::Reconectar) {
      registrarEvento("Red: el router no responde, se reconecta el WiFi");
      guardarFallo("El router no respondia; se reconecto el WiFi");
      pingEnviado = false;
      WiFi.reconnect();
      return;
    }
    if (accion == AccionRed::Reiniciar) {
      guardarFallo("El router no respondia; se reinicio la estacion");
      Preferences nvs;
      nvs.begin("red", false);
      nvs.putBool("reinicio", true);
      nvs.end();
      respaldarLecturasEnRam();
      ESP.restart();
    }
  }
  senalRed = false;
  pingEnviado = true;
  enviarPing();
}

// --- ACCESO A LOS SENSORES ---
// Cada sensor se reinicializa cuando falla, para que se recupere solo si
// estaba ausente al arrancar o si se reconecta después.
bool iniciarBmp() {
  for (uint8_t dir = 0x76; dir <= 0x77; dir++) {
    if (bmp.begin(dir)) {
      bmpDireccion = dir;
      return true;
    }
  }
  return false;
}

// La librería del BMP280 no informa de los errores de I2C, así que antes de
// leer se comprueba que responda y siga en modo normal (tras un corte de
// alimentación vuelve en modo reposo y sin configurar).
bool bmpOperativo() {
  Wire.beginTransmission(bmpDireccion);
  Wire.write(0xF4); // registro ctrl_meas; los bits 0-1 son el modo
  if (Wire.endTransmission() != 0) return false;
  if (Wire.requestFrom(bmpDireccion, (uint8_t)1) != 1) return false;
  return (Wire.read() & 0x03) == 0x03;
}

bool leerAht(float& t, float& h) {
  if (!ahtListo) ahtListo = aht.iniciar();
  if (ahtListo) ahtListo = aht.leer(t, h);
  return ahtListo;
}

bool leerBmp(float& p) {
  if (!bmpListo || !bmpOperativo()) bmpListo = iniciarBmp();
  if (!bmpListo) return false;
  p = bmp.readPressure() / 100.0F;
  bmpListo = bmpOperativo(); // si se perdió durante la lectura, p no es fiable
  return bmpListo;
}

// --- LECTURA DE SENSORES (validación corregida para altitud) ---
void leerSensor() {
  static bool sensorEnError = false;
  for (int intento = 0; intento < 3; intento++) {
    float t, h, p;

    if (leerAht(t, h) && leerBmp(p) &&
        p >= 600 && p <= 1100 &&
        t >= -20 && t <= 60 &&
        h >= 0 && h <= 100) {
      
      temperature = t;
      humidity = h;
      pressure = p;
      
      heatIndex = calcularHeatIndex(temperature, humidity);
      dewPoint = calcularDewPoint(temperature, humidity);
      altitude = 44330.0f * (1.0f - powf(pressure / 1013.25f, 0.1903f));

      verificarCambioDeDia();
      actualizarHistorial(temperature, humidity);
      actualizarRecords(temperature, humidity, pressure);
      registrarMuestraPres(pressure);
      evaluarAlertas();

      if (sensorEnError) {
        registrarEvento("Sensor: lectura recuperada");
        sensorEnError = false;
      }
      errorSensor = false;
      estadoSensorWeb = "OK";
      
      lastTemp = temperature;
      lastHum = humidity;
      lastPres = pressure;
      lecturaValida = true;

      // La tarea de envío publica la lectura (el bucle no hace red)
      encolarParaEnvio({ marcaTiempo(), temperature, humidity, pressure });
      return;
    }
    
    if (intento < 2) {
      delay(200);
    }
  }
  
  if (lecturaValida) {
    temperature = lastTemp;
    humidity = lastHum;
    pressure = lastPres;
    estadoSensorWeb = "Sensor recuperando";
  } else {
    estadoSensorWeb = "Error sensor";
  }
  if (!sensorEnError) {
    registrarEvento("Sensor: error de lectura");
    sensorEnError = true;
  }
  errorSensor = true;
}

void configModeCallback (WiFiManager *myWiFiManager) {
  for(int i=0; i<3; i++) {
    digitalWrite(12, HIGH); digitalWrite(14, HIGH); digitalWrite(27, HIGH); delay(200);
    digitalWrite(12, LOW); digitalWrite(14, LOW); digitalWrite(27, LOW); delay(200);
  }
  digitalWrite(12, HIGH); 
}

// Secuencia de LEDs durante la OTA: uno, otro, otro y los tres encendidos.
// En la OTA local el loop está detenido y se avanza desde los avisos de
// progreso; en la descarga desde GitHub se avanza desde el propio loop.
void mostrarProgresoOTA() {
  int paso = (millis() / 200) % 4;
  digitalWrite(12, paso == 0 || paso == 3);
  digitalWrite(14, paso == 1 || paso == 3);
  digitalWrite(27, paso == 2 || paso == 3);
}

void configurarOTA() {
  ArduinoOTA.setHostname("estacion-clima");
  ArduinoOTA.setPassword(webClave.c_str());   // la misma del panel web
  ArduinoOTA.onStart([]() {
    esp_task_wdt_reset();
  });
  ArduinoOTA.onProgress([](unsigned int progress, unsigned int total) {
    esp_task_wdt_reset();
    mostrarProgresoOTA();
  });
  ArduinoOTA.onError([](ota_error_t error) {
    ledWifi.apagar(); ledSensor.apagar(); ledError.apagar();
    // apagar() cancela el modo del LED WiFi: restaurarlo
    if (WiFi.status() == WL_CONNECTED) ledWifi.pulsar(3000, 10);
    else ledWifi.parpadear(100);
    registrarEvento("OTA: fallo (codigo " + String((int)error) + ")");
  });
  ArduinoOTA.onEnd([]() {
    esp_task_wdt_reset();
  });
  ArduinoOTA.begin();
  MDNS.begin("estacion-clima");
}


void setup() {
  mutexDatos = xSemaphoreCreateMutex();   // antes de cualquier registrarEvento()
  mutexCola = xSemaphoreCreateMutex();
  mutexTls = xSemaphoreCreateMutex();
  Serial.begin(115200);
  registrarEvento("Arranque - firmware " + String(firmwareVersion) + " (" + String(firmwareBuildDate) + ")");
  {
    Preferences nvs;
    nvs.begin("red", false);
    ultimoFallo = nvs.getString("fallo", "Ninguno");
    nvs.end();
  }
  Actualizador::iniciar();
  cargarCredenciales();
  Wire.begin(21, 22); 
  ahtListo = aht.iniciar();
  if (!ahtListo) Serial.println("Fallo AHT20");
  bmpListo = iniciarBmp();
  if (!bmpListo) Serial.println("Fallo BMP280");
  
  for(int d=0; d<4; d++) {
    for(int i=0; i<24; i++) { 
        tempHistory[d][i] = NAN; 
        humHistory[d][i] = NAN; 
    }
  }

  preferences.begin("config", true);
  intervaloEnvio = preferences.getULong("intervalo", 10000);
  sendToSheetsEnabled = preferences.getBool("enviar", true);
  preferences.end();

  // URL de Google Sheets: la guardada en NVS o, si no existe, la de config.h
  preferences.begin("sheets", true);
  sheetsUrlActual = preferences.getString("url", "");
  preferences.end();
  if (sheetsUrlActual.length() == 0) {
    sheetsUrlActual = GOOGLE_SCRIPT_URL;
    if (sheetsUrlActual.length() > 0) {
      // Guardarla: las releases públicas no traen la URL compilada
      preferences.begin("sheets", false);
      preferences.putString("url", sheetsUrlActual);
      preferences.end();
    }
  }

  cargarAlertas();
  cargarZonaHoraria();
  cargarModoEco();
  inicializarFS();

  WiFiManager wm;
  wm.setAPCallback(configModeCallback);
  wm.setConfigPortalTimeout(180);
  if (!wm.autoConnect("Estacion-Clima-Config")) {
    // Sin red guardada no hay nada que hacer salvo reabrir el portal. Con red
    // guardada (p. ej. el router tarda tras un apagón) se sigue sin conexión:
    // se mide, se guarda en la cola y el loop reintenta el WiFi.
    if (!wm.getWiFiIsSaved()) ESP.restart();
    WiFi.mode(WIFI_STA);
    WiFi.begin();
    registrarEvento("WiFi: sin conexion al arrancar, se sigue midiendo");
  }
  WiFi.setAutoReconnect(true);

  if (WiFi.status() == WL_CONNECTED) {
    WiFi.setSleep(true);   // Ahorro de energía en radio WiFi (Modem-Sleep)
    ledWifi.pulsar(3000, 10);
    estadoWifiWeb = "Conectado";
  } else {
    ledWifi.parpadear(100);
    estadoWifiWeb = "Reconectando...";
  }
  configTime(gmtOffset_sec, daylightOffset_sec, ntpServer);

  WiFi.onEvent([](WiFiEvent_t event, WiFiEventInfo_t info) {
    // Este evento se repite en cada reintento fallido: avisar solo la primera vez
    if (strcmp(estadoWifiWeb, "Conectado") != 0) return;
    Serial.println("WiFi perdido. Intentando reconectar...");
    estadoWifiWeb = "Reconectando...";
    ledWifi.parpadear(100);
    registrarEvento("WiFi: conexion perdida");
  }, WiFiEvent_t::ARDUINO_EVENT_WIFI_STA_DISCONNECTED);

  WiFi.onEvent([](WiFiEvent_t event, WiFiEventInfo_t info) {
    Serial.println("WiFi conectado. IP: " + WiFi.localIP().toString());
    WiFi.setSleep(true);   // Ahorro de energía en radio WiFi (Modem-Sleep)
    configTime(gmtOffset_sec, daylightOffset_sec, ntpServer);
    ledWifi.pulsar(3000, 10);
    estadoWifiWeb = "Conectado";
    registrarEvento("WiFi: conectado, IP " + WiFi.localIP().toString());
  }, WiFiEvent_t::ARDUINO_EVENT_WIFI_STA_GOT_IP);

  delay(2000); 
  verificarCambioDeDia();

  configurarOTA();
  setupWeb();

  // Tarea dedicada a los envíos (pila amplia para el handshake TLS)
  colaEnvio = xQueueCreate(8, sizeof(Lectura));
  xTaskCreatePinnedToCore(tareaEnvio, "envio", 12288, NULL, 1, NULL, 1);

  esp_task_wdt_init(30, true);
  esp_task_wdt_add(NULL);
  
  leerSensor();
}

void loop() {
  esp_task_wdt_reset(); 
  ArduinoOTA.handle();  
  server.handleClient(); 
  
  static unsigned long tiempoSinWiFi = 0;
  if (WiFi.status() != WL_CONNECTED) {
    if (tiempoSinWiFi == 0) tiempoSinWiFi = millis();
    else if (millis() - tiempoSinWiFi > 30000) { // margen para que un intento en curso termine
      Serial.println("Reintentando conexión WiFi forzada...");
      WiFi.reconnect();
      tiempoSinWiFi = millis();
    }
  } else {
    tiempoSinWiFi = 0;
  }

  vigilarRed();

  // Reintentar NTP (1 vez por minuto) hasta conseguir una hora válida.
  static unsigned long ultimoIntentoNTP = 0;
  if (!tiempoSincronizado() && millis() - ultimoIntentoNTP >= 60000) {
    ultimoIntentoNTP = millis();
    configTime(gmtOffset_sec, daylightOffset_sec, ntpServer);
  }
  
  // También aquí, para que el historial cambie de día aunque fallen los sensores
  verificarCambioDeDia();

  // Auto-actualización: aquí solo se decide cuándo; la red va en su tarea
  Actualizador::procesar();

  static bool mostrabaDescarga = false;
  if (Actualizador::descargando()) {
    mostrabaDescarga = true;
    mostrarProgresoOTA();
  } else {
    if (mostrabaDescarga) {
      mostrabaDescarga = false;
      ledSensor.apagar();
    }
    ledWifi.actualizar(); ledSensor.actualizar(); actualizarLedError();
  }

  // Los envíos y el reenvío de la cola los hace la tarea 'envio';
  // aquí solo se toman lecturas al ritmo del intervalo configurado.
  static unsigned long lastSendTime = 0;
  if (millis() - lastSendTime >= intervaloEnvio) {
    lastSendTime = millis();
    leerSensor();
  }
}