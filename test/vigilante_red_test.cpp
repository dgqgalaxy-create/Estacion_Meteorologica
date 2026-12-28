// g++ -std=c++11 -Iinclude test/vigilante_red_test.cpp -o /tmp/t && /tmp/t
#include "VigilanteRed.h"
#include <stdio.h>
#include <stdlib.h>

#define COMPROBAR(x) do { if (!(x)) { printf("FALLO linea %d: %s\n", __LINE__, #x); exit(1); } } while (0)

// Minutos sin señal hasta el reinicio y reconexiones hechas antes
static int hastaReiniciar(bool yaReinicio, int& reconexiones) {
  VigilanteRed v;
  reconexiones = 0;
  for (int m = 1; m <= 1000; m++) {
    AccionRed a = v.comprobar(false, true, yaReinicio);
    if (a == AccionRed::Reconectar) reconexiones++;
    if (a == AccionRed::Reiniciar) return m;
  }
  return -1;
}

int main() {
  int r;
  COMPROBAR(hastaReiniciar(false, r) == 15 && r == 2);
  COMPROBAR(hastaReiniciar(true, r) == 120 && r == 23);

  VigilanteRed v;   // con señal, o con un router que nunca contesta, no se actúa
  for (int i = 0; i < 500; i++) COMPROBAR(v.comprobar(true, true, false) == AccionRed::Nada);
  for (int i = 0; i < 500; i++) COMPROBAR(v.comprobar(false, false, false) == AccionRed::Nada);

  VigilanteRed w;   // una sola respuesta reinicia la cuenta
  for (int i = 0; i < 4; i++) COMPROBAR(w.comprobar(false, true, false) == AccionRed::Nada);
  COMPROBAR(w.comprobar(true, true, false) == AccionRed::Nada);
  for (int i = 0; i < 4; i++) COMPROBAR(w.comprobar(false, true, false) == AccionRed::Nada);
  COMPROBAR(w.comprobar(false, true, false) == AccionRed::Reconectar);
  puts("Pruebas de VigilanteRed: OK");
}
