

// own
#include <GpuMonitor.hpp>

// qt
#include <algorithm>
#include <cmath>
#include <QDir>
#include <QFile>
#include <QJsonArray>
#include <QRegularExpression>
#include <QSet>
#include <QStandardPaths>

namespace
{
    constexpr double GiB = 1024.0 * 1024 * 1024;
    constexpr qint64 RetryMs = 5000;

    double nan() { return qQNaN(); }

    QString readText(const QString &dir, const QString &name)
    {
        QFile file(QDir(dir).filePath(name));

        return file.open(QIODevice::ReadOnly) ? QString::fromUtf8(file.readAll()).trimmed() : QString();
    }

    double number(const QString &dir, const QString &name)
    {
        if (dir.isEmpty())
            return nan();

        bool ok = false;
        const double value = readText(dir, name).toDouble(&ok);

        return ok ? value : nan();
    }

    qint64 hex(const QString &text)
    {
        bool ok = false;
        const qint64 value = text.toLongLong(&ok, 16);

        return ok ? value : -1;
    }

    double round(double value, int decimals)
    {
        if (std::isnan(value))
            return value;

        const double scale = std::pow(10.0, decimals);

        return std::round(value * scale) / scale;
    }

    /// @brief La frecuencia (MHz) de la línea marcada con `*` en `pp_dpm_sclk` y similares: `1: 1500Mhz *`.
    double dpmCurrent(const QString &text)
    {
        static const QRegularExpression active(QStringLiteral("(\\d+)\\s*[Mm][Hh][Zz]\\s*\\*"));
        const QRegularExpressionMatch match = active.match(text);

        return match.hasMatch() ? match.captured(1).toDouble() : nan();
    }

    QHash<QString, double> hwmonTemps(const QString &hw)
    {
        QHash<QString, double> out;

        if (hw.isEmpty())
            return out;

        for (int i = 1; i <= 16; ++i)
        {
            const double value = number(hw, QStringLiteral("temp%1_input").arg(i));

            if (std::isnan(value) || value <= 0 || value > 200000)
                continue;

            const QString label = readText(hw, QStringLiteral("temp%1_label").arg(i)).toLower();

            out.insert(label.isEmpty() ? QStringLiteral("temp%1").arg(i) : label, value / 1000.0);
            out.insert(QStringLiteral("temp%1").arg(i), value / 1000.0);
        }

        return out;
    }

    QString firstSubdir(const QString &dir)
    {
        const QStringList names = QDir(dir).entryList(QDir::Dirs | QDir::NoDotAndDotDot, QDir::Name);

        return names.isEmpty() ? QString() : QDir(dir).filePath(names.first());
    }

    bool isNvidiaCardAsleep()
    {
        bool any = false;
        bool allAsleep = true;

        for (const QString &card : QDir(QStringLiteral("/sys/class/drm")).entryList({QStringLiteral("card?")}, QDir::Dirs, QDir::Name))
        {
            const QString dev = QStringLiteral("/sys/class/drm/%1/device").arg(card);

            if (hex(readText(dev, QStringLiteral("vendor"))) != 0x10de)
                continue;

            any = true;
            allAsleep = allAsleep && readText(dev, QStringLiteral("power/runtime_status")) == QLatin1String("suspended");
        }

        return any && allAsleep;
    }
} // namespace

GpuMonitor::GpuMonitor(QObject *parent)
    : QObject(parent)
{
}

GpuMonitor::~GpuMonitor() { stopNvidia(); }

QJsonArray GpuMonitor::json() const
{
    QList<Gpu> all = sysfs_;

    // Las de nvidia-smi, por índice.
    QList<int> keys = nvidia_.keys();

    std::sort(keys.begin(), keys.end());

    for (const int key : keys)
        all.append(nvidia_[key]);

    // Primero las discretas, y entre ellas la de más memoria.
    std::stable_sort(all.begin(), all.end(), [](const Gpu &a, const Gpu &b) {
        if (a.integrated != b.integrated)
            return !a.integrated;

        return (std::isnan(a.vramTotal) ? 0 : a.vramTotal) > (std::isnan(b.vramTotal) ? 0 : b.vramTotal);
    });

    QJsonArray out;

    for (const Gpu &gpu : all)
        out.append(toJson(gpu));

    return out;
}

bool GpuMonitor::parseNvidiaLine(const QString &line, const QHash<int, QPair<QString, QString>> &names, int &index, Gpu &gpu)
{
    const QStringList parts = line.split(QLatin1Char(','));

    if (parts.size() < 9)
        return false;

    QList<double> f;

    for (const QString &part : parts)
    {
        bool ok = false;
        const double value = part.trimmed().toDouble(&ok);

        f.append(ok ? value : nan());
    }

    if (std::isnan(f[0]) || f[0] < 0)
        return false;

    index = static_cast<int>(f[0]);

    const QPair<QString, QString> named = names.value(index, {QStringLiteral("NVIDIA GPU"), QString()});

    gpu = Gpu();
    gpu.name = named.first;
    gpu.driver = named.second;
    gpu.util = f[1];
    gpu.temp = f[2];
    gpu.power = f[3];
    gpu.powerLimit = f[4];
    gpu.vramUsed = f[5] / 1024;
    gpu.vramTotal = f[6] / 1024;
    gpu.fan = f[7];
    gpu.clock = f[8];
    gpu.memClock = f.size() > 9 ? f[9] : nan();
    gpu.vendor = QStringLiteral("nvidia");
    gpu.source = QStringLiteral("nvidia-smi");

    return true;
}

QHash<int, QPair<QString, QString>> GpuMonitor::parseNvidiaNames(const QString &text)
{
    QHash<int, QPair<QString, QString>> map;

    for (const QString &line : text.split(QLatin1Char('\n')))
    {
        const qsizetype first = line.indexOf(QLatin1Char(','));
        bool ok = false;
        const int index = first > 0 ? line.left(first).trimmed().toInt(&ok) : 0;

        if (!ok)
            continue;

        const qsizetype last = line.lastIndexOf(QLatin1Char(','));
        const QString name = (last > first ? line.mid(first + 1, last - first - 1) : line.mid(first + 1)).trimmed();

        if (name.isEmpty())
            continue;

        const QString driver = last > first ? line.mid(last + 1).trimmed() : QString();

        map.insert(index, {name, !driver.isEmpty() && driver != QLatin1String("[N/A]") ? driver : QString()});
    }

    return map;
}

QList<GpuMonitor::Gpu> GpuMonitor::readSysfs(const QString &drmRoot)
{
    static const QRegularExpression cardName(QStringLiteral("^card[0-9]+$"));
    QList<Gpu> list;

    for (const QString &card : QDir(drmRoot).entryList(QDir::Dirs | QDir::NoDotAndDotDot, QDir::Name))
    {
        if (!cardName.match(card).hasMatch())
            continue;

        const QString dev = QDir(drmRoot).filePath(card + QStringLiteral("/device"));
        const qint64 vendorId = hex(readText(dev, QStringLiteral("vendor")));
        const bool amd = vendorId == 0x1002 || vendorId == 0x1022;
        const bool intel = vendorId == 0x8086;

        // NVIDIA lo lee nvidia-smi, que da más datos.
        if (!amd && !intel)
            continue;

        const QString hw = firstSubdir(QDir(dev).filePath(QStringLiteral("hwmon")));
        const QHash<QString, double> temps = hwmonTemps(hw);
        const auto temp = [&temps](const QString &label, int index) {
            return temps.contains(label) ? temps[label] : temps.value(QStringLiteral("temp%1").arg(index), nan());
        };
        Gpu gpu;
        const QString product = readText(dev, QStringLiteral("product_name"));

        gpu.name = !product.isEmpty() ? product : (amd ? QStringLiteral("AMD GPU") : QStringLiteral("Intel GPU"));

        if (amd && !gpu.name.contains(QStringLiteral("AMD"), Qt::CaseInsensitive))
            gpu.name = QStringLiteral("AMD ") + gpu.name;

        if (intel && !gpu.name.contains(QStringLiteral("Intel"), Qt::CaseInsensitive))
            gpu.name = QStringLiteral("Intel ") + gpu.name;

        const double vramTotal = number(dev, QStringLiteral("mem_info_vram_total"));
        const double power = !std::isnan(number(hw, QStringLiteral("power1_average"))) ? number(hw, QStringLiteral("power1_average")) : number(hw, QStringLiteral("power1_input"));
        const double cap = number(hw, QStringLiteral("power1_cap"));
        const double fanMax = number(hw, QStringLiteral("fan1_max"));
        const double fanRpm = number(hw, QStringLiteral("fan1_input"));
        const double crit = number(hw, QStringLiteral("temp1_crit"));

        gpu.util = number(dev, QStringLiteral("gpu_busy_percent"));
        gpu.temp = temp(QStringLiteral("edge"), 1);
        gpu.power = std::isnan(power) ? power : round(power / 1e6, 1);
        gpu.powerLimit = !std::isnan(cap) && cap > 0 ? std::round(cap / 1e6) : nan();
        gpu.vramUsed = number(dev, QStringLiteral("mem_info_vram_used")) / GiB;
        gpu.vramTotal = vramTotal / GiB;
        gpu.fan = !std::isnan(fanRpm) && !std::isnan(fanMax) && fanMax > 0 ? std::round(100 * fanRpm / fanMax) : nan();
        gpu.fanRpm = fanRpm;
        gpu.clock = amd ? dpmCurrent(readText(dev, QStringLiteral("pp_dpm_sclk"))) : (!std::isnan(number(QDir(drmRoot).filePath(card), QStringLiteral("gt_cur_freq_mhz"))) ? number(QDir(drmRoot).filePath(card), QStringLiteral("gt_cur_freq_mhz")) : number(dev, QStringLiteral("tile0/gt0/freq0/cur_freq")));
        gpu.memClock = amd ? dpmCurrent(readText(dev, QStringLiteral("pp_dpm_mclk"))) : nan();
        gpu.hotSpot = temps.value(QStringLiteral("junction"), nan());
        gpu.memTemp = temps.value(QStringLiteral("mem"), nan());
        gpu.sharedUsed = number(dev, QStringLiteral("mem_info_gtt_used")) / GiB;
        gpu.sharedTotal = number(dev, QStringLiteral("mem_info_gtt_total")) / GiB;
        gpu.tempMax = !std::isnan(crit) && crit > 0 ? crit / 1000 : nan();
        gpu.vendor = amd ? QStringLiteral("amd") : QStringLiteral("intel");
        gpu.source = QStringLiteral("sysfs");
        // La memoria de una APU es un trozo pequeño de la RAM; Intel es integrada salvo las Arc.
        gpu.integrated = amd ? (!std::isnan(vramTotal) && vramTotal < 4 * GiB && !gpu.name.contains(QStringLiteral("Radeon RX"), Qt::CaseInsensitive)) : !gpu.name.contains(QStringLiteral("Arc"), Qt::CaseInsensitive);
        list.append(gpu);
    }

    return list;
}

void GpuMonitor::update(const QJsonObject &config)
{
    const bool wanted = widgetShown(config);
    const bool allowed = config.value(QStringLiteral("nvidiaSmi")).toBool(true);

    // Sin widget que la lea no se hace nada: ni sysfs ni nvidia-smi.
    if (!wanted)
    {
        stopNvidia();
        nvidia_.clear();
        sysfs_.clear();

        return;
    }

    sysfs_ = readSysfs();

    if (!allowed)
    {
        stopNvidia();
        nvidia_.clear();

        return;
    }

    const qint64 now = QDateTime::currentMSecsSinceEpoch();

    // Una tarjeta suspendida por el núcleo no se despierta preguntándole.
    if (isNvidiaCardAsleep())
    {
        stopNvidia();

        // Se conserva el nombre de la última lectura, sin cifras.
        for (auto it = nvidia_.begin(); it != nvidia_.end(); ++it)
        {
            Gpu asleep;

            asleep.name = it->name;
            asleep.driver = it->driver;
            asleep.vendor = it->vendor;
            asleep.source = it->source;
            asleep.vramTotal = it->vramTotal;
            *it = asleep;
        }

        return;
    }

    if (nvidiaProcess_ == nullptr && now >= retryAt_)
        startNvidia();
    else if (nvidiaProcess_ != nullptr && lastNvidiaAt_ > 0 && now - lastNvidiaAt_ > 10000)
        stopNvidia();
}

bool GpuMonitor::widgetShown(const QJsonObject &config)
{
    static const QSet<QString> gpuMetrics{QStringLiteral("gpu"), QStringLiteral("vram"), QStringLiteral("gputemp"), QStringLiteral("hotspot"), QStringLiteral("gpupower"), QStringLiteral("gpuclock")};

    for (const QJsonValue &page : config.value(QStringLiteral("pages")).toArray())
    {
        if (!page.toObject().value(QStringLiteral("enabled")).toBool(true))
            continue;

        for (const QJsonValue &item : page.toObject().value(QStringLiteral("widgets")).toArray())
        {
            const QJsonObject widget = item.toObject();
            const QString type = widget.value(QStringLiteral("type")).toString();
            const QJsonObject options = widget.value(QStringLiteral("options")).toObject();

            if (type == QLatin1String("gpu"))
                return true;

            if ((type == QLatin1String("stat") || type == QLatin1String("gauge")) && gpuMetrics.contains(options.value(QStringLiteral("metric")).toString()))
                return true;

            if (type == QLatin1String("chart"))
                for (const QJsonValue &metric : options.value(QStringLiteral("metrics")).toArray())
                    if (gpuMetrics.contains(metric.toString()))
                        return true;
        }
    }

    return false;
}

void GpuMonitor::startNvidia()
{
    const QString smi = QStandardPaths::findExecutable(QStringLiteral("nvidia-smi"));

    if (smi.isEmpty())
        return;

    // Los nombres y el controlador no cambian: una sola consulta.
    if (nvidiaNames_.isEmpty())
    {
        QProcess names;

        names.start(smi, {QStringLiteral("--query-gpu=index,name,driver_version"), QStringLiteral("--format=csv,noheader")});

        if (names.waitForFinished(3000))
            nvidiaNames_ = parseNvidiaNames(QString::fromUtf8(names.readAllStandardOutput()));
    }

    nvidiaProcess_ = new QProcess(this);

    connect(nvidiaProcess_, &QProcess::readyReadStandardOutput, this, [this] {
        QProcess *process = nvidiaProcess_;

        while (process != nullptr && process->canReadLine())
        {
            int index = 0;
            Gpu gpu;

            if (parseNvidiaLine(QString::fromUtf8(process->readLine()), nvidiaNames_, index, gpu))
                nvidia_[index] = gpu;

            lastNvidiaAt_ = QDateTime::currentMSecsSinceEpoch();
        }
    });
    connect(nvidiaProcess_, &QProcess::finished, this, [this](int, QProcess::ExitStatus) {
        if (sender() == nvidiaProcess_)
        {
            nvidiaProcess_->deleteLater();
            nvidiaProcess_ = nullptr;
            nvidia_.clear();
            retryAt_ = QDateTime::currentMSecsSinceEpoch() + RetryMs;
        }
    });
    nvidiaProcess_->start(smi, {QStringLiteral("--query-gpu=index,utilization.gpu,temperature.gpu,power.draw,power.limit,memory.used,memory.total,fan.speed,clocks.gr,clocks.mem"), QStringLiteral("--format=csv,noheader,nounits"), QStringLiteral("-lms"), QStringLiteral("1000")});
}

void GpuMonitor::stopNvidia()
{
    if (nvidiaProcess_ == nullptr)
        return;

    QProcess *process = nvidiaProcess_;

    nvidiaProcess_ = nullptr;
    process->disconnect(this);
    process->kill();
    process->waitForFinished(500);
    process->deleteLater();
}

QJsonObject GpuMonitor::toJson(const Gpu &gpu)
{
    const auto value = [](double v, int decimals) { return std::isnan(v) ? QJsonValue(QJsonValue::Null) : QJsonValue(round(v, decimals)); };
    const auto text = [](const QString &v) { return v.isEmpty() ? QJsonValue(QJsonValue::Null) : QJsonValue(v); };
    const double powerPct = !std::isnan(gpu.power) && !std::isnan(gpu.powerLimit) && gpu.powerLimit > 0 ? 100 * gpu.power / gpu.powerLimit : nan();

    return QJsonObject{{"name", gpu.name}, {"util", value(gpu.util, 1)}, {"temp", value(gpu.temp, 1)}, {"power", value(gpu.power, 1)}, {"powerLimit", value(gpu.powerLimit, 1)}, {"vramUsed", value(gpu.vramUsed, 2)}, {"vramTotal", value(gpu.vramTotal, 2)}, {"fan", value(gpu.fan, 0)}, {"clock", value(gpu.clock, 0)}, {"vendor", text(gpu.vendor)}, {"source", text(gpu.source)}, {"integrated", gpu.integrated}, {"hotSpot", value(gpu.hotSpot, 1)}, {"memTemp", value(gpu.memTemp, 1)}, {"memClock", value(gpu.memClock, 0)}, {"sharedUsed", value(gpu.sharedUsed, 2)}, {"sharedTotal", value(gpu.sharedTotal, 2)}, {"powerPct", value(powerPct, 0)}, {"fanRpm", value(gpu.fanRpm, 0)}, {"tempMax", value(gpu.tempMax, 0)}, {"driver", text(gpu.driver)}};
}
