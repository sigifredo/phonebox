

// own
#include <AppPaths.hpp>
#include <PiHook.hpp>

// qt
#include <QDir>
#include <QFile>
#include <QFileInfo>

namespace
{
    PiHook::Target target(const QString &label, const QString &agentDir)
    {
        PiHook::Target found;

        found.label = label;
        found.path = agentDir + QStringLiteral("/extensions/") + QLatin1String(PiHook::FileName);
        found.exists = QFileInfo(agentDir).isDir();
        found.installed = found.exists && PiHook::installed(found.path);

        return found;
    }

    QString piDir()
    {
        // La misma resolución que el lector de sesiones: PI_CODING_AGENT_DIR, o ~/.pi/agent si no está puesto.
        const QString dir = qEnvironmentVariable("PI_CODING_AGENT_DIR");

        return QDir::cleanPath(dir.isEmpty() ? QDir::homePath() + QStringLiteral("/.pi/agent") : dir);
    }

    QString configureOne(bool install, int port, int timeoutSec, const PiHook::Target &t)
    {
        if (!install)
        {
            // Solo se quita lo nuestro: un archivo ajeno se queda.
            if (t.installed)
                QFile::remove(t.path);

            return {};
        }

        if (QFileInfo::exists(t.path) && !t.installed)
            return QStringLiteral("%1 is not PhoneBox's extension; move it away to install the hook").arg(t.path);

        QDir().mkpath(QFileInfo(t.path).absolutePath());

        // Primero junto al destino, con un nombre que no acaba en .ts (así el agente nunca lo carga), y luego se mueve encima: una escritura que falla a medias
        // deja la extensión instalada como estaba, no un archivo vacío que el siguiente «Instalar» llame ajeno.
        const QString temp = QFileInfo(t.path).absolutePath() + QStringLiteral("/.") + QFileInfo(t.path).fileName() + QStringLiteral(".tmp");

        if (!AppPaths::writePrivate(temp, PiHook::extensionText(port, timeoutSec, t.label).toUtf8()))
            return QStringLiteral("could not write %1").arg(temp);

        QFile::remove(t.path);

        if (!QFile::rename(temp, t.path))
        {
            QFile::remove(temp);

            return QStringLiteral("could not write %1").arg(t.path);
        }

        return {};
    }
} // namespace

QString PiHook::configureAll(bool install, int port, int timeoutSec)
{
    const QList<Target> all = targets();
    bool any = false;
    QString error;

    for (const Target &t : all)
        any |= t.exists;

    // Instalar sin carpeta de agente diría «hecho» sin escribir nada: se nombran las carpetas donde se buscó. Quitar sin carpeta es éxito: no hay nada que borrar.
    if (install && !any)
    {
        QStringList looked;

        for (const Target &t : all)
            looked.append(QFileInfo(t.path).absolutePath().chopped(QStringLiteral("/extensions").size()));

        return QStringLiteral("No agent folder to install into: looked in %1").arg(looked.join(QStringLiteral(" and ")));
    }

    for (const Target &t : all)
        if (t.exists)
            if (const QString e = configureOne(install, port, timeoutSec, t); !e.isEmpty() && error.isEmpty())
                error = e;

    return error;
}

QString PiHook::extensionText(int port, int timeoutSec, const QString &source)
{
    return QStringLiteral(R"TS(%1
// PhoneBox: ask on the phone before %2 runs a tool that changes something on this computer.
// Installed from PhoneBox's settings; "Remove hook" there deletes this file.
//
// Fail-open: PhoneBox closed, no phone, or no answer in time, and the tool call goes ahead as usual.
const PHONEBOX_ENDPOINT = "http://127.0.0.1:%3%4";
const PHONEBOX_SOURCE = "%2";
const PHONEBOX_TIMEOUT_MS = %5 * 1000;
// Pi's own tool names, mapped to the names the phone card shows. Reading is left alone.
const PHONEBOX_TOOLS: Record<string, string> = { bash: "Bash", write: "Write", edit: "Edit" };
// only the names above are dangerous: a name that merely exists on every object (toString, constructor) is not
// node:http rather than fetch: fetch goes through HTTP_PROXY when the runtime honours it, and a proxy must never see
// the command, the path or the file content this request carries. A loopback connection is made directly.
import http from "node:http";

function askPhoneBox(body: string, signal: AbortSignal): Promise<any> {
  return new Promise((resolve, reject) => {
    // host, port and path spelled out with a private Agent: no proxy is consulted, whatever the environment says
    const target = new URL(PHONEBOX_ENDPOINT);
    const req = http.request({
      host: target.hostname,
      port: target.port,
      path: target.pathname,
      method: "POST",
      headers: { "content-type": "application/json", "content-length": Buffer.byteLength(body) },
      agent: new http.Agent(),
      signal,
    }, (res) => {
      let raw = "";
      res.setEncoding("utf8");
      res.on("data", (chunk) => { raw += chunk; });
      res.on("end", () => { try { resolve(JSON.parse(raw)); } catch (e) { reject(e); } });
      // an answer cut off mid-body is not an answer: settle now, so the tool call goes ahead instead of waiting
      res.on("close", () => { if (!res.complete) reject(new Error("the answer was cut off")); });
      res.on("error", reject);
    });
    req.on("error", reject);
    req.end(body);
  });
}

export default function (pi: any) {
  // Pi passes the call's context too: Esc in Pi aborts it, and the phone's card goes with the call
  pi.on("tool_call", async (event: any, ctx: any) => {
    const tool = Object.hasOwn(PHONEBOX_TOOLS, event.toolName) ? PHONEBOX_TOOLS[event.toolName] : undefined;
    if (!tool) return;
    let answer: any;
    try {
      const aborted = AbortSignal.any([AbortSignal.timeout(PHONEBOX_TIMEOUT_MS), ctx?.signal].filter(Boolean));
      const body = await askPhoneBox(JSON.stringify({
        hook_event_name: "PermissionRequest",
        source: PHONEBOX_SOURCE,
        session_id: "",
        cwd: process.cwd(),
        tool_name: tool,
        tool_input: event.input,
      }), aborted);
      // PhoneBox answers Pi in Pi's own shape: only a Deny comes back as { block: true }
      answer = body?.block === true ? body : undefined;
    } catch {
      return; // no answer of any kind: the call goes on
    }
    if (answer) return { block: true, reason: answer.reason ?? "Denied from the PhoneBox panel." };
  });
}
)TS")
        .arg(QLatin1String(Marker), source, QString::number(port), QLatin1String(Endpoint), QString::number(qBound(10, timeoutSec, 3600) + 5));
}

QString PiHook::handle(const QJsonObject &input, const ClaudeHook::Settings &settings, ClaudeHook::Environment &environment, ClaudeHook::Output output)
{
    const QString source = input.value(QStringLiteral("source")).toString() == QLatin1String(GentleShellSource) ? QLatin1String(GentleShellSource) : QLatin1String(PiSource);

    if (!(source == QLatin1String(GentleShellSource) ? settings.gentleShellApprovals : settings.piApprovals))
    {
        output({});

        return {};
    }

    // Permitir, y todos los casos sin respuesta, dejan la llamada como estaba: este gancho puede detener una herramienta, nunca ejecutarla.
    return ClaudeHook::decide(input, settings, environment, source, -1, [output](const QString &decision) {
        output(decision == QLatin1String("deny") ? QJsonObject{{"block", true}, {"reason", "Denied from the PhoneBox panel."}} : QJsonObject());
    });
}

bool PiHook::installed(const QString &path)
{
    QFile file(path);

    if (!file.open(QIODevice::ReadOnly))
        return false;

    const QString text = QString::fromUtf8(file.readAll());

    return text.contains(QLatin1String(Marker)) && text.contains(QLatin1String(Endpoint));
}

QList<PiHook::Target> PiHook::targets()
{
    const QString pi = piDir();
    const QString shell = QDir::cleanPath(QDir::homePath() + QStringLiteral("/.gentle-shell/agent"));

    // Una carpeta, un destino: es de Gentle Shell, así que su etiqueta y su interruptor deciden la tarjeta.
    if (pi == shell)
        return {target(QLatin1String(GentleShellSource), shell)};

    return {target(QLatin1String(PiSource), pi), target(QLatin1String(GentleShellSource), shell)};
}
