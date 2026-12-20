// Copyright (C) 2026 Michel de Boer
// License: GPLv3
#pragma once
#include <QObject>
#include <QDateTime>
#include <QtQml>

namespace Skywalker {

class TimeUtils : public QObject
{
    Q_OBJECT
    QML_ELEMENT
    QML_SINGLETON

public:
    Q_INVOKABLE static bool isValidDateTime(const QDateTime& dt);
    Q_INVOKABLE static QString formatInZone(const QDateTime& dt, const QString& ianaId, const QString& format);
    Q_INVOKABLE static bool isLocalTime(const QDateTime& dt, const QString& ianaId);
};

}