#pragma once
#include <stdint.h>

// Detecta una conexión WiFi colgada: figura como conectada, pero no llega a la
// red. Lógica pura, sin Arduino, para poder probarla en el PC.
enum class AccionRed : uint8_t { Nada, Reconectar, Reiniciar };

class VigilanteRed {
 public:
  static const uint16_t FALLOS_RECONECTAR = 5;   // comprobaciones, una por minuto
  static const uint16_t FALLOS_REINICIAR = 15;
  static const uint16_t FALLOS_REINICIAR_LENTO = 120;

  // Se llama una vez por comprobación, solo con el WiFi "conectado".
  //  haySenal:     algo respondió desde la última vez (router, Google o el panel)
  //  routerFiable: el router ha contestado a un ping alguna vez. Si nunca lo
  //                hace, su silencio no indica nada y no se actúa.
  //  yaReinicio:   el último arranque lo provocó esta vigilancia y no lo
  //                arregló; se espera más para no reiniciar en bucle.
  AccionRed comprobar(bool haySenal, bool routerFiable, bool yaReinicio) {
    if (haySenal || !routerFiable) {
      fallos = 0;
      return AccionRed::Nada;
    }
    fallos++;
    if (fallos >= (yaReinicio ? FALLOS_REINICIAR_LENTO : FALLOS_REINICIAR)) return AccionRed::Reiniciar;
    return fallos % FALLOS_RECONECTAR == 0 ? AccionRed::Reconectar : AccionRed::Nada;
  }

 private:
  uint16_t fallos = 0;
};
