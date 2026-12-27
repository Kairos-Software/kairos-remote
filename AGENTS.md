# Kairos Remote · Guía común para Claude y ChatGPT/Codex

Este proyecto se programa alternando **Claude** y **ChatGPT/Codex**. Este archivo es la única fuente de reglas para las dos IA: Codex lo lee como `AGENTS.md` y Claude lo importa desde `CLAUDE.md`. Si cambian las reglas, se editan aquí y en ningún otro lugar.

## Documentos del proyecto

| Archivo | Contenido | Quién lo actualiza |
|---|---|---|
| [REQUISITOS.md](REQUISITOS.md) | Requisitos obligatorios del propietario: plataformas, pantalla, alta automática, panel web, seguridad | Solo con decisión del propietario |
| [DECISION-TECNOLOGIA.md](DECISION-TECNOLOGIA.md) | Stack y motivos (C++17, Win32, Kotlin, Django, toolsets) | Al cambiar una decisión técnica aprobada |
| [CONTINUIDAD.md](CONTINUIDAD.md) | **Estado actual** arriba e historial de entradas numeradas | En **cada** intervención |
| [PLAN-INTEGRACION.md](PLAN-INTEGRACION.md) | Inventario de funciones por etapa (columna Actual) | Cuando cambia una función |
| [HERRAMIENTAS.md](HERRAMIENTAS.md) | Herramientas, versiones, rutas y problemas conocidos | Al agregar o cambiar una herramienta |
| [Motor/DEPENDENCIAS.md](Motor/DEPENDENCIAS.md) | Bibliotecas compiladas dentro del producto: versión, hash, licencia | Al agregar o cambiar una dependencia |
| [Motor/PROTOCOLO.md](Motor/PROTOCOLO.md) | Protocolo de aplicación Kairos | Al cambiar tramas o mensajes |
| [VPS-Y-COMPATIBILIDAD.md](VPS-Y-COMPATIBILIDAD.md) | Datos de la VPS y matriz de pruebas por plataforma | Al recibir datos o probar dispositivos |
| [Diseno/GUIA-INTERFAZ.md](Diseno/GUIA-INTERFAZ.md) | Criterios de interfaz (diseño aprobado: propuesta 4) | Al cambiar la interfaz |

## Reglas permanentes

1. **Producto propio (decisión 013).** KAIROS SOPORTE y las capturas de AnyDesk solo ilustran necesidades. No se copia código, textos, diseños, binarios, bases, perfiles, claves ni IDs. La carpeta `KAIROS SOPORTE` no se modifica, no se versiona aquí y no entra en compilaciones.
2. **Requisitos obligatorios:** Windows Vista SP2 a 11 en 32 y 64 bits; Android 7+; interfaz que ocupa y se adapta a toda la pantalla; alta automática del dispositivo en el panel kairosremote.grupokairosarg.com. Ver REQUISITOS.md.
3. **Nada de inventar resultados.** Solo se informa como probado lo que se ejecutó, con su salida. Lo no probado se declara como no probado.
4. **Sin secretos en Git.** Las claves de prueba se marcan como tales. Nunca se usan datos ni claves de producción.
5. **No tocar producción.** No se despliega, no se modifica la VPS ni soporte.grupokairosarg.com sin pedido explícito del propietario.
6. **Dependencias y herramientas:** solo versiones publicadas hace más de dos semanas, desde el origen oficial, con hash verificado cuando exista, y registradas en DEPENDENCIAS.md o HERRAMIENTAS.md.
7. **Decisiones del propietario:** si una tarea exige cambiar un requisito o una decisión aprobada, se pregunta antes y se registra la respuesta en CONTINUIDAD.md.

## Cómo retomar el trabajo (siempre en este orden)

1. Leer **Estado actual** al principio de CONTINUIDAD.md y la última entrada numerada.
2. Ejecutar `git status` y `git log --oneline -10`. Si hay cambios sin commit de la otra IA, no descartarlos: revisarlos, terminarlos o preguntar al usuario.
3. Preparar y verificar el entorno con `Herramientas\preparar-entorno.ps1` y `Herramientas\verificar-entorno.ps1` (detalle en HERRAMIENTAS.md).
4. Correr `Herramientas\probar-todo.ps1` **antes** de modificar nada. Si algo ya falla, anotarlo en la entrada nueva.
5. Trabajar en el **Próximo paso** indicado en Estado actual, en partes pequeñas y probadas.

## Al terminar cada intervención (obligatorio)

1. Ejecutar `Herramientas\probar-todo.ps1` y conservar el resumen.
2. En CONTINUIDAD.md:
   - Reemplazar la sección **Estado actual**: etapa, qué funciona, qué falta y próximo paso concreto.
   - Agregar al final una entrada nueva `## NNN · Autor · Título` con la plantilla de abajo.
3. Actualizar PLAN-INTEGRACION.md, HERRAMIENTAS.md, DEPENDENCIAS.md o PROTOCOLO.md si corresponde.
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
- **Windows:** el mínimo se define con `_WIN32_WINNT`, se usa CRT estático y los binarios se verifican con `Herramientas\verificar-windows.ps1`. No se usan funciones de Windows 7 o posteriores sin cargarlas dinámicamente con alternativa para Vista.
- **Archivos:** LF, salvo `.cmd` y `.ps1` en CRLF (`.gitattributes`). Los `.ps1` se escriben en ASCII, porque PowerShell 5.1 de Windows 7 no lee bien UTF-8 sin BOM.
- **Pruebas:** cada función nueva lleva prueba en `Motor/tests` (o la del panel cuando exista), con casos de entrada inválida.

## Estructura del repositorio

```
AGENTS.md / CLAUDE.md   reglas comunes (este archivo)
REQUISITOS.md           requisitos del propietario
CONTINUIDAD.md          estado actual + bitácora
App/                    demo HTML del diseño 4 (especificación visual)
Diseno/                 marca, maquetas y guía de interfaz
Registro/               registro local SQLite y registro central de laboratorio (Node)
Motor/                  núcleo C++ (API C, TLS, VP8, mensajes, captura) + pruebas
Herramientas/           preparar/verificar entorno, probar todo, compilar libvpx
Panel/                  panel web Django + API de alta y señal de dispositivos (ver Panel/README.md)
Windows/                aplicación Win32 C++: ventana, alta y señal (ver Windows/README.md)
Android/                (próximo) aplicación Kotlin + motor por JNI
KAIROS SOPORTE/         referencia funcional, fuera de Git, no modificar
```

## Si sos ChatGPT en el navegador (sin acceso a los archivos)

Pedile al usuario que pegue este archivo, la sección Estado actual y la última entrada de CONTINUIDAD.md, y el contenido de los archivos que vayas a modificar. Devolvé archivos completos o parches claros, indicá qué comandos debe ejecutar el usuario para probar, y redactá la entrada nueva de CONTINUIDAD.md para que la pegue. No afirmes que algo funciona sin ver la salida de las pruebas.
