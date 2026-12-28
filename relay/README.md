# Còdol · Servidor de voz opcional

Para un prototipo privado. El ESP32-S3 detecta la frase de activación en local. Cuando está habilitada la voz por red, envía la consulta al servidor. El servidor llama a OpenAI y devuelve audio mono para el altavoz. Cada petición es independiente. El dispositivo debe indicar al usuario cuándo se envía su voz y que la respuesta está generada por IA.

El servidor usa Python 3.11 o posterior y su biblioteca estándar. Solo escucha en `127.0.0.1`. Requiere un proxy HTTPS en la misma máquina para conectar el dispositivo. Este paquete no crea cuentas, no registra dominios ni abre puertos.

## Comprobar sin credenciales ni red

Desde este directorio, ejecutar el siguiente comando.

```sh
python3 -B -m unittest -v
```

[test_server.py](test_server.py) simula el proveedor y el intercambio HTTP en memoria, con la apertura de sockets y la resolución DNS bloqueadas. Se han superado nueve pruebas en Python 3.11 y 3.15. Se comprueban el cuerpo de entrada y salida, la autenticación, los tamaños extremos, los fallos del proveedor, los límites simultáneos, el tiempo de espera simulado, la configuración, el remuestreo y la atenuación de una señal por encima de la frecuencia admisible. Queda por hacer una prueba real del proveedor y del enlace HTTPS desde el dispositivo. Ninguna prueba incluida consume crédito de API.

## Arranque local

1. Crear un token aleatorio exclusivo para este equipo con `python3 -c 'import secrets; print(secrets.token_urlsafe(32))'`. Guardarlo de forma privada. Es el valor común de `CODOL_TOKEN` en el servidor y `CODOL_RELAY_TOKEN` en la configuración local del firmware.
2. Obtener una clave de un proyecto de API con acceso al modelo y límites de gasto adecuados. Reservarla exclusivamente para el servidor. No incluirla en el firmware, el repositorio ni los archivos de entrega.
3. Desde este directorio, en una terminal Bash o Zsh, cargar los secretos sin escribirlos en el historial y arrancar en primer plano.

```sh
export CODOL_TOKEN="$(python3 -c 'from getpass import getpass; print(getpass("Token propio de Còdol > "))')"
export OPENAI_API_KEY="$(python3 -c 'from getpass import getpass; print(getpass("Clave del proveedor > "))')"
python3 -B server.py
```

El mensaje de arranque indica la dirección de bucle local. Con Ctrl+C se detiene el servicio. Al terminar, retirar las variables de la terminal con `unset CODOL_TOKEN OPENAI_API_KEY`. Para uso continuado, inyectar los secretos desde el gestor del servicio bajo una cuenta dedicada. Rotar el token del dispositivo si se comparte un binario o un archivo de configuración que lo contenga.

| Variable | Valor inicial | Límites |
|---|---|---|
| `CODOL_TOKEN` | Obligatorio | 32–128 caracteres ASCII, letras, cifras, punto, guion, guion bajo o virgulilla |
| `OPENAI_API_KEY` | Obligatoria | Diferente del token del equipo |
| `CODOL_MODEL` | `gpt-audio-1.5` | Modelo de Chat Completions compatible con entrada y salida de audio WAV |
| `CODOL_PORT` | 8787 | 1–65535, solo en 127.0.0.1 |
| `CODOL_TIMEOUT` | 20 s | 2–60 s para operaciones de red del proveedor |
| `CODOL_CONCURRENCY` | 2 | 1–8 conexiones locales simultáneas |
| `CODOL_RPM` | 12 | 1–120 consultas autenticadas por ventana móvil de 60 s |
| `CODOL_MAX_TOKENS` | 512 | 64–1024 tokens como máximo en la respuesta del modelo |

El modelo elegido figura como reemplazo de `gpt-audio-mini` en el [calendario oficial de OpenAI](https://developers.openai.com/api/docs/deprecations), que anuncia su retirada para el 20 de enero de 2027. Verificar acceso y precio del [modelo configurado](https://developers.openai.com/api/docs/models/gpt-audio-1.5) antes de usarlo. No hay reintentos automáticos ni cambio silencioso de proveedor. El límite de consultas se aplica por proceso y se restablece al reiniciar. Mantener el tiempo del proveedor por debajo del tiempo de espera del equipo, configurado inicialmente en 30 s. La resolución DNS y el transporte pueden añadir latencia.

## Enlace TLS con el ESP32-S3

El módulo [http.server](https://docs.python.org/3/library/http.server.html) sirve para este prototipo local. No exponerlo directamente a Internet. Para probar dentro de una red de confianza, usar un nombre de servidor que el dispositivo resuelva y un certificado cuya cadena valide su almacén de confianza. Mantener la comprobación de nombre, fecha y autoridad en el microcontrolador. El dispositivo necesita sincronizar la hora antes de llamar.

Ejemplo orientativo para un administrador que ya dispone de [Caddy con HTTPS](https://caddyserver.com/docs/automatic-https). Sustituir el dominio de ejemplo por el nombre autorizado. Mantener restringido el acceso al proxy a las redes previstas, sin registrar cuerpos, cabeceras de autorización ni transcripciones. El ejemplo no se ha desplegado. Consultar las directivas [request_body](https://caddyserver.com/docs/caddyfile/directives/request_body) y [reverse_proxy](https://caddyserver.com/docs/caddyfile/directives/reverse_proxy) según la versión instalada.

```caddyfile
voz.example.org {
    @voice {
        method POST
        path /voice
    }
    handle @voice {
        request_body {
            max_size 256000
        }
        reverse_proxy 127.0.0.1:8787 {
            transport http {
                dial_timeout 2s
                response_header_timeout 25s
            }
        }
    }
    handle {
        respond 404
    }
}
```

El proxy debe preservar `Authorization`, el cuerpo binario, el tipo MIME y una longitud explícita en ambos sentidos. Evitar redirecciones, compresión, transferencia por fragmentos, reintentos de POST y almacenamiento temporal en disco. En el firmware configurar `CODOL_RELAY_URL` con la URL completa, por ejemplo `https://voz.example.org/voice`, y el token propio del dispositivo. Nunca usar `localhost` como destino del ESP32. La compilación de red es opcional y debe respetar los controles eléctricos de la placa.

## Contrato de la petición

| Campo | Requisito |
|---|---|
| Método y ruta | `POST /voice`, sin parámetros |
| Autenticación | `Authorization: Bearer <CODOL_TOKEN>` |
| Contenido | `Content-Type: application/octet-stream` y una cabecera `Content-Length` explícita |
| Entrada | PCM con signo de 16 bits little-endian, mono a 16 kHz, sin cabecera WAV. Entre 8000 y 256000 bytes pares, 0,25–8 s |
| Salida correcta | HTTP 200 con el mismo formato y MIME, longitud par explícita y hasta 640000 bytes, 20 s |
| Fallos | Cuerpo vacío. 400 por formato, 401 por token, 404 por ruta, 405 por método, 408 por espera de lectura, 411 por falta de longitud, 413 por exceso, 415 por MIME, 417 por `Expect`, 429 por cuota, 502 por respuesta externa inválida, 503 por saturación y 504 por espera del proveedor |

[server.py](server.py) envuelve el PCM en WAV en memoria, usa [Audio en Chat Completions](https://developers.openai.com/api/docs/guides/audio-chat-completions) y pide respuestas de hasta 25 palabras en el idioma de la consulta. La respuesta debe ser un WAV PCM de 16 bits a 8, 12, 16, 22,05, 24, 32, 44,1 o 48 kHz. Si es estéreo, se promedian ambos canales. Se convierte a 16 kHz mediante un filtro de paso bajo y remuestreo polifásico. Una respuesta truncada, sin audio o de más de 20 segundos produce error para evitar reproducir una frase incompleta.

**Privacidad.** El programa no escribe archivos de audio, transcripciones ni registros de peticiones. Procesa los datos en memoria y envía la pregunta de voz a la API de OpenAI con `store=false`. Se aplican además las [condiciones de tratamiento de datos del proveedor](https://developers.openai.com/api/docs/guides/your-data). Para Chat Completions estas contemplan audio de salida durante hasta 24 horas y, por defecto, registros de prevención de abuso durante hasta 30 días. Comprobar la configuración específica de la organización. La activación local y la consulta de red son funciones distintas y pueden probarse por separado.
