#ifndef FIRMWARE_UPDATER_H
#define FIRMWARE_UPDATER_H

#include <Arduino.h>

// Auto-actualización desde GitHub Releases. Con -D AUTO_UPDATE_GITHUB=0 en
// build_flags queda fuera del firmware (la OTA local sigue disponible).
#ifndef AUTO_UPDATE_GITHUB
#define AUTO_UPDATE_GITHUB 1
#endif

namespace Actualizador {
  // Al principio de setup(): detecta si hubo rollback y vigila un arranque nuevo.
  void iniciar();
  // En cada vuelta de loop(): confirma el arranque y lanza las consultas.
  void procesar();

  // true mientras se descarga e instala; la tarea de envíos debe esperar.
  bool descargando();

  bool habilitada();
  void habilitar(bool activa);   // se guarda en NVS
  void buscarAhora();            // consulta pedida desde el panel

  const char* estado();          // texto para el panel
  int progreso();                // 0-100 durante la descarga
  String versionRemota();        // última versión vista en GitHub ("" si ninguna)
}

#endif
