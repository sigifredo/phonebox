

// own
#include <PhoneBattery.hpp>

// qt
#include <QDateTime>
#include <QJsonObject>
#include <QMutex>
#include <QMutexLocker>
#include <QtGlobal>

namespace
{
    QMutex lock;
    std::optional<PhoneBattery::Report> latest;
} // namespace

std::optional<PhoneBattery::Report> PhoneBattery::last()
{
    QMutexLocker locker(&lock);

    return latest;
}

QJsonValue PhoneBattery::json()
{
    const std::optional<Report> report = last();

    if (!report)
        return QJsonValue(QJsonValue::Null);

    return QJsonObject{{"level", report->level}, {"plugged", report->plugged}, {"temp", report->temp >= 0 ? QJsonValue(report->temp) : QJsonValue(QJsonValue::Null)}, {"at", static_cast<double>(report->at)}, {"source", report->source.isEmpty() ? QJsonValue(QJsonValue::Null) : QJsonValue(report->source)}, {"usb", report->usb.isEmpty() ? QJsonValue(QJsonValue::Null) : QJsonValue(report->usb)}};
}

void PhoneBattery::report(int level, bool plugged, double temp, const QString &source, const QString &usb)
{
    QMutexLocker locker(&lock);

    latest = Report{QDateTime::currentMSecsSinceEpoch(), qBound(0, level, 100), plugged, source.trimmed().toLower(), temp, usb.trimmed().toLower()};
}

void PhoneBattery::reset()
{
    QMutexLocker locker(&lock);

    latest.reset();
}
