// Copyright (C) 2026 Michel de Boer
// License: GPLv3
#include "time_utils.h"
#include <QTimeZone>
#include <QLocale>

namespace Skywalker {

using namespace std::chrono_literals;

bool TimeUtils::isValidDateTime(const QDateTime& dt)
{
    return dt.isValid();
}

QString TimeUtils::formatInZone(const QDateTime& dt, const QString& ianaId, const QString& format)
{
    if (!ianaId.isEmpty())
    {
        QTimeZone tz(ianaId.toUtf8());

        if (tz.isValid())
        {
            QString timeStr = QLocale().toString(dt.toTimeZone(tz), format);
            return QString("%1 %2").arg(timeStr, tz.displayName(QTimeZone::GenericTime, QTimeZone::ShortName));
        }
    }

    QString timeStr =  QLocale().toString(dt.toLocalTime(), format);
    return tr("%1 (your time)").arg(timeStr);
}

bool TimeUtils::isLocalTime(const QDateTime& dt, const QString& ianaId)
{
    if (ianaId.isEmpty())
        return true;

    QTimeZone tz(ianaId.toUtf8());

    if (!tz.isValid())
        return true;

    QTimeZone localZone(QTimeZone::LocalTime);
    return tz.offsetFromUtc(dt) == localZone.offsetFromUtc(dt) &&
           tz.isDaylightTime(dt) == localZone.isDaylightTime(dt);
}

}