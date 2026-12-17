// Copyright (C) 2026 Michel de Boer
// License: GPLv3
#pragma once
#include <QObject>
#include <QtQml>

namespace Skywalker {

class WebTileEnums : public QObject
{
    Q_OBJECT
    QML_ELEMENT
    QML_SINGLETON

public:
    enum WebTileType
    {
        WEB_TILE_TYPE_INSTALLED,
        WEB_TILE_TYPE_CATEGORY,
        WEB_TILE_TYPE_SEARCH
    };
    Q_ENUM(WebTileType)
};

}