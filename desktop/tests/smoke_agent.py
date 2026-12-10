"""Arranca el agente de escritorio (C++/Qt) con ajustes aislados y comprueba el contrato de la etapa 1."""
import argparse, json, os, pathlib, re, ssl, subprocess, tempfile, time, urllib.error, urllib.request

parser = argparse.ArgumentParser()
parser.add_argument("executable")
parser.add_argument("--version", required=True)
parser.add_argument("--port", type=int, default=18766)
args = parser.parse_args()

executable = pathlib.Path(args.executable).resolve()
base = f"http://127.0.0.1:{args.port}"
env = dict(os.environ, QT_QPA_PLATFORM=os.environ.get("QT_QPA_PLATFORM", "offscreen"))

with tempfile.TemporaryDirectory(prefix="phonebox-smoke-") as work:
    config = pathlib.Path(work) / "config.json"
    config.write_text(json.dumps({
        "deviceSerial": "__smoke_no_device__",
        "pages": [{"template": "home"}],
        "shortcuts": [{"id": "smoke-ok", "label": "Ok", "cmd": "builtin:lock"}],
        "lan": {"enabled": False, "token": "smoke-lan-key", "webhookToken": "smoke-webhook-key"},
    }))

    with tempfile.TemporaryFile(mode="w+b") as log:
        proc = subprocess.Popen([str(executable), "--config", str(config), "--port", str(args.port)], stdout=log, stderr=log, env=env)

        def get(path, headers=None):
            request = urllib.request.Request(base + path, headers=headers or {})
            return json.load(urllib.request.urlopen(request, timeout=3))

        def status(url, method="GET", headers=None, context=None):
            request = urllib.request.Request(url, method=method, headers=headers or {}, data=b"{}" if method == "POST" else None)
            try:
                with urllib.request.urlopen(request, timeout=3, context=context) as response:
                    return response.status
            except urllib.error.HTTPError as error:
                return error.code

        try:
            deadline = time.monotonic() + 40
            while True:
                if proc.poll() is not None:
                    raise AssertionError("El agente terminó antes de estar listo")
                try:
                    pc = get("/api/state").get("pc") or {}
                    if pc.get("cpu") is not None and pc.get("ramTotalGb", 0) > 0:
                        break
                except (OSError, ValueError):
                    pass
                assert time.monotonic() < deadline, "La API no estuvo lista a tiempo"
                time.sleep(0.3)

            assert get("/api/info")["version"] == args.version, "La versión no coincide"

            state = get("/api/state")
            for key in ("ts", "host", "os", "cfgVersion", "pushVersion", "evSeq", "events", "pc", "toggles", "cycles"):
                assert key in state, f"/api/state sin {key}"

            published = get("/api/config")
            assert published["version"] and published["config"]["pages"], "/api/config vacío"
            assert [p["id"] for p in published["config"]["pages"]] == ["home"], "Las páginas no se armaron desde la plantilla"
            dump = json.dumps(published)
            assert "smoke-lan-key" not in dump and "smoke-webhook-key" not in dump, "Una clave llegó al teléfono"
            assert "builtin:lock" not in dump, "Un comando llegó al teléfono"

            catalog = get("/api/catalog")
            assert catalog["cols"] == 12 and catalog["widgets"] and catalog["templates"], "/api/catalog incompleto"

            assert status(base + "/api/state", headers={"Origin": "https://foreign.example"}) == 403, "Se aceptó un origen ajeno"
            assert status(base + "/api/state", headers={"Host": "foreign.example"}) == 403, "Se aceptó un Host ajeno"
            assert status(base + "/api/bridge/clipboard") == 403, "El puente del teléfono respondió en el puerto local"

            deadline = time.monotonic() + 10
            while True:
                log.seek(0)
                found = re.search(rb"phone USB port (\d+)", log.read())
                if found:
                    break
                assert time.monotonic() < deadline, "Falta la línea phone USB port"
                time.sleep(0.3)

            usb = f"https://127.0.0.1:{int(found.group(1))}"
            tls = ssl.create_default_context()
            tls.check_hostname = False
            tls.verify_mode = ssl.CERT_NONE
            assert status(usb + "/api/state", context=tls) == 401, "El puerto USB respondió sin clave"
            assert status(usb + "/api/state", headers={"Authorization": "Bearer " + "A" * 43}, context=tls) == 401, "El puerto USB aceptó una clave desconocida"
            assert status(usb + "/api/state", headers={"Origin": "https://foreign.example"}, context=tls) == 403, "El puerto USB aceptó un origen de navegador"

            first = time.time()
            with urllib.request.urlopen(base + "/api/stream", timeout=5) as stream:
                head = stream.read(7)
                assert head == b"event: ", "El flujo no abrió con un evento"
            assert time.time() - first < 3, "El flujo tardó en mandar el primer estado"

            print("OK")
        finally:
            proc.terminate()
            try:
                proc.wait(timeout=10)
            except subprocess.TimeoutExpired:
                proc.kill()
