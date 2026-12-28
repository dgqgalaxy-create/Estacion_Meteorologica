#ifndef CONFIG_H
#define CONFIG_H

// Plantilla de include/config.h. Copiala con ese nombre y pon TUS valores ahi.
//
// Los valores de config.h se guardan en la memoria del equipo (NVS) al cargar
// el firmware por cable u OTA local. Los dejados vacios ("") conservan lo que
// el equipo ya tenga guardado. Las releases publicas de GitHub se compilan con
// esta plantilla tal cual: por eso no contienen ni borran tus credenciales.
// NO escribas credenciales en este archivo: se publica en el repositorio.

// Ejemplo: "https://script.google.com/macros/s/TU_ID/exec"
#define GOOGLE_SCRIPT_URL ""

// Credenciales del panel web; WEB_PASSWORD es tambien la clave de la OTA local.
#define WEB_USERNAME ""
#define WEB_PASSWORD ""

#endif
