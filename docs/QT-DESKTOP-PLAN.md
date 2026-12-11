# Plan: agente de escritorio de PhoneBox en C++/Qt

## Contexto

PhoneBox usa un teléfono como panel de la PC. Tiene dos partes:

- **El agente de escritorio:** hoy es .NET, en `agent/PhoneBox.Agent`. Son ~64 000 líneas de C#, más una página de ajustes `settings.html` de ~7 200 líneas de JS.
- **Las apps del teléfono:** Android (Kotlin con un WebView de JS) e iOS.

El usuario quiere reemplazar el agente por una aplicación C++/Qt para Linux, Windows y macOS, sin .NET, JS ni Node. La app es libre, así que se pueden usar todos los módulos de Qt, incluidos los GPL (HttpServer, MQTT, WebSockets). `android/` e `ios/` no cambian, así que el agente Qt debe hablar exactamente el mismo protocolo. El trabajo se hace en una rama nueva, en etapas, y desde la primera etapa el teléfono tiene que mostrar el panel con datos reales.

El agente .NET se queda en la rama como referencia ejecutable y se borra en la última etapa.

## Lo que fija el protocolo (no hay versión de protocolo)

- **Puertos:**
  - `127.0.0.1:8765` HTTP: ajustes, hooks y webhooks.
  - Puerto loopback aleatorio, HTTPS: destino de `adb reverse tcp:8765 tcp:<puerto>`.
  - `0.0.0.0:8766` HTTPS: Wi-Fi y Tailscale, solo si `lan.enabled`.
  - Referencias: `Program.cs:52-74`, `UsbLink.cs:44`.
- **TLS:**
  - El certificado es `<configDir>/lan-cert.pfx`: PKCS#12 sin contraseña, ECDSA P-256, `CN=PhoneBox agent (<host>)`, válido por 20 años (`Lan.cs:17-39`).
  - El teléfono fija (pin) el SHA-256 del DER del certificado hoja.
  - **Hay que reutilizar el pfx existente.** Regenerarlo obliga a volver a emparejar.
- **Entrega de la clave USB por adb** (`AdbReverse.cs:1263-1283`):
  1. `dumpsys package net.oxog.phonebox.deskpanel`, que debe coincidir con la regex de `UsbLink.cs:119`.
  2. `content query --uri content://net.oxog.phonebox.deskpanel.usb/key`.
  3. `content insert …/pin --bind fp:s:<sha256>`.
  4. `adb reverse`, y luego `am start -n …/.MainActivity`.
  5. Reintento a los 30 s y refresco cada 120 s.
- **Puerta de acceso** (`RequestGate.cs:63-128`, `Lan.cs:134-226`):
  - `Authorization: Bearer <clave>`, comparada en tiempo constante.
  - Un `Origin` no vacío recibe 403.
  - Solo se aceptan rutas de la lista blanca `Lan.AllowedOverLan`. El USB permite además `GET /api/pair` y `GET /api/proxy`.
  - En Wi-Fi, el `webhookToken` abre solo push, notify, goto, refresh y el puente de Copilot. `POST /api/pair/claim` no necesita clave.
- **Stream** `GET /api/stream` (SSE, `Program.cs:1171-1255`):
  - `event: state` cada segundo entero, y como mucho cada 100 ms tras un cambio.
  - `event: event`, `event: work` y `event: spectrum`.
  - El teléfono da la conexión por muerta tras 8 s sin datos.
- **Forma de `state` y `config`:**
  - `/api/state`: `{update, ts, host, os, cfgVersion, pushVersion, evSeq, events, pc, media, audio, …}` (`Program.cs:739-768`).
  - `/api/config`: la vista `ToPublic` de `Config.cs:153-216`.
  - JSON en camelCase.
  - Si `evSeq` baja, el panel lo toma como un reinicio del agente.
- **Contrato externo:**
  - El binario se llama `phonebox-server` (`phonebox-server.exe` en Windows), todo en minúscula; el agente .NET sigue siendo `PhoneBoxAgent` hasta la etapa 8.
  - Opciones `--port`, `--config`, `--print-install-dir`, `--write-ignored-usb` y `--restart`.
  - La línea de log `phone USB port N`, que lee `tools/smoke-agent.py`.
  - Las rutas `/api/hooks/*`, que ya están escritas en `~/.claude/settings.json` y en los demás hooks instalados (`ClaudeHook.cs:449`).
  - Los nombres de los archivos de cada release (`PhoneBoxAgent-<v>-<rid>.zip`, `PhoneBox-<v>-<rid>.dmg`, `SHA256SUMS-<v>.txt`).

## Decisiones técnicas

- **Qt 6.8+ con CMake.** Módulos: Core, Network, HttpServer, WebSockets, Widgets, Test, más adelante Mqtt y Multimedia. En esta máquina está Qt 6.8.2 base; falta instalar `qt6-httpserver-dev` (y luego `qt6-websockets-dev` y `qt6-mqtt-dev`).
- **Servidor:** servidor HTTP/1.1 propio sobre `QTcpServer` (8765) y `QSslServer` (puerto USB y Wi-Fi), sin `QHttpServer`.
  - Cada petición sabe por qué puerto entró, que es lo que decide la puerta de acceso.
  - Controla el SSE y los `Content-Length: 0` de los POST sin cuerpo.
  - Evita depender de `qt6-httpserver-dev`, que no está instalado en esta máquina.
- **TLS:**
  - Se usa OpenSSL (`libcrypto`) directamente para leer y crear `lan-cert.pfx` y calcular el fingerprint. Qt no sabe generar certificados.
  - Se fuerza el backend OpenSSL de `QSslSocket` en las tres plataformas, para que el comportamiento sea el mismo.
- **Configuración:** se lee el mismo `config.json`.
  - El JSON de entrada admite comentarios y comas finales (`QJsonDocument` no los acepta, así que se limpian antes de leer).
  - Al guardar se conservan las secciones desconocidas, para no borrar ajustes de módulos que todavía no estén portados.
  - Se usa el mismo guardado atómico: `.tmp`, luego `.bak`, luego rename.
  - Se usa la misma `X-Config-Version` para detectar conflictos.
- **Recursos:** se embeben en `.qrc` los JSON existentes, sin copiarlos: `config.default*.json`, `widgets.json`, `templates.json` y los iconos. Se mueven al borrar .NET. No se sirve `/panel/`, porque solo lo usa la vista previa web; el teléfono tiene sus propios recursos.
- **Ajustes:** ventana Qt Widgets. El editor de páginas usa `QGraphicsView` con una rejilla. La vista previa en vivo es el teléfono conectado, que recibe los cambios por `cfgVersion`.
- **Una sola instancia** con `QLocalServer`. **Bandeja** con `QSystemTrayIcon` en las tres plataformas, así que Linux gana una bandeja que hoy no tiene.
- **Estructura:** todo en `desktop/`, con la forma de las otras apps del autor (`ve` y `metrodoro`): solo `app/` y `tests/`, sin `libs/`.
  - `CMakeLists.txt` y `cmake/PhoneboxBuild.cmake` (ayudante `phonebox_add_test`).
  - `app/include/` y `app/src/`: las cabeceras `.hpp` y las fuentes, planas, en ámbito global. `app/CMakeLists.txt` lista a mano las cabeceras y las fuentes, construye la biblioteca estática `phonebox-app` y el ejecutable `PhoneBoxAgent` (solo `src/main.cpp`).
  - `tests/`: pruebas de Qt Test (`tst_phonebox_*.cpp`, clases `TstPhonebox*`), que enlazan `phonebox-app`.
  - `CLAUDE.md` y `CHANGELOG.md` de `desktop/`, con las convenciones y el historial en español.
- **Convenciones de código:** las de `ve`, que el autor fijó en su `CLAUDE.md`.
  - Una clase por par `.hpp`/`.cpp`. Las utilidades sin estado son clases con métodos estáticos y constructor borrado. Las estructuras de solo datos se quedan con la clase que las posee.
  - Cada archivo empieza con dos líneas en blanco. Guarda `#ifndef NOMBRE_HPP` y `#endif`.
  - Los `#include` van en grupos con comentario de origen (`// own`, `// openssl`, `// qt`, `// std`, `// system`), con el nombre de la cabecera propia entre `<>`, y en orden alfabético dentro de cada grupo.
  - Orden en cada clase: secciones `public`, `public slots`, `signals`, `protected`, `private`. En `public`: tipos, constructores, destructor, miembros y métodos, en orden alfabético. Las definiciones del `.cpp` siguen el orden del `.hpp` y las listas de inicialización el de los miembros.
  - Miembros con guion bajo final (`config_`). Constantes en CamelCase (`MaxEvents`), sin prefijo `k` ni macros. Llaves Allman. Los ayudantes privados de un `.cpp` van en un `namespace` anónimo, indentado.
  - Comentarios y Doxygen en español. Los textos de la interfaz, en español, inglés y francés con `txt(es, en, fr)`. Los colores y tamaños van en un `.qss`, no en el código.
  - Mensajes de log con el prefijo de la clase (`[Agent]`) mediante macros que cada `.cpp` define a partir de `CLASS_NAME`.
- **Código por plataforma:** una interfaz por módulo y una implementación por sistema, en `*_linux.cpp`, `*_win.cpp` y `*_mac.mm`, elegidas en CMake.
- **Compilación:**
  - `cmake -S desktop -B build/debug`, y `cmake --build build/debug -j 8`; las pruebas con `ctest --test-dir build/debug --output-on-failure`.
  - Hay un directorio por modo dentro de `build/`, y nunca se usa `-j` sin número.
- **Comportamiento de referencia:** las pruebas xUnit de `agent/PhoneBox.Agent.Tests/` describen el comportamiento esperado. Se portan a QtTest las del protocolo: `EndpointTests`, `UsbLinkTests`, `PairingTests`, `PhoneLinkTests`, `BridgeApiTests`, `StateFrameCacheTests` y `PushEventTests`.

## Rama

Rama `feat/qt-desktop` creada desde `main`. Los commits siguen Conventional Commits, por ejemplo `feat(desktop): …`. CI añade un trabajo `desktop` con una matriz para Linux, Windows y macOS que compila, ejecuta QtTest y pasa `tools/smoke-agent.py` contra el binario Qt. El trabajo `agent` de .NET sigue igual hasta la etapa 8.

## Etapas (cada una termina con un agente usable en las 3 plataformas)

### Etapa 1: panel funcionando por USB

- **Arranque:** el esqueleto de CMake y la CI de las tres plataformas.
  - Opciones de línea de comandos con el mismo contrato.
  - Instancia única.
  - `AppPaths` (las mismas carpetas que .NET), el log `agent.log` y la línea `phone USB port N`.
- **Configuración:** `ConfigStore` con `Normalize` y `ToPublic`, solo para las secciones del núcleo: páginas, atajos, pantalla, clima, lan, noche y apariencia.
- **Conexión con el teléfono:**
  - TLS reutilizando o creando `lan-cert.pfx`.
  - Los tres servidores y la puerta de acceso.
  - `AdbReverse`: buscar adb, seguir los dispositivos, entregar la clave y el pin, hacer `reverse` y despertar la app.
- **API:**
  - `/api/stream`, `/api/state`, `/api/config`, `/api/info` y `/api/push`.
  - `/api/phone/battery`, `/api/run/{id}`, `/api/shortcuts/icon`, `/api/wallpaper`, `/api/font`, `/api/sound/{kind}` y `/api/proxy` (solo los hosts permitidos de `WidgetFeedProxy.cs`).
  - Las rutas que no se implementan todavía (`approvals`, `work`, `quotas`, `media` y otras) responden vacío o `null`.
- **Métricas:** `pc.cpu`, RAM, swap, red, discos y tiempo encendido.
  - Linux con `/proc`.
  - Windows con PDH y `GlobalMemoryStatusEx`.
  - macOS con `host_statistics` y `sysctl`.
- **Atajos:** de tipo comando, URL y abrir app (`Shortcuts.cs` y `CommandRunner.cs`).
- **Bandeja:** estado de la conexión, abrir la carpeta de configuración, recargar, iniciar con la sesión y salir. Más una ventana de estado mínima (teléfonos, adb, puertos).
- **Prueba clave:** el panel tiene que tolerar los campos `null`. Se revisa `main.js` y se prueba con el teléfono real; cada campo que falle recibe un valor vacío con la forma correcta.

**Estado: hecha en Linux.** Quedan fuera de esta etapa y se hacen más adelante: `/api/shortcuts/icon`, el fondo, la fuente y los sonidos (404), el GPU y los sensores (vacíos) y las funciones de pantalla en reposo (solo se mantiene despierta). El código de Windows y macOS (`HostMetrics_win.cpp`, `HostMetrics_mac.cpp`, `Autostart`) está escrito pero nunca se ha compilado. Falta probar el flujo con un teléfono real.

### Etapa 2: Wi-Fi, emparejamiento y webhooks

- **Wi-Fi:** el servidor en 8766, `/api/pair` por USB y el emparejamiento por QR (`/api/pair/start`, `claim`, `status` y `cancel`).
  - El enlace usa el formato `Pairing.cs:83-89`.
  - El QR se genera con `qrcodegen`, embebido.
- **Webhooks:** `push`, `notify`, `goto`, `refresh` y `DELETE`, con persistencia en `data.json`, más `/api/lan` y `/api/phones`.
- **Atajos de teclado** con `KeySender` por sistema: `SendInput` en Windows, `CGEvent` en macOS, y en Linux `xdotool`, `ydotool` o `wtype`.
- **Wake-on-LAN** y `/api/wake/macs`.

**Estado: hecha en Linux.**

- Hecho: Wi-Fi con `/api/pair`, `/api/pair/start|cancel|status|claim` (código de un solo uso, QR con un codificador propio, `QrCode`, en lugar de `qrcodegen`), `/api/lan`, `/api/phones`, los webhooks con `data.json`, `/api/proxy` con las protecciones contra SSRF, valores de atajos con `?value=`, `KeySender` y Wake-on-LAN.
- Atajos `builtin:` ya disponibles: `keys`, `text`, `macro` (pasos `keys:`, `text:`, `clipboard:`, `wait:` y `shortcut:`), `wake`, `lock`, `monitor-off` y `mute` (manda la tecla de silencio). Siguen sin estar: `cycle`, el micrófono del teléfono y los pasos `if:`/`else`/`endif`, `page:` y `paste:` de las macros.
- Diferencias con el agente .NET: la puerta de enlace de un adaptador solo se conoce en Linux, así que en Windows y macOS los adaptadores virtuales se saltan siempre (un conmutador externo de Hyper-V no cuenta); `ydotool` solo escribe texto, para las combinaciones hace falta `xdotool` o `wtype`; `viewport`, `webView` y `chromium` de `/api/phones` van vacíos.
- Probado: 16 pruebas de Qt Test (`ctest`), el emparejamiento por TLS contra el agente en ejecución con `curl`, el proxy contra `api.frankfurter.dev` y los QR decodificados con OpenCV (versiones 1 a 26).
- Sin probar: `KeySender` en Windows y macOS, y en Linux con `xdotool` o `wtype` reales (solo se prueba el análisis de teclas y el desvío), Wake-on-LAN contra otro equipo, y todo con un teléfono real.

### Etapa 3: ventana de ajustes completa (sustituye a settings.html)

**Estado: hecha en parte, en Linux.** Hechas: General, Conexión, Páginas (lienzo, plantillas, opciones de los widgets), Pantalla con noche y clima, y Atajos. Faltan: las subidas (las rutas del agente aún no existen), el editor de reglas, los campos de `display` que no están en la tabla de `DisplayPage`, las traducciones con Qt Linguist (hoy `Texts::txt` en es, en y fr) y los editores propios de los tipos de opción de integraciones (se editan como JSON). No se ha visto en Windows ni macOS.

- **Editor de páginas:** arrastrar y redimensionar widgets, y plantillas de `templates.json`.
- **Opciones de los widgets:** se generan a partir de `widgets.json`.
- **Editores:** atajos, reglas, pantalla, apariencia y clima, con búsqueda de ciudad en Open-Meteo.
- **Subidas:** fondo de pantalla, imágenes de página, fuente, iconos y sonidos.
- **Traducciones** con Qt Linguist, partiendo de `TrayStrings*.resx`.

### Etapa 4: PC y medios

**Estado: hecha en Linux.** Hechas: volumen general y por aplicación (`wpctl`/`pactl`), medios con cambio de reproductor y carátula (MPRIS por QtDBus), procesos con iconos (`/proc`), apps (`.desktop`), historial del portapapeles, baterías, el puente `/api/bridge/*`, el motor de reglas, la protección de carga (atajos o Home Assistant), la privacidad de micrófono y cámara, la batería del teléfono y las rutas de tiempo de uso (que, como en .NET, solo registran en Windows). Las condiciones de reglas que leen datos de etapas 6 y 7 (sesión, calendario, OBS, cuotas, CI, sitios web) se cumplirán cuando existan esas fuentes. `notify-send` no está instalado en todas las máquinas y las reglas de app al frente e inactividad solo funcionan en X11. Windows no tiene implementación de volumen, medios, procesos ni apps; el código de macOS no se ha compilado.

- Procesos y apps: lista, iconos, abrir y matar.
- Medios y volumen:
  - Windows con `Windows.Media.Control` y WASAPI.
  - Linux con MPRIS por QtDBus, y `pactl` o `wpctl`.
  - macOS con `MacMedia`.
- Puente de portapapeles y notificaciones: `/api/bridge/*` con su SSE y la repetición de eventos.
- Historial del portapapeles.
- Baterías de periféricos.
- Motor de reglas, protección de carga, privacidad de cámara y micrófono, y tiempo de uso.

### Etapa 5: multimedia avanzada y dispositivos

Estado: hecha en lo que se usa, en Linux. Hecho: el mezclador de aplicaciones y los volúmenes de aplicación y de dispositivo, los medidores de nivel, los controles de medios (reproducir, saltar, posición, aleatorio y repetir), el temporizador de sueño, el espectro de audio, el ecualizador de PipeWire, las acciones y atajos del deck, el logo de las radios, los comandos de bloqueo, pánico y apagado con confirmación, el trackpad (WebSocket), el dictado, el marco de fotos con carpeta local o Immich, las cámaras RTSP con ffmpeg, ADB por Wi-Fi y la GPU en el estado del sistema (NVIDIA, AMD e Intel). Pendientes (no se usan por ahora): Spotify y Plex, el puente USB de iOS, el directorio de emisoras y la búsqueda de logos en línea, MIDI, los perfiles, la bajada de volumen al hablar, pulsar para hablar y el mezclador externo del deck. Solo Windows o macOS y descartados en Linux: el micrófono del teléfono con scrcpy, la pantalla como cámara, la consola de apps, el historial del portapapeles de Windows, el tiempo de uso, el brillo por DDC/CI, los planes de energía, el cambio de escritorio virtual y los lectores de baterías Corsair y Razer.

- Control deck: mezclador, radio, Spotify y Plex.
- Espectro y ecualizador (QtMultimedia).
- Cámaras con ffmpeg.
- Marco de fotos con soporte de Immich.
- Micrófono del teléfono con scrcpy.
- Puente USB de iOS con usbmuxd y el desafío HMAC (`IosUsbBridge.cs`).
- ADB por Wi-Fi.
- Trackpad por WebSocket.
- Consola de apps y dictado.

### Etapa 6: integraciones de IA

Estado: hecha en lo que se usa, en Linux. Hecho: `ApprovalStore`, `/api/approvals`, los ganchos de Claude Code (con preguntas y respuesta desde el teléfono), Codex, Cursor, Pi, WorkBuddy y Copilot CLI con su instalación, las sesiones y la conversación de Claude Code y Codex, `/api/work`, las cuotas de Claude y Codex, y llama-swap. Pendientes (no se usan por ahora): OpenCode, CodexBar y su resumen, las cuotas y sesiones de Grok, Ollama, Vibe y Antigravity, las sesiones de Cursor, Pi, WorkBuddy y las de WSL, y el «Permitir siempre», el avance y los formularios de WorkBuddy.

- Los hooks de Claude, Codex, Cursor, Copilot, Pi y WorkBuddy, con las mismas rutas y el mismo comando `curl`, incluido WSL.
- `ApprovalStore`, `/api/approvals` y `/api/work`.
- `QuotaMonitor` (Claude, Codex, Grok, Ollama, Vibe y Antigravity), CodexBar, sesiones, OpenCode y llama-swap.

### Etapa 7: servicios externos y datos web

- Feeds, calendarios, bolsa, Guba y estado de sitios web.
- GitHub y GitHub stars.
- Home Assistant y MQTT (Qt MQTT).
- Discord, Steam con su biblioteca y otros juegos, Slack y Trello.
- OBS (QtWebSockets) y Docker.
- Impresoras Klipper, OctoPrint y Bambu.
- Letras de canciones.

### Etapa 8: actualización, distribución y retiro de .NET

- **Actualización:** `UpdateService` con los mismos nombres de archivos de release.
- **Paquetes:**
  - Windows: `windeployqt` e Inno Setup.
  - macOS: `macdeployqt` y dmg. Hay que ajustar `tools/make-macos-dmg.sh`, porque hoy rechaza dylibs sueltas.
  - Linux: tar o AppImage.
- **Distribución:**
  - `release.yml` con los 6 destinos (rids).
  - `setup.sh` y `setup.ps1` (quitar la detección de `PhoneBoxAgent.dll`), y `scripts/install.*`.
  - Scoop y winget.
  - `check-release.py`, que leerá la versión desde `desktop/CMakeLists.txt`.
- **Retiro de .NET:** borrar `agent/` y el trabajo de CI de .NET.
- **Documentación y licencia:** actualizar `README`, `docs/DEVELOPMENT.md`, `docs/SETUP.md` y `PRIVACY.md`, y poner la licencia (GPLv3 por usar módulos GPL de Qt) junto con `THIRD-PARTY-NOTICES`.

## Verificación (en cada etapa)

1. **Compilación:**
   ```sh
   cmake -S desktop -B build/debug -DCMAKE_BUILD_TYPE=Debug
   cmake --build build/debug -j 8
   ctest --test-dir build/debug
   ```
2. **Prueba de humo:** ejecutar `python3 tools/smoke-agent.py build/debug/bin/phonebox-server --version <v>`. Se adapta en cada etapa a las rutas que ya existen. En la etapa 1 comprueba:
   - las formas de `/api/state`, `/api/config` y `/api/info`;
   - un 401 en el puerto USB sin clave;
   - un 403 con un `Origin` ajeno.
3. **Comparación con .NET:** apuntar el agente .NET y el agente Qt a la misma copia de `config.json` (con `--config`) y comparar `/api/config` y las claves de `/api/state` con un script de diferencias.
4. **Teléfono real por USB:** instalar `app-release.apk` y ejecutar el agente Qt.
   - El panel tiene que mostrar las páginas, la CPU y la RAM en vivo, y ejecutar un atajo.
   - Tras reiniciar el agente, el teléfono se tiene que reconectar.
   - Si el teléfono ya estaba emparejado con el agente .NET, no debe pedir emparejar otra vez.
5. **CI:** compilar y probar en verde en las tres plataformas.
