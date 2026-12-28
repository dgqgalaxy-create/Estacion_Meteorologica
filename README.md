# Estacion Meteorologica

Firmware para un ESP32 que lee temperatura, humedad y presion atmosferica,
calcula indicadores meteorologicos y publica los datos en una interfaz web
local. Tambien puede enviar cada lectura a Google Sheets mediante un Google
Apps Script.

## Guia rapida (primer arranque)

1. Clona el repositorio y abre la carpeta con PlatformIO (VS Code).
2. Crea `include/config.h` (instrucciones en [Instalacion](#instalacion)) con
   la URL de tu Google Apps Script y las credenciales de acceso.
3. Conecta el ESP32 por USB, averigua el puerto con `pio device list` y ponlo
   en `upload_port` del entorno `[env:usb]` de `platformio.ini`.
4. Carga el firmware por cable: `pio run -e usb -t upload`.
5. Conecta un celular o PC a la red WiFi `Estacion-Clima-Config` y completa el
   portal para guardar tu red WiFi.
6. Abre `http://estacion-clima.local/` (o la IP que muestra el monitor serie).
   Entra con el usuario y contrasena que pusiste en `include/config.h`.
7. Desde el panel ajusta el intervalo de envio (en segundos) y la zona horaria.
8. Futuras actualizaciones por WiFi: `pio run -t upload`.

## Caracteristicas

- Lectura de un sensor AHT20 (temperatura y humedad).
- Lectura de un BMP280 (presion y altitud estimada).
- Calculo de sensacion termica y punto de rocio.
- Tendencia de presion (subiendo/estable/bajando en hPa/h).
- Alertas configurables por umbrales de temperatura y humedad (persistidas en NVS).
- Historial de hasta cuatro dias y registros maximos/minimos en memoria.
- Cola offline optimizada: si no hay WiFi o el envio falla, las lecturas se guardan en
  LittleFS y se reenvian en lotes de hasta 5 lecturas a Google Sheets al reconectar,
  minimizando el desgaste de la memoria Flash.
- Eficiencia energetica y gestion termica: frecuencia de CPU optimizada a 160 MHz,
  soporte de WiFi Modem-Sleep y Modo Eco configurable desde el panel (80 MHz) para
  minimizar consumo de bateria y disipacion de calor.
- Particionado ampliado (`min_spiffs.csv`): 1.9 MB por particion de aplicacion OTA
  (ocupando solo ~60% de Flash y dejando ~800 KB libres para futuras expansiones).
- Panel web responsive servido directamente por el ESP32, con pagina de
  diagnostico (RAM, reinicios, motivo de reset, log de eventos).
- Actualizacion automatica del panel mediante `/api/current` y `/data.json`.
- Configuracion WiFi con WiFiManager.
- Intervalo de lectura/envio configurable entre 5 y 86400 segundos (hasta 24 horas).
- Envio con reintentos a Google Sheets.
- URL de Google Sheets configurable desde el panel y persistida en NVS.
- Auto-actualizacion desde GitHub Releases, verificada con SHA-256 y con vuelta
  automatica a la version anterior si la nueva no arranca bien. Se puede pausar.
- Actualizacion manual por WiFi (ArduinoOTA con contrasena, nombre
  `estacion-clima`) o por cable USB.
- Panel web y actualizacion OTA protegidos con usuario y contrasena.
- Zona horaria configurable desde el panel (persistida en NVS).
- Persistencia en NVS del intervalo de envio, de los umbrales de alerta, de la
  zona horaria y de la URL de Google Sheets.

## Hardware y conexiones

| Componente | ESP32 |
| --- | --- |
| SDA de AHT20 y BMP280 | GPIO 21 |
| SCL de AHT20 y BMP280 | GPIO 22 |
| LED de estado WiFi | GPIO 12 |
| LED de estado del sensor/envio | GPIO 14 |
| LED de error | GPIO 27 |
| Alimentacion de sensores | 3.3 V |
| Tierra de sensores | GND |

El BMP280 se busca primero en la direccion I2C `0x76` y despues en `0x77`.
El AHT20 debe estar conectado al mismo bus I2C.

## Estados de los LEDs

Los LEDs se controlan con logica activa: encendido significa nivel HIGH en el
GPIO correspondiente. El parpadeo no bloquea el funcionamiento del equipo.

| LED | GPIO | Estado | Interpretacion |
| --- | ---: | --- | --- |
| WiFi | 12 | Pulso breve: 10 ms encendido y 3 s apagado | Conectado a la red WiFi |
| WiFi | 12 | Parpadeo rapido, cambio cada 100 ms | WiFi desconectado o intentando reconectar |
| WiFi, sensor y error | 12, 14, 27 | Los tres parpadean cada 200 ms durante 3 ciclos | El ESP32 esta entrando en el portal de configuracion WiFi |
| WiFi | 12 | Encendido fijo despues de la secuencia anterior | Portal `Estacion-Clima-Config` activo |
| Sensor/envio | 14 | Encendido fijo durante una peticion | Envio de datos a Google Sheets en curso |
| Sensor/envio | 14 | Apagado | No hay un envio activo |
| Error | 27 | Parpadeo rapido, cambio cada 100 ms | Lectura invalida o fallo temporal de un sensor |
| Error | 27 | Parpadeo, cambio cada 200 ms | Se agotaron los reintentos de envio a Google Sheets |
| Error | 27 | Apagado | Lectura valida y ultimo envio correcto, o no hay error activo |
| WiFi, sensor y error | 12, 14, 27 | Secuencia: uno, otro, otro y los tres encendidos | Actualizacion OTA de firmware en curso |

Durante un fallo temporal de sensor, si existe una lectura valida anterior, el
panel muestra `Sensor recuperando` y conserva ese ultimo valor mientras el LED
de error parpadea. Al recuperar una lectura correcta, el LED de error se apaga.

## Requisitos

- ESP32 compatible con la definicion `esp32dev`.
- PlatformIO Core o Visual Studio Code con la extension PlatformIO.
- Cable USB para la primera carga.
- Sensores AHT20 y BMP280 conectados.
- Red WiFi de 2.4 GHz.

## Instalacion

1. Clona el repositorio y abre la carpeta en PlatformIO:

   ```bash
   git clone https://github.com/dgqgalaxy-create/Estacion_Meteorologica.git
   cd Estacion_Meteorologica
   ```

2. Copia `include/config.example.h` como `include/config.h` y pon tus valores.
   Este archivo esta excluido de Git; la plantilla no, asi que no escribas nada
   privado en ella.

   ```bash
   cp include/config.example.h include/config.h
   ```

   ```cpp
   // URL del despliegue de Google Apps Script (sustituye TU_ID por tu ID real).
   #define GOOGLE_SCRIPT_URL "https://script.google.com/macros/s/TU_ID/exec"

   // Credenciales del panel web y de la OTA local.
   // Elige una contrasena propia: quien la conozca puede cambiar el firmware.
   #define WEB_USERNAME "admin"
   #define WEB_PASSWORD "CAMBIA_ESTA_CLAVE"
   ```

   Al arrancar, el equipo guarda estos valores en su memoria (NVS). Las releases
   publicas llevan los campos vacios, y un campo vacio conserva lo guardado.
   La URL de `config.h` solo se usa si el equipo no tiene ninguna; despues se
   cambia desde el panel. Si un equipo no tiene contrasena guardada, genera una
   aleatoria y la muestra en el monitor serie.

3. Compila el proyecto. PlatformIO descargara automaticamente las
   dependencias declaradas en `platformio.ini`:

   ```bash
   pio run
   ```

4. Conecta el ESP32 por USB. Averigua el nombre del puerto con:

   ```bash
   pio device list
   ```

   (Ejemplos tipicos: `/dev/ttyUSB0` en Linux, `/dev/cu.usbserial-*` en macOS,
   `COM3` en Windows). Ponlo en `upload_port` del entorno `[env:usb]` de
   `platformio.ini` y realiza la primera carga por cable:

   ```bash
   pio run -e usb -t upload
   ```

5. Abre el monitor serie a 115200 baudios:

   ```bash
   pio device monitor -b 115200
   ```

## Configuracion WiFi

En el primer arranque, o cuando no existan credenciales guardadas, el ESP32
crea una red WiFi llamada `Estacion-Clima-Config`. Conecta un telefono o
computadora a esa red y completa el portal de configuracion de WiFi.

El portal permanece disponible durante 180 segundos. Las credenciales se
guardan en el ESP32. Para borrarlas, usa el boton **Borrar WiFi** del menu **Ajustes** del panel web
o elimina las credenciales y reinicia el dispositivo.

Si hay una red guardada pero no esta disponible al arrancar (por ejemplo, el
router tarda tras un apagon), el portal se abre 180 segundos y despues el equipo
sigue sin conexion: mide, guarda las lecturas en la cola offline y reintenta el
WiFi. Para volver a abrir el portal, reinicia el equipo.

Una vez por minuto comprueba tambien que el router responde a un ping. Tras 5
minutos sin respuesta reconecta el WiFi y a los 15 se reinicia; si eso no lo
arregla, el siguiente reinicio espera 2 horas. Un router que nunca contesta al
ping no activa esta vigilancia. El ultimo fallo se guarda y aparece en el
diagnostico aunque se vaya la luz.

Cuando la conexion es correcta, el dispositivo configura NTP usando
`pool.ntp.org` y la zona horaria guardada (UTC-6 por defecto, ajustable desde
el panel web).

## Uso del panel web

El firmware sirve el panel en el puerto HTTP 80. Abre en el navegador la IP
mostrada en el monitor serie o la direccion:

```text
http://estacion-clima.local/
```

El nombre mDNS puede no funcionar en algunas redes; en ese caso usa la IP
local del ESP32.

Al abrir el panel, el navegador pedira usuario y contrasena: son los definidos
en `include/config.h`.

Desde el panel puedes:

- Ver temperatura, humedad, presion, altitud, sensacion termica, punto de
  rocio y tendencia de presion.
- Consultar maximos y minimos del dia.
- Activar o pausar el envio a Google Sheets.
- Configurar umbrales de alerta de temperatura y humedad.
- Configurar la URL de Google Sheets.
- Cambiar el intervalo de lectura/envio entre 5 y 86400 segundos (hasta 24 horas).
- Cambiar la zona horaria (diferencia con UTC en horas).
- Reenviar de inmediato las lecturas pendientes.
- Ver una pagina de diagnostico (RAM, motivo de reinicio, WiFi, log de eventos).
- Borrar las credenciales WiFi.

### Endpoints

Las rutas que cambian algo solo admiten `POST` y rechazan peticiones originadas
en otros sitios web. Ejemplo desde una terminal:

```bash
curl -u admin:TU_CLAVE -d segundos=30 http://estacion-clima.local/setinterval
```

| Ruta | Funcion |
| --- | --- |
| `/` | Panel web principal |
| `/api/current` | Lectura actual, tendencia, alertas y estados en JSON |
| `/api/diag` | Diagnostico (RAM, reset, WiFi, log de eventos) en JSON |
| `/data.json` | Historial de temperatura y humedad |
| `POST /toggle` | Activa o pausa el envio |
| `POST /setinterval` (`segundos=30`) | Guarda un nuevo intervalo |
| `POST /settimezone` (`horas=-6`) | Guarda la zona horaria (diferencia con UTC en horas) |
| `POST /setsheetsurl` (`url=...`) | Guarda la URL de Google Sheets en NVS |
| `POST /setalerts` (`...`) | Guarda umbrales de alerta (`on`, `tmax`, `tmin`, `hmax`, `hmin`) |
| `POST /seteco` (`eco=1`) | Activa o desactiva el Modo Eco (80 MHz frente a 160 MHz) |
| `POST /retry` | Reenvia ya las lecturas pendientes de la cola |
| `POST /autoupdate` (`activa=1`) | Activa la auto-actualizacion; sin `activa=1`, la pausa |
| `POST /checkupdate` | Busca una version nueva ahora (minimo 5 minutos entre busquedas) |
| `POST /resetwifi` | Borra la configuracion WiFi y reinicia |

## Google Sheets

El ESP32 realiza una peticion `POST` con contenido
`application/x-www-form-urlencoded` a `GOOGLE_SCRIPT_URL`. Los campos enviados
son:

```text
temp=25.4&hum=58.2&pres=1013.6&ts=1767000000
```

`ts` es la hora de la medicion en segundos desde 1970 (UTC). Permite que las
lecturas reenviadas desde la cola offline conserven su hora real. No se envia si
no se conoce la hora de la lectura (NTP inaccesible, o lectura sin hora de un
arranque anterior).

Ejemplo de Apps Script (guarda fecha, temperatura, humedad y presion en la
primera hoja):

```javascript
function doPost(e) {
  var p = e.parameter;
  var fecha = p.ts ? new Date(Number(p.ts) * 1000) : new Date();
  SpreadsheetApp.getActiveSpreadsheet().getSheets()[0]
    .appendRow([fecha, Number(p.temp), Number(p.hum), Number(p.pres)]);
  return ContentService.createTextOutput("OK");
}
```

**Importante:** `doPost` debe terminar con `return ContentService...`. El
firmware solo da por buena una lectura cuando Google confirma que el script
termino y devolvio una respuesta. Si no devuelve nada, la lectura se considera
fallida y se reenvia, lo que duplicaria filas. Tras modificar el script, publica
una version nueva del despliegue existente para conservar la URL.

El Apps Script debe estar desplegado como aplicacion web con acceso
"Any user" (cualquier usuario), porque el ESP32 no envia credenciales de Google.
La aplicacion hace hasta tres intentos cuando un envio falla; despues marca el
estado como error y permite reintentarlo desde el panel.

La URL del Apps Script se guarda en NVS y se puede cambiar desde el panel
(`/setsheetsurl`); `include/config.h` solo se usa como valor inicial en el
primer arranque.

Si el WiFi esta caido o un envio agota sus reintentos, la lectura se guarda en
una cola offline (`/cola.csv` en LittleFS, hasta 200 lecturas) y se reenvia
automaticamente (5 por ciclo de 15 s) cuando hay conexion y el envio esta
activado. El numero de lecturas pendientes se muestra en `/api/current` y en
la pagina de diagnostico.

## Actualizacion del firmware

### Automatica desde GitHub

Dos minutos despues de conectar al WiFi y luego cada 6 horas, el equipo consulta
la ultima release de este repositorio. Solo instala una version estrictamente
mayor que la suya, y sigue midiendo y atendiendo el panel mientras tanto. Los
envios a Google Sheets se pausan durante la descarga; las lecturas esperan en la
cola.

- La conexion HTTPS se valida con los certificados raiz incluidos en el firmware.
- Se comprueban tamano y SHA-256 antes de activar la particion. Ante cualquier
  fallo sigue la version actual y se reintenta en el siguiente ciclo.
- La version nueva queda a prueba hasta que funciona 60 segundos con WiFi y se
  comprueba que la red responde. Si se
  reinicia antes, o no lo consigue en 10 minutos, vuelve la anterior. Tras dos
  fallos, esa version ya no se reinstala sola (el boton del panel si lo permite).
  Esta prueba tambien se aplica a las cargas por ArduinoOTA.
- Se pausa con **Auto-actualizar** en el panel. Para excluirla del firmware, usa
  `-D AUTO_UPDATE_GITHUB=0` en `platformio.ini`.

Limitacion: el core no comprueba la fecha de caducidad de los certificados. Y
quien controle la cuenta de GitHub puede publicar firmware para el equipo:
protegela con verificacion en dos pasos.

#### Publicar una version

1. Cambia `FIRMWARE_VERSION` en `platformio.ini` y sube el cambio a `master`.
2. En GitHub, abre **Actions > Publicar release > Run workflow**, deja la rama
   `master` y confirma. Compila esa version, crea el tag y publica la release.

Si usas Git en tu equipo, subir el tag hace lo mismo:

```bash
git tag v1.5.5
```

```bash
git push origin v1.5.5
```

El workflow `release.yml` compila con la version del tag y publica
`.pio/build/esp32dev/firmware.bin`: solo la aplicacion, que es lo que necesita la
OTA (`bootloader.bin` y `partitions.bin` no se publican). Rechaza tags que no
superen la ultima release. No necesita secrets.

#### Probar sin riesgo

Con una release ya publicada (por ejemplo v1.5.0), carga por USB el mismo codigo
haciendose pasar por una version anterior:

```bash
FIRMWARE_VERSION=1.4.9 pio run -e usb -t upload
```

En el monitor serie debe verse, en unos dos minutos:

```text
[AutoOTA] buscando actualizacion
[AutoOTA] Instalada 1.4.9, publicada v1.5.0
[AutoOTA] descargando v1.5.0
[AutoOTA] Descargando v1.5.0: 10% (...)
[AutoOTA] v1.5.0 verificada e instalada, reiniciando
[AutoOTA] version 1.5.0 a prueba
[AutoOTA] version 1.5.0 confirmada
```

Abre el monitor justo despues de la carga y no lo cierres: abrirlo suele reiniciar
el ESP32, y un reinicio durante la prueba hace volver a la version anterior.

Para probar la vuelta atras, desconecta la alimentacion antes de "confirmada": al
encender debe aparecer `v1.5.0 no arranco bien; recuperada la version 1.4.9`.

#### Recuperar por USB

Conecta el cable y carga una version que funcione; conserva WiFi, credenciales y
ajustes:

```bash
pio run -e usb -t upload
```

Si ni asi arranca, borra toda la memoria y vuelve a cargar con tu `config.h`.
Esto elimina WiFi, credenciales, ajustes y lecturas pendientes:

```bash
pio run -e usb -t erase
```

Si no entra en modo de carga, manten pulsado BOOT mientras empieza.

### Por WiFi (ArduinoOTA)

Despues de la primera carga por USB, el dispositivo anuncia el servicio OTA con
el nombre `estacion-clima`. Con el dispositivo en la misma red:

```bash
pio run -t upload
```

(PlatformIO usa el entorno `[env:esp32dev]` con `upload_protocol = espota`,
`upload_port = estacion-clima.local` y la contrasena `WEB_PASSWORD` de
`include/config.h`, que toma `scripts/ota_auth.py`). Si mDNS no resuelve, usa la IP local del ESP32:

```bash
pio run -t upload --upload-port 192.168.1.45
```

Si cambias `WEB_PASSWORD`, el equipo conserva la contrasena anterior hasta que
reciba el nuevo firmware. Para esa carga, indica la anterior (o usa el cable):

```bash
OTA_PASSWORD=clave_anterior pio run -t upload
```

En Windows (PowerShell), define antes la variable con
`$env:OTA_PASSWORD="clave_anterior"` y borrala al terminar.

Nota: el firmware anterior a esta version no conoce la contrasena OTA, asi que
esa primera carga siempre debe hacerse por cable USB.

### Por cable USB

Conecta el ESP32 por USB, ajusta `upload_port` del entorno `[env:usb]` en
`platformio.ini` y ejecuta:

```bash
pio run -e usb -t upload
```

El panel muestra la version instalada y la fecha/hora de compilacion de ese
firmware como **Ultima actualizacion**.

## Estructura del proyecto

```text
include/
  config.example.h  Plantilla de config.h, con valores vacios
  Aht20.h           Driver del sensor AHT20 con esperas acotadas
  FirmwareUpdater.h Auto-actualizacion desde GitHub Releases
  OtaLogica.h       Versiones, respuesta de GitHub y descarga (probable en PC)
  StatusLed.h       Control no bloqueante de los LEDs
  WebHandler.h      Declaraciones del servidor web
  WebPage.h         Interfaz HTML embebida en el firmware
  config.h          Configuracion local, no versionada
src/
  main.cpp          Sensores, WiFi, NTP, OTA y ciclo principal
  FirmwareUpdater.cpp  Consulta, instalacion, confirmacion y vuelta atras
  WebHandler.cpp    Rutas HTTP y respuestas JSON
scripts/
  ota_auth.py       Pasa a la carga OTA la contrasena de config.h
  version.py        Sustituye la version por la variable FIRMWARE_VERSION
  verificar_binario.sh  Comprueba el binario antes de publicarlo
  check_ca.py       Comprueba los certificados raiz contra GitHub
platformio.ini      Placa, framework y dependencias
.github/workflows/
  build.yml         Comprueba en GitHub que el firmware compila
  release.yml       Publica la release al subir un tag vX.Y.Z
```

## Funcionamiento interno

Al arrancar, el firmware inicializa el bus I2C y ambos sensores, recupera el
intervalo y la zona horaria guardados, conecta el WiFi y configura NTP, OTA y
el servidor web. Despues realiza una lectura inmediata.

En el ciclo principal atiende peticiones HTTP y OTA, mantiene los LEDs,
reconecta el WiFi y procesa el estado de los envios. Cuando vence el intervalo
configurado, valida las lecturas del AHT20 y BMP280, actualiza los calculos y
registros, y comienza el envio a Google Sheets. Las lecturas validas se
conservan como respaldo si un sensor falla temporalmente.

El historial y los maximos/minimos viven en memoria RAM y se reinician al
reiniciar el ESP32. Persisten en NVS el intervalo de envio, si el envio esta
pausado, la zona horaria y los umbrales de alerta; en LittleFS persiste la cola de lecturas pendientes de
Google Sheets.

## Seguridad y notas

- No publiques `include/config.h`; esta incluido en `.gitignore` y contiene la
  URL de Google Sheets y las credenciales de acceso.
- El panel web y la actualizacion OTA piden usuario y contrasena
  (`WEB_USERNAME` / `WEB_PASSWORD` en `include/config.h`). Usa una
  contrasena propia y no la publiques. Versiones anteriores de este repositorio
  incluian una de ejemplo: si la conservas, cambiala.
- La autenticacion web usa Basic Auth sobre HTTP; es adecuada para una red
  local de confianza. Evita exponer el puerto 80 directamente a Internet.
- La interfaz carga Chart.js, Boxicons y la fuente Inter desde CDN; para ver
  todos los elementos visuales el navegador necesita acceso a Internet.
- Los valores de altitud usan una presion de referencia fija de 1013.25 hPa.
