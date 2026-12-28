#!/usr/bin/env bash
# Comprueba que un firmware.bin puede publicarse como release.
# Uso: verificar_binario.sh <firmware.bin> <version X.Y.Z>
set -euo pipefail
BIN=$1
VERSION=$2
fallo() { echo "::error::$1"; exit 1; }

TAM=$(stat -c %s "$BIN")
echo "$BIN: $TAM bytes"
# Particion de aplicacion de min_spiffs.csv: 0x1E0000
[ "$TAM" -le 1966080 ] || fallo "No cabe en la particion OTA"
# Imagen de aplicacion: empieza por E9 y lleva su descriptor en 0x20. El
# bootloader o un binario completo no lo cumplen.
[ "$(xxd -p -l 1 "$BIN")" = "e9" ] || fallo "No es una imagen de ESP32"
[ "$(xxd -p -s 32 -l 4 "$BIN")" = "3254cdab" ] || fallo "No es una imagen de aplicacion"

TEXTOS=$(mktemp)
strings "$BIN" > "$TEXTOS"
grep -qxF "$VERSION" "$TEXTOS" || fallo "El binario no contiene la version $VERSION"
! grep -q 'script.google.com/macros/s/' "$TEXTOS" || fallo "El binario contiene una URL de Apps Script"
echo "Binario correcto: version $VERSION, sin URL de Apps Script"
