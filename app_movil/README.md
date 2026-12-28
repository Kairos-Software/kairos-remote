# app_movil/ · App Android (Kotlin)

Versión 0.1.0 de laboratorio, para Android 7 (API 24) o posterior. Registra el dispositivo en el panel y muestra su estado. Todavía no se probó en un teléfono.

Desde la entrada 032 también informa marca y modelo, procesador (chip y núcleos), memoria total, almacenamiento interno y tarjetas SD con su espacio libre. **Android no permite** que una app común lea los usuarios del teléfono ni la marca del chip de almacenamiento: esos datos no se envían y el panel muestra «No disponible en Android». Todavía no tiene sesiones remotas.

| Archivo | Qué es |
|---|---|
| `Main.kt` | Código de la app |
| `AndroidManifest.xml` | Permisos, versión mínima y actividad principal |
| `compilar.ps1` | Compila y firma el APK con el SDK de `D:\Android\Sdk`. Toma el logo de `diseno_kairos_remote/marca/` |

El APK se genera fuera del repositorio, en `%LOCALAPPDATA%\KairosRemote\panel\paquetes`. Necesita el panel publicado por HTTPS: no usa localhost.
