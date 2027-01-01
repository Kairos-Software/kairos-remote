# Kairos Remote · Guía común para Claude y ChatGPT/Codex

Este proyecto se programa alternando **Claude** y **ChatGPT/Codex**. Este archivo es la única fuente de reglas para las dos IA: Codex lo lee como `AGENTS.md` y Claude lo importa desde `CLAUDE.md`. Si cambian las reglas, se editan aquí y en ningún otro lugar.

## Documentos del proyecto

| Archivo | Contenido | Quién lo actualiza |
|---|---|---|
| [docs/REQUISITOS.md](docs/REQUISITOS.md) | Requisitos obligatorios del propietario: plataformas, pantalla, alta automática, panel web, seguridad | Solo con decisión del propietario |
| [docs/DECISION-TECNOLOGIA.md](docs/DECISION-TECNOLOGIA.md) | Stack y motivos (C++17, Win32, Kotlin, Django, toolsets) | Al cambiar una decisión técnica aprobada |
| [docs/CONTINUIDAD.md](docs/CONTINUIDAD.md) | **Estado actual** arriba e historial de entradas numeradas | En **cada** intervención |
| [docs/PLAN-INTEGRACION.md](docs/PLAN-INTEGRACION.md) | Inventario de funciones por etapa (columna Actual) | Cuando cambia una función |
| [docs/HERRAMIENTAS.md](docs/HERRAMIENTAS.md) | Herramientas, versiones, rutas y problemas conocidos | Al agregar o cambiar una herramienta |
| [motor/DEPENDENCIAS.md](motor/DEPENDENCIAS.md) | Bibliotecas compiladas dentro del producto: versión, hash, licencia | Al agregar o cambiar una dependencia |
| [motor/PROTOCOLO.md](motor/PROTOCOLO.md) | Protocolo de aplicación Kairos | Al cambiar tramas o mensajes |
| [docs/VPS-Y-COMPATIBILIDAD.md](docs/VPS-Y-COMPATIBILIDAD.md) | Datos de la VPS y matriz de pruebas por plataforma | Al recibir datos o probar dispositivos |
| [diseno_kairos_remote/GUIA-INTERFAZ.md](diseno_kairos_remote/GUIA-INTERFAZ.md) | Criterios de interfaz (diseño vigente: «Nébula», sección 027) | Al cambiar la interfaz |

## Reglas permanentes

1. **Producto propio (decisión 013).** KAIROS SOPORTE y las capturas de AnyDesk solo ilustran necesidades. No se copia código, textos, diseños, binarios, bases, perfiles, claves ni IDs. La carpeta `KAIROS SOPORTE` no se modifica, no se versiona aquí y no entra en compilaciones.
2. **Requisitos obligatorios:** Windows Vista SP2 a 11 en 32 y 64 bits; Android 7+; interfaz que ocupa y se adapta a toda la pantalla; alta automática del dispositivo en el panel kairosremote.grupokairosarg.com. Ver docs/REQUISITOS.md.
3. **Nada de inventar resultados.** Solo se informa como probado lo que se ejecutó, con su salida. Lo no probado se declara como no probado.
4. **Sin secretos en Git.** Las claves de prueba se marcan como tales. Nunca se usan datos ni claves de producción.
5. **No tocar producción.** No se despliega, no se modifica la VPS ni soporte.grupokairosarg.com sin pedido explícito del propietario.
6. **Dependencias y herramientas:** solo versiones publicadas hace más de dos semanas, desde el origen oficial, con hash verificado cuando exista, y registradas en DEPENDENCIAS.md o HERRAMIENTAS.md.
7. **Decisiones del propietario:** si una tarea exige cambiar un requisito o una decisión aprobada, se pregunta antes y se registra la respuesta en docs/CONTINUIDAD.md.

## Cómo retomar el trabajo (siempre en este orden)

1. Leer **Estado actual** al principio de docs/CONTINUIDAD.md y la última entrada numerada.
2. Ejecutar `git status` y `git log --oneline -10`. Si hay cambios sin commit de la otra IA, no descartarlos: revisarlos, terminarlos o preguntar al usuario.
3. Preparar y verificar el entorno con `scripts\preparar-entorno.ps1` y `scripts\verificar-entorno.ps1` (detalle en docs/HERRAMIENTAS.md).
4. Correr `scripts\probar-todo.ps1` **antes** de modificar nada. Si algo ya falla, anotarlo en la entrada nueva.
5. Trabajar en el **Próximo paso** indicado en Estado actual, en partes pequeñas y probadas.

## Al terminar cada intervención (obligatorio)

1. Ejecutar `scripts\probar-todo.ps1` y conservar el resumen.
2. En docs/CONTINUIDAD.md:
   - Reemplazar la sección **Estado actual**: etapa, qué funciona, qué falta y próximo paso concreto.
   - Agregar al final una entrada nueva `## NNN · Autor · Título` con la plantilla de abajo.
3. Actualizar docs/PLAN-INTEGRACION.md, docs/HERRAMIENTAS.md, motor/DEPENDENCIAS.md, motor/PROTOCOLO.md o el README.md de la carpeta que cambió, si corresponde.
4. Hacer commit en `main`. La primera línea dice qué cambió y el cuerpo indica `Autor: Claude` o `Autor: ChatGPT`. No hacer push salvo que el usuario lo pida.

Plantilla de entrada:

```
## NNN · Claude|ChatGPT · Título corto
Pedido del usuario: ...
Decisiones del propietario: ... (o "ninguna")
Cambios y archivos: ...
Pruebas ejecutadas y resultado real: ... (pegar el resumen de probar-todo.ps1)
Límites, riesgos o pendientes: ...
Próximo paso: ...
```

## Convenciones de código

- **Idioma:** español en documentación, comentarios, mensajes de commit y textos de interfaz. Los identificadores de código van en inglés (`kr_tls_handshake`, `capture_gdi.cpp`).
- **Motor C++:** C++17. La API pública en C lleva el prefijo `kr_` y devuelve `kr_status`. Ninguna excepción cruza la API en C. Advertencias como errores (`/W4 /WX`). Se valida toda entrada que venga de la red.
- **Windows:** el mínimo se define con `_WIN32_WINNT`, se usa CRT estático y los binarios se verifican con `scripts\verificar-windows.ps1`. No se usan funciones de Windows 7 o posteriores sin cargarlas dinámicamente con alternativa para Vista.
- **Archivos:** LF, salvo `.cmd` y `.ps1` en CRLF (`.gitattributes`). Los `.ps1` se escriben en ASCII, porque PowerShell 5.1 de Windows 7 no lee bien UTF-8 sin BOM.
- **Otras IA (entrada 059):** además de Codex, Claude puede repartir tareas a Gemini CLI y a GitHub Copilot CLI (versiones, comandos y estado en docs/HERRAMIENTAS.md). Siempre en una copia aparte del repositorio, sin commits y sin tocar producción; el informe va en `docs/informe-NNN.md` y Claude revisa el diff buscando cambios no pedidos antes de integrar.
- **Android en un celular:** `adb`, `java` (JDK 17) y `gradle` están en el PATH del usuario. `scripts\android-usb.ps1 -Control -Registro` instala los APK de `app_movil\compilar.ps1` en el celular conectado por USB y muestra su registro (docs/HERRAMIENTAS.md).
- **Pruebas:** cada función nueva lleva prueba en `motor/tests` (o en `tests/` de la app de Django que corresponda), con casos de entrada inválida.

## Estructura del repositorio

El mapa completo, con qué hay en cada carpeta, está en [README.md](README.md). Cada carpeta tiene su propio `README.md`.

```
README.md               mapa del proyecto (empezar por acá)
AGENTS.md / CLAUDE.md   reglas comunes para Claude y ChatGPT (este archivo)
manage.py               comando principal de Django (panel web)
requirements.txt        bibliotecas de Python del panel
.env.example            plantilla de variables de entorno del panel (sin secretos)
proyecto/               configuración de Django (settings, urls, wsgi, carga de .env)
dispositivos/           panel: equipos, clientes, versiones, descargas y configuración
api/                    API que usan las apps: alta automática y señal de presencia
usuarios/               panel: usuarios, roles y permisos, mi cuenta
relay/                  sesiones remotas: relay (manage.py relay), protocolo en Python e historial
templates/ static/      HTML, CSS, JavaScript e íconos comunes del panel
motor/                  núcleo C++ (TLS, video VP8, mensajes, captura, cliente del panel) + pruebas
app_windows/            aplicación Win32 C++ (Vista a 11, 32 y 64 bits)
app_movil/              aplicación Android (Kotlin)
scripts/                preparar y verificar el entorno, probar todo, compilar libvpx y utilidades
despliegue/             pasos para publicar el panel en la VPS (piloto)
docs/                   requisitos, continuidad, decisiones, herramientas, plan y VPS
diseno_kairos_remote/   marca, guía de interfaz, ventanas de referencia y maqueta web
archivo/                prototipos viejos que ya no se usan (registro de laboratorio)
KAIROS SOPORTE/         referencia funcional, fuera de Git, no modificar
```

## Si sos ChatGPT en el navegador (sin acceso a los archivos)

Pedile al usuario que pegue este archivo, la sección Estado actual y la última entrada de docs/CONTINUIDAD.md, y el contenido de los archivos que vayas a modificar. Devolvé archivos completos o parches claros, indicá qué comandos debe ejecutar el usuario para probar, y redactá la entrada nueva de docs/CONTINUIDAD.md para que la pegue. No afirmes que algo funciona sin ver la salida de las pruebas.
