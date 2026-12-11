# Cambios

Formato [Keep a Changelog](https://keepachangelog.com/es-ES/1.1.0/).

## [Sin publicar]

### Agregado

- Etapa 5 (cambio): el ejecutable se llama `phonebox-server`, todo en minúscula (antes `PhoneBoxAgent`). Los scripts de instalación y de release siguen con el nombre del agente .NET hasta la etapa 8.
- Etapa 5: el widget Trackpad (`/api/trackpad` por WebSocket o POST; mover, pulsar, arrastrar y desplazar; XTest en X11 y `ydotool` en Wayland). Solo en Linux por ahora.
- Etapa 5: la GPU en el estado del sistema (`pc.gpu` y `pc.gpus`, solo Linux): NVIDIA por `nvidia-smi` y AMD o Intel por sysfs, con carga, memoria, temperaturas, potencia, relojes, ventilador y controlador. Solo se lee mientras una página muestra un widget que usa la GPU (detalles, o una métrica, indicador o gráfico con serie de GPU); no despierta una tarjeta que el núcleo suspendió y `nvidiaSmi: false` lo apaga. Probado en vivo con una GTX 1660 SUPER; AMD solo con datos de prueba, y falta la carga de Intel (necesita leer `fdinfo`).
- Etapa 5: los comandos del sistema del control deck: bloquear, apagar la pantalla, el pánico (silencia todas las salidas y entradas) y apagar, reiniciar, suspender o hibernar con `controls.allowPower` y confirmación en dos pasos (armar y confirmar entre 1,5 y 6 s después). La parte de apagar no se ejecutó de verdad, solo sus rechazos.
- Etapa 5: los medidores de nivel del mezclador (`/api/controls/levels`, solo Linux y solo con `controls.linuxLevels` y un widget con medidor): un `parec` por salida, entrada y flujo de aplicación, que se paran 5 s después de la última lectura. Los flujos se miden por el monitor de la salida por defecto. Probado en vivo con música sonando.
- Etapa 5: ADB por Wi-Fi (depuración inalámbrica): en la página Conexión, emparejar con el código de seis cifras y conectar con `adb pair` y `adb connect`. Solo direcciones de la red local o de Tailscale; el código va por la entrada estándar de adb y de su salida solo se registra el tipo de fallo. Probado el camino de fallo contra un puerto cerrado, no un emparejamiento real con un teléfono.
- Etapa 5: el logo de las radios del control deck (`/api/controls/radio-logo`): la imagen que el usuario puso en la acción, bajada solo de direcciones públicas (con las redirecciones comprobadas y solo imágenes raster), o un monograma. No busca el logo en directorios de radios en línea ni trae el directorio de emisoras (era para la página web de ajustes).
- Etapa 5: el ecualizador de diez bandas del widget Ecualizador (solo Linux): una cadena de filtros de PipeWire (`pipewire -c equalizer.conf`) que se pone como salida por defecto y devuelve el sonido a la salida de antes al apagarla; sigue viva si el agente se cierra y se reconoce al volver. Probado de verdad: enciende, aplica una banda, apaga y restaura la salida.
- Etapa 5: el marco de fotos también lee un álbum de Immich (`photos.source` = `immich`, `immichUrl`, `immichKey`, `immichAlbum`), con los ajustes en la página Pantalla y un botón que lista los álbumes. La foto se pide al servidor al servirla y la lista dice `scanning` mientras se lee el álbum. Probado con un servidor Immich simulado, no con uno real.
- Etapa 5: las cámaras RTSP del widget Cámara (`/api/camera`: ffmpeg solo mientras alguien la pide, se reinicia con espera creciente, 204 si el widget ya tiene la imagen y las claves tapadas en el registro). La pantalla del equipo como cámara es de Windows. No probé con una cámara real: solo el camino de fallo y las pruebas unitarias.
- Etapa 5: las acciones del control deck (`controls.actions`: tareas y servidores con su salida, sonidos y radios con ffplay, mpv o vlc, teclas, texto, atajos, rutas de audio con `pactl` y OSC) y la lista de atajos en `/api/controls/state`. Quedan sin hacer MIDI, los flujos de GitHub y el mezclador externo.
- Etapa 5: el marco de fotos con una carpeta local (`/api/photos`: ids por ejecución, fotos reducidas a 1600 px y el nombre del archivo si el widget lo pide). `photos.folder` se escribe a mano en `config.json`; falta Immich y su ajuste en la ventana.
- Etapa 5: las barras de espectro (`/api/spectrum` y el evento `spectrum` del flujo: 48 bandas a 30 por segundo, capturando el monitor de la salida con `parec` solo mientras un widget lo pide).
- Etapa 5: el dictado (`/api/dictate`: teclea el texto en la app activa y pulsa la fila de teclas) y `/api/console`, que en Linux dice que la consola de apps necesita Windows (igual que el agente .NET).
- Etapa 5, primera parte (Linux): el mezclador de aplicaciones y los volúmenes de aplicación y de dispositivos (`/api/controls/state`, `/levels` y `/command/{session,device}`, con `pactl`), una fila por aplicación aunque suene en varias pestañas. Sin medidores de nivel todavía. Los widgets de medios (`media`, con reproducir, siguiente, anterior, posición, aleatorio y repetir) usan MPRIS, con el temporizador de sueño (baja el volumen los últimos 30 s y pausa).
- Varias fuentes de medios: el panel recibe `players` y `playerIndex` para deslizar entre ellas; `playerctld` ya no cuenta como fuente y la integración de Plasma sí, salvo que repita a otra.
- Etapa 6, primera parte (Linux): `ApprovalStore` con `/api/approvals` y la decisión del teléfono, y los ganchos de Claude Code (`/api/hooks/claude/permission`, `/continued` y `/stop`) que esperan al teléfono sin bloquear al resto, con su instalación en `~/.claude/settings.json` (`/api/claude/hook`). Los ganchos de Codex, Cursor, Pi y WorkBuddy con su instalación (`/api/{codex,cursor,pi,workbuddy}/hook`), y las preguntas de Claude Code (`AskUserQuestion`) con botones y respuesta escrita desde el teléfono. Las sesiones de Claude Code y de Codex (`SessionMonitor`) con `/api/work` y el evento `work` del flujo. La cuota de Claude (API de uso de Anthropic, con la sesión de Claude Code, el retroceso y `Retry-After`) y la de Codex (de sus sesiones) en `/api/quotas`. La conversación de una sesión de Claude Code en `/api/work/conversation`, con «Mostrar la conversación en el teléfono» encendido. El puente de GitHub Copilot CLI (`/api/hooks/copilot/permission`: registrar, consultar, cancelar y el historial). El monitor de llama-swap (`/api/llamaswap`: modelos cargados, actividad de hoy y peticiones en curso por el flujo de eventos, sin rutas ni bytes). Quedan pendientes OpenCode, CodexBar, las cuotas y sesiones de Grok, Ollama, Vibe y Antigravity, y lo propio de WorkBuddy.
- Etapa 1 del agente de escritorio en C++/Qt: el panel del teléfono funciona por USB con datos reales de la PC (CPU, memoria, red, discos y tiempo encendido).
- Servidores local (HTTP), USB (TLS en un puerto libre) y Wi-Fi (TLS, opcional) con las mismas reglas de acceso que el agente .NET.
- `adb reverse`, lectura de la clave de la app y entrega de la huella del certificado.
- Rutas `/api/info`, `/api/state`, `/api/config`, `/api/stream`, `/api/catalog`, `/api/push`, `/api/approvals`, `/api/quotas`, `/api/media`, `/api/phone/battery` y `/api/run/{id}`; las que aún no tienen datos responden vacío con la forma esperada.
- Atajos de programa, dirección y archivo, con pulsación larga y atajos de encendido/apagado.
- Ventana del agente en Qt Widgets (teléfono, adb, puertos y accesos a la carpeta, el archivo de ajustes y el registro) que abre la bandeja; ya no se abre ninguna página web.
- Bandeja del sistema, instancia única, inicio con la sesión y las opciones `--port`, `--config`, `--print-install-dir`, `--write-ignored-usb` y `--restart`.

- Etapa 2: Wi-Fi con emparejamiento por código de un solo uso y QR (`/api/pair`, `/api/pair/start|cancel|status|claim`, `/api/lan`, `/api/phones`), con un codificador de QR propio.
- Webhooks `/api/push`, `/api/notify`, `/api/goto` y `/api/refresh`, con los valores empujados guardados en `data.json` (con vencimiento y límites).
- `/api/proxy` para los feeds públicos de los widgets: solo cinco hosts por HTTPS, con protección contra SSRF y sin redirecciones.
- Valores numéricos para los atajos con rango (`POST /api/run/{id}?value=`), comprobados por el agente y pasados como argumento propio.
- `KeySender` y los atajos `builtin:keys`, `text`, `macro`, `wake`, `lock`, `monitor-off` y `mute`; Wake-on-LAN con `/api/wake/macs`.

- Etapa 3: ventana de ajustes en Qt Widgets (sustituye a `settings.html`) con las secciones General, Conexión (Wi-Fi, claves, emparejamiento con QR), Páginas (lienzo de 12 columnas con arrastre y redimensionado, plantillas y opciones de los widgets generadas desde `widgets.json`), Pantalla (con modo noche y clima, y búsqueda de ciudad en Open-Meteo) y Atajos.

- Etapa 4 (Linux): volumen general (`/api/volume`), medios con controles (`/api/media`, `/api/media/{acción}`), lista y terminación de procesos (`/api/procs*`, solo con un widget de procesos que lo permita), apps instaladas con su icono y apertura por id (`/api/apps*`), historial del portapapeles (`/api/clipboard*`, solo en memoria y solo si un widget lo permite) y baterías de dispositivos (`/api/batteries`). El estado ya trae `media` y `audio`.
- Etapa 4, puente con el teléfono: portapapeles y notificaciones (`/api/bridge/clipboard`, `/api/bridge/notification`, `/api/bridge/notification/test`) con su flujo SSE `/api/bridge/stream` y la repetición por `Last-Event-ID`; detección y copia de códigos de un solo uso. Las notificaciones se muestran con `notify-send`.
- Etapa 4, automatización: motor de reglas (`RuleEngine`, con pausa en `/api/rules/pause` y prueba en `/api/rules/test`), batería del teléfono (`/api/phone/battery`), protección de carga por atajos (`/api/charge`, `/api/charge/test`) y privacidad de micrófono y cámara (`privacy` en el estado, leído de ALSA y `/proc`). Las condiciones de sesión, calendario, OBS, cuotas, CI y sitios web aún no se cumplen nunca.
- Etapa 4: iconos de procesos (`/api/procs/icon`, desde el lanzador `.desktop` del programa), protección de carga con una entidad de Home Assistant (API REST) y las rutas de tiempo de uso (`/api/computer-time*`), que, como en el agente .NET, solo registran en Windows y en el resto responden `supported: false`.
- Etapa 4, medios: volumen de la app que suena (`/api/media/volume`, con `pactl`), cambio de reproductor (`/api/media/select`) y carátula (`/api/art`).

- Emparejamiento por descubrimiento (opcional, apagado por defecto): el PC se anuncia con una baliza UDP multicast y atiende `/api/pair/request` y `/api/pair/poll`; un aviso muestra el nombre del teléfono y un número de seis dígitos que se compara con el del teléfono. Protocolo en `docs/DISCOVERY-PAIRING.md`. La app Android lo usa desde «Buscar computadoras en esta red» en los ajustes de conexión.

### Cambiado

- Los medios en Linux se leen y se controlan por MPRIS con QtDBus (`Mpris`), sin `playerctl`: ya no hace falta instalar nada para ver lo que suena en Brave, Spotify o VLC.

- El código QR y el enlace de emparejamiento usan `phonebox://pair?...`, que abre la app directamente: ya no pasan por la página de GitHub Pages ni se ofrece la dirección de descarga del APK en `/api/pair/start`.

### Corregido

- Los `CMakeLists.txt` de `desktop/` no estaban en el repositorio por la regla `*.txt` del `.gitignore`: la rama no compilaba desde un clon limpio.

### Pendiente

- Etapa 4 en Windows: volumen, medios, procesos y apps; en macOS: medios, iconos y baterías. Lo escrito para macOS no se ha compilado.

- Etapa 3: subida de fondo, imágenes, fuente, iconos y sonidos, reglas, y traducciones con Qt Linguist; probar la ventana en Windows y macOS.

- Los atajos `builtin:cycle`, el micrófono del teléfono y los pasos `if:` de las macros.
- Probar `KeySender` y el resto de la etapa 2 en Windows y macOS.
- Probar `HostMetrics` en Windows y macOS, y todo el flujo con un teléfono real.
