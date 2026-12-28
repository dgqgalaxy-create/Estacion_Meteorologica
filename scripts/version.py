# Sustituye la version de platformio.ini por la variable de entorno
# FIRMWARE_VERSION, si existe. La usa el workflow de release (la version sale
# del tag) y sirve para simular una version antigua al probar.
import os
import re

Import("env")  # noqa: F821 (lo define PlatformIO)

version = os.environ.get("FIRMWARE_VERSION")
if version:
    if not re.fullmatch(r"\d{1,5}\.\d{1,5}\.\d{1,5}", version):
        raise SystemExit("FIRMWARE_VERSION debe tener formato X.Y.Z (sin 'v'): " + version)
    patron = r'(FIRMWARE_VERSION=\\")[^"\\]*'
    flags, cambios = re.subn(patron, r"\g<1>" + version, "\n".join(env.get("BUILD_FLAGS", [])))  # noqa: F821
    if cambios != 1:
        raise SystemExit("No se encontro FIRMWARE_VERSION en build_flags")
    env.Replace(BUILD_FLAGS=flags.split("\n"))  # noqa: F821
    print("Version del firmware: " + version)
