# PhoneBox Agent (C++/Qt)

El agente de escritorio de PhoneBox reescrito en C++/Qt para Linux, Windows y macOS, sin .NET, JavaScript ni Node. Reemplaza a `agent/PhoneBox.Agent`, que se queda en la rama como referencia ejecutable hasta la etapa 8. Las apps de `android/` e `ios/` no cambian, así que este agente habla exactamente el mismo protocolo. El plan por etapas está en `../docs/QT-DESKTOP-PLAN.md`.

## Módulos

- `app/`: la biblioteca `phonebox-app` (todo el agente) y el ejecutable `phonebox-server` (`src/main.cpp`, solo el arranque).
- `tests/`: Qt Test (`phonebox_add_test()` en `tests/CMakeLists.txt`) y `smoke_agent.py`, que arranca el ejecutable de verdad.

Piezas de `app/`: `Agent` (los tres servidores y las rutas), `HttpServer`/`HttpConnection` (HTTP/1.1 con keep-alive y SSE sobre `QTcpServer` y `QSslServer`, sin `QHttpServer`), `RequestGate`/`Lan`/`UsbLink`/`BrowserGuard` (quién puede llegar a qué por cada puerto), `TlsIdentity` (el certificado `lan-cert.pfx`), `AdbReverse`/`AdbClient` (la clave USB y `adb reverse`), `ConfigStore`/`LooseJson` (el mismo `config.json`, con comentarios y comas finales), `PushStore`/`WebhookApi`/`WebhookBody` (webhooks y `data.json`), `PairingCodes`/`PairingApi`/`QrCode` (emparejamiento por Wi-Fi), `PhoneRegistry`, `FeedProxy` (`/api/proxy`), `WakeOnLan`, `SystemMonitor`/`HostMetrics` y `KeySender` (una implementación por sistema), `Shortcuts`/`ShortcutValues`, `EventStream`, `Tray`, `StatusWindow` (la ventana del agente, de Qt Widgets: nada se hace por la web), `SettingsWindow` con sus páginas (`GeneralPage`, `ConnectionPage`, `PagesPage`, `DisplayPage`, `ShortcutsPage`), `PageCanvas`/`GridLayout` (la rejilla de widgets), `OptionsForm`/`WidgetCatalog` (las opciones, leídas de `widgets.json`), `PcApi` (volumen, medios, procesos, apps, portapapeles y baterías) con `AudioControl`, `MediaControl`/`Mpris` (MPRIS por QtDBus), `ProcessList`, `AppCatalog`, `ClipboardHistory`, `BatteryList` y `ToolRunner` (programas del sistema, sin shell), `BridgeApi`/`BridgeStream`/`BridgeEventStream`/`ClipboardBridge`/`NotificationBridge`/`OneTimeCode` (el puente con el teléfono), `RuleEngine`/`AutomationApi`/`ChargeGuard`/`PhoneBattery`/`PrivacyMonitor`/`DesktopProbes` (reglas, carga y privacidad), `AppAudio`/`MediaArt` (volumen por app y carátula), `ApprovalStore`/`ClaudeHook`/`CodexHook`/`CursorHook`/`PiHook`/`WorkBuddyHook`/`HookApi` (permisos de agentes de IA contestados desde el teléfono), `ControlDeck`/`DeckActions`/`SleepTimer`/`SpectrumAnalyzer`/`AudioEqualizer`/`LevelMeters`/`RadioLogos`/`Mouse`/`Trackpad`/`Dictation`/`PanelWidgets`/`PhotoFrame`/`ImmichClient`/`CameraFeeds`/`JpegSplitter`/`WifiAdb`/`GpuMonitor` (los widgets de control, espectro, ecualizador, trackpad, dictado, fotos, cámaras y GPU del teléfono), `LlamaSwapMonitor`/`SessionMonitor`/`QuotaMonitor`/`ClaudeTranscript`/`CopilotApprovals`, `SingleInstance`, `CommandLine`, `Autostart`, `Texts`.

## Reglas del protocolo

- El teléfono fija (pin) el SHA-256 del certificado: hay que reutilizar `lan-cert.pfx`; uno nuevo obliga a emparejar otra vez.
- Las carpetas de ajustes son las del agente .NET, para que los ajustes y emparejamientos pasen de uno a otro. `config.json` conserva las secciones que este agente aún no conoce.
- Nada de lo que sale hacia el teléfono lleva comandos ni claves (`ConfigStore::toPublic`).
- La línea de registro `phone USB port N` la lee `smoke_agent.py` (y el humo del agente .NET).
- Una conexión TLS de `QSslServer` solo está lista en `pendingConnectionAvailable`, no en `newConnection`.
- Un servidor que espera a la red (`FeedProxy`) responde de forma asíncrona con el `HttpResponder`; nunca bloquea el bucle de eventos.
- `QLocalServer::listen` le quita el nombre a un servidor vivo: la instancia única usa `QLockFile`.

## Compilar

```bash
cmake -S desktop -B build/debug && cmake --build build/debug -j 8
ctest --test-dir build/debug --output-on-failure
```

Binario en `build/<modo>/bin`. C++23, Qt 6.8+ (Core, Gui, Network, Widgets, Test y, en Linux, DBus), OpenSSL 3 y CMake 3.20+. `-DPHONEBOX_SANITIZE=ON` activa ASan y UBSan; `-DPHONEBOX_BUILD_TESTS=OFF` omite las pruebas. Sin sesión gráfica, `QT_QPA_PLATFORM=offscreen`.

## Convenciones de código

Las de `~/.claude/CLAUDE.md` aplican, y las de la app `ve` del autor:

- Cabeceras `.hpp` en `app/include/`, fuentes en `app/src/`, en ámbito global. Los `CMakeLists.txt` listan los archivos a mano y en orden alfabético.
- Includes agrupados con comentario de origen en minúsculas (`// own`, `// openssl`, `// qt`, `// std`, `// system`), en orden alfabético dentro de cada grupo. Las cabeceras propias van entre `<>`.
- Una clase por par `.hpp`/`.cpp`. Las utilidades sin estado son clases con métodos estáticos y constructor borrado.
- Orden en cada clase: `public`, `public slots`, `signals`, `protected`, `private`, `private slots`; en `public` miembros y métodos en orden alfabético. Las definiciones del `.cpp` siguen el orden del `.hpp`. `auditar-estilo-cpp` lo comprueba.
- Miembros con guion bajo final, constantes en CamelCase, llaves Allman, ayudantes privados de un `.cpp` en un `namespace` anónimo indentado.
- Todo archivo empieza con exactamente dos líneas en blanco.
- Registro con `PHONEBOX_INFO()` y `PHONEBOX_WARNING()`, que cada `.cpp` define a partir de `CLASS_NAME`.
- Comentarios y Doxygen en español. Los textos de la interfaz, en español, inglés y francés con `Texts::txt`.
- `.gitignore` ignora `*.txt`: los `CMakeLists.txt` de `desktop/` tienen su excepción; un archivo `.txt` nuevo hay que añadirlo con `git add -f`.
- `emit` es una macro de Qt: un método propio no puede llamarse así.

## Documentación

Al cambiar el protocolo, las opciones o el proceso de build, actualizar `CHANGELOG.md` (Keep a Changelog, en español) y `../docs/QT-DESKTOP-PLAN.md`.
