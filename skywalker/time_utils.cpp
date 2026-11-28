// Copyright (C) 2026 Michel de Boer
// License: GPLv3
#include "time_utils.h"
#include <QTimeZone>
#include <QLocale>

namespace Skywalker {

QString TimeUtils::formatInZone(const QDateTime& dt, const QString& ianaId, const QString& format)
{
    if (!ianaId.isEmpty())
    {
        QTimeZone tz(ianaId.toUtf8());

        if (tz.isValid())
        {
            QString timeStr = QLocale().toString(dt.toTimeZone(tz), format);
            return QString("%1 (%2)").arg(timeStr, ianaId);
        }
    }

    QString timeStr =  dt.toLocalTime().toString(format);
    return tr("%1 (your time)").arg(timeStr);
}

}