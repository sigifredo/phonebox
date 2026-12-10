# Cambios

Formato [Keep a Changelog](https://keepachangelog.com/es-ES/1.1.0/).

## [Sin publicar]

### Agregado

- Etapa 1 del agente de escritorio en C++/Qt: el panel del teléfono funciona por USB con datos reales de la PC (CPU, memoria, red, discos y tiempo encendido).
- Servidores local (HTTP), USB (TLS en un puerto libre) y Wi-Fi (TLS, opcional) con las mismas reglas de acceso que el agente .NET.
- `adb reverse`, lectura de la clave de la app y entrega de la huella del certificado.
- Rutas `/api/info`, `/api/state`, `/api/config`, `/api/stream`, `/api/catalog`, `/api/push`, `/api/approvals`, `/api/quotas`, `/api/media`, `/api/phone/battery` y `/api/run/{id}`; las que aún no tienen datos responden vacío con la forma esperada.
- Atajos de programa, dirección y archivo, con pulsación larga y atajos de encendido/apagado.
- Ventana del agente en Qt Widgets (teléfono, adb, puertos y accesos a la carpeta, el archivo de ajustes y el registro) que abre la bandeja; ya no se abre ninguna página web.
- Bandeja del sistema, instancia única, inicio con la sesión y las opciones `--port`, `--config`, `--print-install-dir`, `--write-ignored-usb` y `--restart`.

### Pendiente

- `/api/proxy`, el emparejamiento por Wi-Fi, los webhooks y los atajos `builtin:*` (etapa 2).
- Probar `HostMetrics` en Windows y macOS, y todo el flujo con un teléfono real.
