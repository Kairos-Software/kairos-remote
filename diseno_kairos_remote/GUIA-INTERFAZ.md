# Guía de interfaz a partir de las 23 capturas aportadas

**Decisión 013** · Desarrollo e ID propios de Kairos Remote. Las referencias solo orientan funciones. No importar identificadores, código ni servicios del ejemplo. Ver CLAUDE.md.
Mantener la propuesta 4, el logo, el fondo azul y el cian. Usar estas referencias para organizar acciones. Opciones pendientes de evaluación, sin activar servicios.

| Capturas | Lugar en Kairos | Propuesta y criterio de prueba |
| --- | --- | --- |
| 1–2, 21 | Inicio e identidad | Separar código estable e invitación (primera versión integrada). Añadir alias local editable y ficha del equipo. Cambiar alias no altera el número. |
| 1–4 | Navegación | Buscar por nombre de ajuste, alternar tarjetas y lista de equipos, distinguir favoritos, recientes e invitaciones. Usar iconos sin capturar escritorios. |
| 5–6, 9–10 | Conexión y acceso | Estado de ruta, aviso de inactividad y opciones de visibilidad. Dejar proxy, descubrimiento y encendido remoto para evaluación posterior. |
| 11–13 | Permisos | Mostrar al receptor qué se solicita y permitir rechazar. Separar vista, interacción, archivos y audio. Mientras dure la sesión, mostrar borde visible y acción para terminar. |
| 7–8, 14–18 | Sesión | Escala, cursor, fuente de audio y destino de archivos. Prototipar avisos de grabación con consentimiento e impresión con confirmación. |
| 19–23 | Cuenta e información | Separar cuenta de identidad de instalación. Versión, licencias, privacidad y diagnóstico revisable antes de compartir. |

Siguiente prototipo sugerido: ficha de identidad y buscador en Ajustes. Validar en 1366 × 695 y 390 × 844. No trasladar datos personales ni identificadores visibles de las capturas.

## Prueba 023
El cliente Windows muestra la marca, el indicador de presencia, el ID y las acciones de prueba. El logotipo e icono provienen de diseno_kairos_remote/Marca mediante app_windows/marca.rc. El menú y los dos paneles de la propuesta 4 permanecen en la vista web de prueba (F2), sin sesión real. Al trasladar esos controles a Win32 comprobar que el ID coincide, que el estado refleja la señal real y que la acción de terminar es accesible en tamaños pequeños.

## 024 · Sustituye el acceso de 023

F2 abre Ajustes dentro de Windows. Conservar la navegación local y el acento configurable. El panel web administrativo tiene navegación independiente, inventario filtrable, fichas y descargas. Ver app_windows/README.md.

## 025 · Inicio nativo
Barra de marca y presencia, menú de Inicio, Recientes, Favoritos y Ajustes. Dos tarjetas, apiladas bajo 760 px de ancho. El ID de la izquierda es estable y solo se copia si la privacidad lo permite. La derecha valida el destino. Las listas quedan vacías hasta implementar sesiones y favoritos.

## 026 · Densidad
Windows limita el tamaño de las tarjetas, el menú y las filas. Los ajustes identifican opciones locales y futuras. Administración usa el mismo azul noche y acento cian del panel. Android usa tarjetas verticales con desplazamiento y dos columnas desde 680 dp.

## 027 · Diseño «Nébula» (rige para la app de Windows y el panel web)
Pedido del propietario: más moderno, futurista y profesional, conservando la esencia y los colores del logotipo, y un panel completamente gráfico.
- **Base:** azul noche (#040a16 a #071228) con brillo cian arriba a la derecha y una retícula tenue que se desvanece.
- **Superficies:** tarjetas de vidrio (azul translúcido, borde de 1 px tenue, brillo superior) con una línea de acento en el borde superior.
- **Acento:** degradado de marca #00ffff → #00bce9 → #1f6fff para botones principales y el elemento activo del menú.
- **Indicadores:** los cuatro colores del anillo del logotipo (verde #19e3a0, rojo #ff3b5c, ámbar #ffae1a, azul #1f7bff). En la app forman el anillo alrededor del ID; en el panel, la línea superior de cada indicador.
- **Íconos:** vectoriales de trazo redondeado y propios: SVG en el panel, GDI+ en Windows. No se usan caracteres de símbolo.
- **Tipografía:** Segoe UI; rótulos en mayúsculas espaciadas, cifras con números tabulares y el ID en Cascadia Mono o Consolas en el panel.
- **Adaptación:**
  - App: menú solo de íconos debajo de 900 px y tarjetas apiladas debajo de 700 px de contenido.
  - Panel: menú desplegable debajo de 960 px y tablas que pasan a tarjetas debajo de 760 px.
- **Validado:**
  - App: 1366×715, 820×620, 380×700, Recientes y Ajustes.
  - Panel: 1440×900 y 390×844, sin desplazamiento horizontal.
- **Pendiente:** llevar las tarjetas de vidrio a Ajustes de Windows y a Android.

## 049 · Panel web «Órbita» (sucesor de «Nébula» en el panel)
Pedido del propietario: un panel más moderno, elegante, profesional y futurista. La app de Windows conserva «Nébula».
- **Base:** casi negro (#02050d a #060c1c) con aurora cian arriba a la derecha y violeta abajo a la izquierda, retícula de puntos y un halo que se desplaza muy despacio (se apaga con «reducir movimiento»).
- **Superficies:** vidrio oscuro con borde en degradado (cian → tenue → violeta) en tarjetas, menú, cabecera, avisos y ventanas de confirmación.
- **Estructura:** menú lateral y cabecera **flotantes** (separados 14 px del borde, esquinas de 24 y 18 px). La cabecera muestra la ruta («Panel › Equipos»).
- **Acento:** degradado #00f0ff → #2b8cff → #7b5cff. El botón principal tiene un destello al pasar el mouse. El elemento activo del menú lleva una barra y un punto luminosos.
- **Indicadores:** los cuatro colores del anillo, con línea superior, halo del mismo color y cifra en degradado.
- **Tipografía:** Segoe UI Variable (Display en títulos, Text en el resto). Rótulos, cabeceras de tabla y datos técnicos en Cascadia Mono, en mayúsculas espaciadas.
- **Peligro:** clases `zona-peligro` y `boton peligro` en rojo, para eliminar.
- **Validado:** 1440×900 y 375×812 (Equipos, ficha, Clientes, Roles, Usuarios, Gestor de IDs, Descargas e Ingresar).

## 050 · Android
- El aviso de espera ofrece Abrir y Salir. Ocultar ID también afecta al aviso. Durante la captura se identifica al técnico y se conserva Finalizar.
- En Ajustes → Cuenta, separar el inicio de sesión de la acción de agregar el teléfono. Mis equipos muestra nombre, ID, estado en texto y batería. El buscador admite un ID para agregar otro equipo.
- La barra del visor muestra resolución, Mbps con coma decimal y FPS. El puntero acompaña al zoom y al desplazamiento.
- Acerca de explica la confirmación de Android e incluye Buscar actualizaciones y Salir.

## 052 · Barra del visor de Windows

- Con más de una pantalla, mostrar la selección actual y ofrecer «Todas». La primera es la principal.
- Mostrar Privacidad y Sistema solo si se negoció cada función y se concedió control. El aviso de solicitud explica el alcance antes de aceptar. En ventanas angostas, agrupar las acciones de escritorio en «Opciones».
- Indicar si la privacidad está activa, no disponible o no permitida. La cubierta local explica qué ocurre y cómo salir con Ctrl+Alt+Supr.
- Confirmar el cierre de sesión de Windows con «No» como opción inicial. Tras solicitar el bloqueo, aclarar la limitación de la pantalla de contraseña.

## 053 · Pestañas

La tira superior de Nébula reserva 54 unidades lógicas y usa la escala de la ventana. Inicio lleva una casa y permanece fijo, sin botón de cierre. Debajo conserva la navegación de Inicio, Mis equipos y Ajustes. La pestaña activa determina el título de la ventana, «Kairos Remote» o «NOMBRE · Kairos Remote».

Cada conexión saliente tiene una pestaña con alias, nombre o ID en ese orden de preferencia, el ID formateado y una X. El punto ámbar identifica la espera, el verde la conexión y el rojo el final. Se reutilizan Segoe UI, los iconos, colores, bordes y fondos de la sección 027. Las pestañas se reducen de 226 a 148 unidades y luego aparecen flechas. La selección debe quedar visible al abrir o cambiar de pestaña. Verificar a 800 × 600 y al 150 %.

Solo el visor seleccionado ocupa el área bajo la tira. En pantalla completa la ventana principal muestra solo el visor. La barra incluye Inicio. Cuando el visor tiene el foco, el teclado corresponde al equipo remoto. Fuera de él, Ctrl+Tab y Ctrl+Mayús+Tab recorren las pestañas. Ctrl+W, el clic central y la X cierran la pestaña con confirmación si está conectada. Se selecciona la vecina o Inicio cuando ya no quedan otras.

Al finalizar desde el otro extremo o recibir un rechazo se mantiene la pestaña con el motivo, «Reconectar» y «Cerrar pestaña». Cerrar la ventana con sesiones salientes ofrece «Cortar las conexiones», «Seguir en la bandeja» y «Cancelar». La barra superior del asistido conserva su presentación compacta para un técnico. Con varios muestra una fila por técnico, sus acciones y «Cortar todas». La aceptación se presenta de a una solicitud por vez. Los diálogos de chat, archivos y nota identifican al equipo en su título.

Ejemplos de 053: `ventanas/053-*.png`

## 054 · Historial, bandeja y contraseñas

- **Windows, Ajustes → Acerca de:** debajo de las opciones de actualización, la tarjeta de la versión se achica y le sigue la tarjeta «Historial de versiones» (vidrio Nébula): versión en acento (la actual en verde con «· Actual»), fecha y hora atenuadas a la derecha, resumen en texto normal y separadores finos. Se desplaza con la rueda dentro de la tarjeta, con una barra fina a la derecha. Verificado a 360, 380, 820 y 1366 px.
- **Bandeja:** «Buscar actualizaciones» en el menú; el resultado aparece como globo con el título «Kairos Remote · Actualizaciones».
- **Acceso sin confirmación:** una línea más de ayuda, «Se guarda cifrada en el panel de Kairos Remote para el personal autorizado.»
- **Android, Ajustes → Acerca de:** «Historial de versiones» con las cuatro más recientes y «Ver todo».
- **Panel:** todo campo de contraseña lleva un botón de ojo a la derecha (cian al mostrar, ícono tachado) y Descargas muestra «Actualizada el dd/mm/aaaa a las hh:mm» en cada paquete.

## 055 · Gestor de archivos

Ventana independiente por conexión del técnico con el nombre del equipo en el título. Dos tarjetas Nébula de igual ancho, «Este equipo» a la izquierda y «Equipo remoto» a la derecha. El anillo de marca identifica los equipos, con nombre e ID agrupado. El borde cian marca el panel activo para Nueva carpeta, Renombrar y Eliminar. El asistido conserva el aviso de sesión. El gestor y sus preguntas aparecen únicamente en el técnico.

Cada tarjeta ofrece Atrás, Arriba, Inicio y Actualizar. El cuadro de ruta acepta escritura y despliega unidades e historial. La lista ordena por columna, distingue unidades, carpetas y archivos con trazos propios y muestra las fechas en hora local. En el ancho reducido la última cabecera se acorta a «Fecha». La selección múltiple se resalta con fondo y línea de acento. Cargar y Descargar indican el sentido con flechas. La franja inferior identifica la copia actual, la cantidad en cola, el progreso, la velocidad y el tiempo restante. Los conflictos se resuelven sobre la ventana del gestor.

Vistas de prueba en [1366 × 715](ventanas/055-archivos-1366.png), [800 × 600](ventanas/055-archivos-800.png) y [150 %](ventanas/055-archivos-150.png). También se muestran [las unidades](ventanas/055-archivos-unidades.png) y [un conflicto de nombres](ventanas/055-archivos-conflicto.png). La ficha del equipo suma número de serie y de parte, Microsoft Office e inicio con el sistema.


## 055 · Chat y ajustes remotos

El chat comparte una ventana Nébula para sesiones y conversaciones previas. La cabecera identifica el modo y el equipo. Las burbujas propias van a la derecha con degradado cian y texto oscuro, las recibidas a la izquierda sobre vidrio azul. Cada una lleva autor y hora local. Las fechas separan los días. El campo inferior mantiene Enviar a la derecha, atajos visibles y contador desde 1800 caracteres. La rueda desplaza el historial sin mover la cabecera ni el campo.

Inicio reúne Chat y Conectar junto al ID. Mis equipos ofrece ambas acciones con clic derecho. La conversación previa del técnico conserva Conectar y la del asistido muestra «Mensaje de» y reaparece sin activar el teclado cada cinco minutos si no hubo respuesta. El chat de sesión marca los no leídos en el visor y en la barra local, incluso contraída.

La pestaña del visor muestra Ajustes solo con control y función 128. El título incluye ID y nombre. General, Seguridad, Pantalla, Privacidad, Apariencia y Acerca de usan las etiquetas de los ajustes locales. Solo la instalación es de lectura; la contraseña de acceso abre el diálogo «Acceso del equipo remoto» (mismo diseño que el local) y se envía al aplicarlo. Volver y Esc regresan al visor sin enviar pulsaciones al asistido.

Muestras en [chat previo](ventanas/055-chat-1366.png), [mensaje recibido](ventanas/055-chat-800.png), [chat de sesión al 150 %](ventanas/055-chat-150.png), [General](ventanas/055-ajustes-remotos-1366.png), [Pantalla](ventanas/055-ajustes-remotos-800.png) y [Acerca de al 150 %](ventanas/055-ajustes-remotos-150.png).

**055 · Nombre y marca de verificado.** En el chat del asistido (previo y de sesión) la cabecera muestra solo el nombre de quien escribe, en blanco y negrita, seguido de la marca de verificado: círculo con degradado cian a azul y una tilde blanca. Sin verificación, la línea superior pasa a ámbar: «CHAT PREVIO · SIN VERIFICAR · ID 111 222 333». Ejemplos: `ventanas/055-chat-verificado.png` y `055-chat-sin-verificar.png`. Ajustes → Privacidad suma «Nombre en el chat» con el botón «Cambiar», igual que el nombre del equipo.

## 056 · Chat anclado y registro de la asistencia

- **Chat:** 400 × 500 a 100 %, barra de título oscura con el ícono, globo cian en la cabecera junto a «CHAT PREVIO» / «CHAT DE LA SESIÓN». En el visor del técnico va anclado a la derecha (300 a 360 unidades, debajo de la barra) con una X para cerrarlo; la imagen remota usa el resto.
- **Registro de la asistencia:** 600 × 500, cabecera con ícono de tilde, «REGISTRO DE LA ASISTENCIA», nombre del equipo y fecha y hora; etiquetas en pastillas (activas en degradado cian), detalle opcional en campo oscuro y botones «Omitir» y «Guardar en el historial». Ejemplo: `ventanas/056-registro.png`.
- **Panel, ficha del equipo:** tarjeta «Historial de asistencias» con fecha, hora, técnico, duración, nota y ajustes cambiados.

## 057 · Copiar y pegar archivos

En el visor de Windows, debajo de la barra de la pestaña, una franja de 38 unidades muestra la cantidad de raíces, el sentido, el porcentaje y una X para cancelar. Dentro de una carpeta se identifica el archivo en curso. El trazo de progreso usa el degradado de marca. En pantalla completa, la barra permanece visible mientras haya información de copia.

El técnico ve «Esperando al gestor de archivos» cuando el gestor está ocupado y «Gestor en espera» si la copia directa tiene el turno. La descarga termina con «Listo para pegar» en verde. Una selección recortada se identifica como parcial. El equipo asistido no abre ventanas de Kairos ni el Explorador. La función depende del permiso de archivos y de las capacidades comunes 2, 64 y 256. El botón Archivos conserva el gestor.

Vistas de [copia al equipo remoto](ventanas/057-copiando.png) y [archivos listos para pegar](ventanas/057-listo.png).

## 058 · Confirmaciones

Las confirmaciones usan el mismo lenguaje que el resto de la app: fondo en degradado azul noche, línea superior de color (cian, o rojo si la acción corta algo), caja de ícono, título en blanco, texto atenuado y botones Nébula alineados a la derecha, el principal en degradado. Ejemplo: `ventanas/058-confirmar.png`.
