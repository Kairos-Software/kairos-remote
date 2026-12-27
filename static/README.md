# static/ · CSS, JavaScript e imágenes del panel

| Archivo | Qué es |
|---|---|
| `panel/kairos.css` | Diseño «Nébula» completo: colores, tarjetas, gráficos, formularios y adaptación a teléfonos |
| `panel/panel.js` | Menú en teléfonos, avisos, copiar ID, nombre del archivo a subir y actualización en vivo de Equipos |
| `panel/logo.svg`, `panel/icono.svg` | Marca de Kairos Remote |

En el servidor, `manage.py collectstatic` los copia a `staticfiles/`, que no va al repositorio. Al cambiar el CSS o el JS, subir el número `?v=` en `templates/base.html` y en `login.html`.
