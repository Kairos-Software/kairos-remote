# Kairos Remote · Instrucciones para continuar

## Decisión del propietario · Entrada 013
Desarrollar Kairos Remote como producto independiente. Su código de conexión es exclusivamente de Kairos. El ejemplo KAIROS SOPORTE y las capturas de AnyDesk solo ilustran necesidades de usuario. No adaptar un fork, traducir IDs de terceros, copiar código, textos, diseños, binarios, bases, perfiles, claves o recursos de esas referencias. No incluir la carpeta de ejemplo en compilaciones ni distribuciones. Conservarla intacta. Mantener la propuesta 4 y los originales de Imagenes.

El cliente, el servicio de registro, la lógica del protocolo de aplicación y el motor se diseñarán para Kairos. Usar estándares y bibliotecas mantenidas para transporte y criptografía. Registrar procedencia, versiones y licencias de dependencias y recursos. Los iconos Lucide ya tienen aviso en App/icons/Licencia-iconos.txt. Revisar también la procedencia de Montserrat y los recursos de marca antes de distribuir.

## Orden de trabajo
1. Leer CONTINUIDAD.md, empezando por la decisión vigente y la última entrada. Las opciones previas de integrar motores externos quedan descartadas.
2. Revisar PLAN-INTEGRACION.md (nombre histórico), Registro/README.md, VPS-Y-COMPATIBILIDAD.md y Diseno/GUIA-INTERFAZ.md. Trabajar por etapas.
3. Retomar la etapa 01 en un entorno de prueba independiente. Abrir Kairos Remote.cmd y ejecutar python -B Registro/test_registry.py. No borrar ni distribuir las bases del usuario. El registro actual funciona por perfil de Windows, no por hardware.
4. Preparar registro central propio con altas autenticadas e idempotentes, unicidad atómica, reintento de colisiones y bajas sin reutilización. Separar UUID interno, ID público, invitación y sesión. Verificar dos instalaciones independientes, reintentos concurrentes, reapertura y pérdida del servicio. No presentar la demo como conexión real ni dar acceso solo por conocer el ID.
5. Al terminar cada intervención, actualizar CONTINUIDAD.md con autor, cambios, archivos, pruebas, límites y próximos pasos. Actualizar la columna Actual del plan cuando cambie una función. Conservar el historial y omitir secretos.

Actualización 014 · La parte local del registro central ya está implementada. Leer Registro/Central/README.md antes de retomar la etapa 01. No desplegar el laboratorio como servidor de producción.

Actualización 015 · El repositorio git está en la raíz (rama main) y excluye KAIROS SOPORTE. Windows 7 SP1+ y Android 7+ son obligatorios. Leer DECISION-TECNOLOGIA.md antes de escribir código del cliente o del motor. Hacer commit al cerrar cada intervención.
