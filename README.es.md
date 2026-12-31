[English](README.md) · [简体中文](README.zh-CN.md) · [繁體中文](README.zh-TW.md) · [日本語](README.ja.md) · [한국어](README.ko.md) · **Español** · [Français](README.fr.md) · [Deutsch](README.de.md) · [Português (Brasil)](README.pt-BR.md)

![BabyBox para aprender caracteres chinos y hacer experimentos en familia](docs/assets/cover-global.png)

[Instalación](docs/INSTALL.md) · [Actividades en familia](docs/LEARN.md) · [Voces](tools/VOICES.md) · [IA y reconocimiento de voz](tools/studio/PROVIDERS.md) · [Privacidad](docs/PRIVACY.md) · [Firmware](docs/BUILD.md)

# BabyBox

**Convierte tu ESP-Mosaico en una pequeña caja para aprender y jugar en familia.** Toca el libro para escuchar cómo se pronuncia 鱼 (*yú*, pez) y busca un pez en un cuento ilustrado. Desliza el dedo hacia la derecha para entrar en el laboratorio. Si dejas rodar la pelota por la rampa, ¿llegará a hacer sonar la campana?

Las primeras lecciones de lectura en chino, los experimentos y los mensajes de voz funcionan sin conexión. Puedes instalar **BabyBox Studio** en un ordenador o NAS de casa. **No hace falta una cuenta en la nube ni pagar por un servicio de voz.**

Esta guía está en español. El dispositivo y Studio muestran los menús en chino simplificado. Las lecciones y las indicaciones de voz se escuchan en mandarín. Las guías detalladas están en inglés.

## Elige cómo instalar BabyBox

[Descargar el firmware para uso sin conexión y las sumas de verificación](https://github.com/jonathanoccupied/BabyBox/releases/latest) · [Descargar el código de Studio (ZIP)](https://github.com/jonathanoccupied/BabyBox/archive/refs/heads/main.zip)

| Objetivo | Pasos |
| --- | --- |
| [Dispositivo sin conexión](docs/DEVICE.md) | Haz una copia de seguridad, comprueba la suma de verificación e instala `BabyBox-2.0.0.irisfw` por USB. Evita borrar toda la memoria flash. |
| Comunidad (tras la aprobación) | En Vibe Mode, conéctate a la red en **Settings → Wi-Fi**. En **Download**, introduce el código de seis cifras, confirma el nombre y descarga la aplicación. Selecciona **Run**. |
| [Studio con Docker](docs/INSTALL.md) | Recomendamos Python 3.12 y Docker Compose 2.20 o posterior. Descomprime el código, inicia Docker y ejecuta `python3 babybox.py`. También puedes usar `Start.cmd` en Windows o `./Start.command` en macOS. |
| Studio sin Docker | En macOS o Linux, instala Python 3.12, OpenSSL y FFmpeg con ffprobe. Ejecuta los comandos de abajo. La demo solo funciona en este ordenador y no permite vincular dispositivos. Detenla con `Ctrl+C`. |
| [Studio Lite en Cloudflare](docs/CLOUDFLARE.md) | El botón de abajo despliega un sitio web de acceso público. Los ejercicios y archivos se guardan solo en tu navegador. No admite vinculación, transcodificación ni IA. |
| [Sincronizar en casa](docs/BUILD.md) | Sustituye `LAN_IP` por la dirección IPv4 privada del servidor y ejecuta `python3 babybox.py --lan LAN_IP` con Docker. Compila e instala el firmware para tu red, conecta el dispositivo a la wifi y vincúlalo por USB. |

[![Desplegar Studio Lite en Cloudflare](https://deploy.workers.cloudflare.com/button)](https://deploy.workers.cloudflare.com/?url=https://github.com/jonathanoccupied/BabyBox)

**Demo sin Docker.** Ejecuta estos comandos en la carpeta descomprimida que contiene `babybox.py`.

```bash
python3 -m venv .venv
source .venv/bin/activate
python3 -m pip install -r tools/studio/requirements-local.txt
python3 babybox.py --local
```

En ambas demos, abre [Studio](https://127.0.0.1:8845) en el mismo ordenador. [Comprueba la huella del certificado TLS](docs/INSTALL.md) e inicia sesión con el usuario `parent` y la contraseña del archivo que indica el terminal.

## Juega con BabyBox

<img src="docs/assets/device.png" width="24%" alt="Inicio"> <img src="docs/assets/reading.png" width="24%" alt="Busca el pez"> <img src="docs/assets/ramp.png" width="24%" alt="La rampa"> <img src="docs/assets/pond.png" width="24%" alt="Flotación">

- **Lectura.** Toca el libro, escucha la pronunciación, elige entre dos caracteres y observa el orden de los trazos. Si te equivocas, oirás cómo se lee el que elegiste y podrás volver a intentarlo. Cada ronda tiene tres preguntas. El dispositivo incluye 9 caracteres. Al vincularlo con Studio, podrás avanzar por un curso de 3000 caracteres y 635 palabras y expresiones.
- **Ciencia.** Toca el matraz o desliza el dedo hacia la derecha desde el inicio. Explora las pelotas, el agua, el equilibrio, la luz y la ingeniería en 135 niveles. Todos se pueden jugar con la pantalla táctil y algunos también inclinando la caja. Toca la bombilla para pedir una pista. El dispositivo guarda los niveles superados.
- **Vídeos y fotos.** Toca el televisor para ver los vídeos. Desliza el dedo dos veces hacia la izquierda para ir a las fotos. Toca una miniatura para verla a pantalla completa o el centro de un vídeo para pausarlo. De los archivos que llegan desde Studio, solo los que están en la caché se pueden ver sin conexión.
- **Música.** Toca los auriculares para ver la lista de canciones. Si está vacía, oirás un tren. Toca un título para iniciar, pausar o reanudar la reproducción. Puedes seguir escuchando mientras ves las fotos.
- **Mensajes.** Toca el micrófono de la pantalla de inicio y luego el del centro para grabar hasta 20 segundos. Vuelve a tocarlo para guardar y escuchar el mensaje. Desliza el dedo hacia la izquierda desde el inicio para ver todos los mensajes.
- **Ajustes.** Pulsa el botón naranja «AI» para ajustar el volumen, el brillo y el tiempo de apagado de la pantalla o para configurar la conexión wifi.

### Habla con el osito en mandarín

En la pantalla de inicio, toca al osito Xiaote. Con el firmware compilado desde `main`, también puedes decir «小特小特» (*Xiǎotè Xiǎotè*) o «你好小特» (*Nǐ hǎo Xiǎotè*). La activación por voz solo funciona en la pantalla de inicio. Espera a que Xiaote te salude antes de dar una orden. En modo autónomo, el dispositivo reconoce órdenes predefinidas como «我要留言» («Quiero dejar un mensaje»).

Para conversar con el osito, vincula el dispositivo con Studio y configura el reconocimiento de voz, un modelo de lenguaje que pueda usar herramientas y la síntesis de voz. Prueba a decir «打开相册» («Abre el álbum de fotos»), pide una canción de la biblioteca, ajusta el volumen o haz una pregunta. Si vuelves a preguntar antes de que pasen 90 segundos, Studio puede tener en cuenta los 3 últimos intercambios de la misma sesión.

«记住我最喜欢蓝色» significa «Recuerda que mi color favorito es el azul». Solo si se lo pides expresamente, Studio puede guardar, cambiar u olvidar una preferencia por categoría y dispositivo (color, animal, comida, música y afición). Las preferencias se comparten entre quienes usan la misma caja. Evita incluir datos que identifiquen a un menor.

**Ahorro de energía al compilar desde el código fuente.** Ajusta con el botón naranja AI cuánto tarda en apagarse la pantalla. El valor predeterminado es 1 minuto. Toca la pantalla para encenderla. Con batería, el dispositivo se apaga tras unos 10 minutos más de inactividad. La música sigue sonando con la pantalla apagada.

## Gestiona el contenido con BabyBox Studio

- **Biblioteca.** Sube varios archivos a la vez y Studio los convierte para el dispositivo. Busca por título o alias, compara la foto original con el recorte cuadrado centrado o guarda un fragmento de vídeo sin modificar el original. Puedes activar o suspender el acceso a cada elemento. El cambio se aplica cuando se complete la siguiente sincronización.
- **Mensajes de voz.** Graba hasta 60 segundos en el navegador. Una vez vinculado, el dispositivo envía automáticamente a Studio copias de sus mensajes, incluidos los antiguos. Las copias son privadas y su reproducción a petición está desactivada por defecto.
- **Seguimiento.** Consulta el resumen de lectura de los últimos 7 días, los aciertos con y sin pistas y los próximos repasos. En **使用指南** (guía de uso) puedes comprobar la vinculación, el reconocimiento de voz, el chat y la síntesis de voz.

[Guía de funciones](docs/FEATURES.md) · [Actividades en familia](docs/LEARN.md)

## Prueba Studio con Docker

Instala Python 3.10 o posterior y Docker con Compose v2.20 o posterior. Inicia Docker y ejecuta el siguiente comando en la carpeta que contiene `babybox.py`. La primera vez se necesita conexión a Internet para descargar las dependencias.

```sh
python3 babybox.py
```

En Windows, ejecuta `py babybox.py` en PowerShell. También puedes hacer doble clic en `Start.cmd` en Windows o ejecutar `./Start.command` en macOS.

1. En ese mismo ordenador, abre [https://127.0.0.1:8845](https://127.0.0.1:8845). Acepta el certificado autofirmado solo si su huella SHA-256 coincide con la que aparece en la terminal. Inicia sesión con el usuario `parent` y la contraseña del archivo `password.txt`. La terminal indica dónde encontrarlo.
2. Abre **识字进度** (progreso en lectura) y busca 鱼, 山 y 小 en **看图启蒙** (primeros caracteres con dibujos). Puedes consultar la lista de caracteres antes de vincular el dispositivo.
3. Vuelve a **素材库** (biblioteca) y pulsa **添加素材** (añadir contenido) para subir un dibujo que hayas hecho. La versión de prueba y la instalación en la red doméstica tienen bibliotecas independientes. Ambas empiezan vacías. La captura muestra datos de ejemplo.

![Biblioteca de BabyBox Studio con un vídeo, música, una imagen y un mensaje de voz en pausa](docs/assets/studio.png)

## Conecta BabyBox a tu red doméstica

Sustituye `LAN_IP` por la dirección IPv4 privada **del ordenador o NAS que ejecuta Studio**. Los modelos de voz para uso sin conexión se descargan una sola vez.

```sh
python3 babybox.py --lan LAN_IP --offline-voice
```

El comando inicia Studio y configura Vosk y Piper para que funcionen de forma local. El chat con IA se configura por separado. El firmware de distribución pública no incluye los datos de tu red. Para sincronizar el dispositivo, compila e instala un firmware adaptado a tu instalación de Studio, configura la conexión wifi y vincula el dispositivo con Studio.

Consulta la [guía de instalación](docs/INSTALL.md) para configurar los certificados y las cuentas, y la [guía del firmware](docs/BUILD.md) para preparar el dispositivo. Utiliza los puertos 8844 (dispositivo) y 8845 (familia) únicamente en una red local de confianza. No los expongas a Internet.

## Elige la voz y decide si quieres activar las conversaciones

El dispositivo incluye indicaciones de voz en mandarín. Por defecto, Studio lee las respuestas en voz alta con **eSpeak NG**, que funciona en el propio equipo. Puedes elegir un tono suave, alegre o sereno. Otra opción local es **Piper**.

Para conversar, puedes combinar el reconocimiento de voz de **Vosk** con un modelo local en **Ollama**, o elegir DeepSeek, OpenAI, Qwen u otro servicio compatible. El reconocimiento y la síntesis de voz de Doubao son opcionales.

Los servicios en la nube pueden recibir audio o texto y cobrar por las solicitudes. Antes de activarlos, consulta la [guía de privacidad](docs/PRIVACY.md), las [opciones de voz](tools/VOICES.md) y la [configuración de proveedores](tools/studio/PROVIDERS.md).

## Ayuda a mejorar BabyBox

Agradecemos las correcciones de pronunciación, las propuestas de actividades en familia y las ideas para simplificar la instalación. Si encuentras un error, indica la versión, los pasos para reproducirlo, el resultado esperado y lo que ocurrió. Usa datos ficticios. No publiques información de menores, identificadores de dispositivos, direcciones ni credenciales. Las [notas del curso](tools/studio/LESSONS.md) detallan las fuentes y licencias de los materiales.

[Código de la interfaz del dispositivo](components/app_hello/) · [Código de Studio](tools/studio/) · [Compilación y pruebas](docs/BUILD.md)

[Cómo contribuir](CONTRIBUTING.md) · [Historial de cambios](CHANGELOG.md) · [Seguridad](SECURITY.md) · [Licencias y agradecimientos](THIRD_PARTY.md)
