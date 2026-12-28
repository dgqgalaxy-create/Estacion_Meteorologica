# Pasa a la carga OTA la contraseña definida en include/config.h, para no
# guardarla en platformio.ini (que es público).
# Si el equipo aún tiene otra contraseña, indícala en la variable de entorno
# OTA_PASSWORD para esa carga.
import os
import re

Import("env")  # noqa: F821 (lo define PlatformIO)


def leer_clave():
    clave = os.environ.get("OTA_PASSWORD")
    if clave:
        return clave
    ruta = os.path.join(env.subst("$PROJECT_DIR"), "include", "config.h")  # noqa: F821
    try:
        with open(ruta, encoding="utf-8") as f:
            m = re.search(r'^\s*#define\s+WEB_PASSWORD\s+"([^"]*)"', f.read(), re.M)
    except OSError:
        return None
    return m.group(1) if m else None


clave = leer_clave()
if clave:
    # SCons interpreta '$' como variable; '$$' es un '$' literal
    env.Append(UPLOAD_FLAGS=["--auth=" + clave.replace("$", "$$")])  # noqa: F821
else:
    print("Aviso: sin WEB_PASSWORD en include/config.h; la carga OTA fallara")
