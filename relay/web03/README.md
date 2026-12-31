# Instalador USB de Còdol OS 0.3

Este instalador permite alojar la instalación de una Waveshare ESP32-S3-Touch-AMOLED-1.75C en tu servidor de Còdol. Es una página preparada para desplegar. La publicación del repositorio no la activa en el dominio de Empremta.

## Preparación del servidor

1. Descarga y extrae el artefacto **Codol-AMOLED-1.75C** de una [compilación de confianza](https://github.com/vicktor/Codol/actions/workflows/amoled175.yml). Comprueba su procedencia. La suma que acompaña al kit permite detectar daños en la descarga.
2. En la raíz del repositorio, con Python 3.11+, Git, Node 22 y npm, ejecuta `sh relay/web03/build.sh /ruta/al/kit`. El script compila [esptool-js de Espressif](https://github.com/espressif/esptool-js/tree/a7d2f6ff48eafa1a51b13986d9ea4a975e565912) con sus dependencias bloqueadas. Usa esbuild para crear un paquete local. Necesita conexión a GitHub y npm al compilar. El navegador no carga JavaScript externo.
3. `prepare.py` usa las comprobaciones de la placa para validar el identificador de chip, la tabla, la aplicación, la versión y los SHA-256. Solo publica tres imágenes, un manifiesto y el código de la página en el directorio web. Si ya tienes el paquete JS local, puedes renovar las imágenes mediante `python3 relay/web03/prepare.py /ruta/al/kit`.
4. Configura `CODOL_WEB_INSTALL=1` y reinicia el servidor. Publica `/install/` por HTTPS en la misma base que `/v3/pair` y `/voice`. Si usas un prefijo, retíralo al reenviar las peticiones al servidor. Usa la barra final. La página es pública y sirve solo archivos específicos. La invitación y el Wi-Fi se introducen después de verificar la copia de seguridad.

## Instalación en la mesa

- Primer uso con OTA. En tu equipo de confianza, dentro del kit y con `cryptography` instalado, ejecuta `python3 -B -c 'import firmar; firmar.owner_public(); print(firmar.OWNER_DIR / firmar.PUBLIC_NAME)'`. Conserva la carpeta privada para firmar futuras actualizaciones. El navegador solo necesita **propietario.x963**. Nunca selecciones el archivo PEM.
- Abre la página con un navegador de escritorio que tenga Web Serial y acceso a archivos del equipo. Comprueba visualmente la referencia **1.75C**. El chip y el tamaño de flash por sí solos no identifican la pantalla ni sus pines.
- Elige el puerto y guarda la copia de 32 MB. El instalador compara su contenido con la lectura de la placa antes de ofrecer la escritura. Puede contener credenciales. Trátala como un secreto.
- Para vincular la placa, genera **otra** invitación con `python3 relay/fleet03.py pair` en la instancia privada. Marca la opción de voz y pega el enlace completo antes de que caduque. La contraseña Wi-Fi y la copia no se envían al servidor. Si el canje funciona y la escritura se interrumpe, revoca el acceso sin usar.
- Confirma el cambio de firmware y espera la verificación. Si ya hay una imagen de Còdol con clave válida, se conserva su propietario. Si omites la vinculación se conserva la configuración de una instalación existente. Una placa nueva arranca en eco local. El proceso restablece el selector de arranque y deja intacta la partición NVS. Para una placa con datos previos ajenos a Còdol, revisa el mapa de particiones antes de instalar.
- Para restaurar, conserva la copia y consulta la [guía de recuperación](../../amoled175/). Para las siguientes actualizaciones usa el paquete firmado y **Mi Còdol** o el panel local.

## Verificación

`node --test relay/web03/test.mjs` prueba el flujo con una placa simulada, la conservación de claves, los límites y la compatibilidad byte a byte con la configuración del instalador Python. Falta validar Web Serial y el reinicio en el aparato físico.
