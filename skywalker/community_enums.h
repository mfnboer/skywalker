// Copyright (C) 2026 Michel de Boer
// License: GPLv3
#pragma once
#include <QObject>
#include <QtQml>

namespace Skywalker {

class CommunityEnums : public QObject
{
    Q_OBJECT
    QML_ELEMENT
    QML_SINGLETON

public:
    enum LocationKind
    {
        LOCATION_ADDRESS,
        LOCATION_FSQ,
        LOCATION_GEO,
        LOCATION_HTHREE,
        LOCATION_EVENT_URI
    };
    Q_ENUM(LocationKind)
};

}