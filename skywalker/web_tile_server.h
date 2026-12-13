// Copyright (C) 2026 Michel de Boer
// License: GPLv3
#pragma once
#include <sky_tools/presence.h>
#include "web_tile_utils.h"
#include "wrapped_skywalker.h"
#include <atproto/lib/lexicon/ing_dasl_masl.h>
#include <sky_web_tiles/web_tile_view.h>
#include <QHttpServer>
#include <QObject>
#include <QTcpServer>
#include <QUrl>
#include <QtQml>

namespace Skywalker {

class WebTileServer : public WrappedSkywalker, public Presence
{
    Q_OBJECT
    QML_ELEMENT

public:
    using ErrorCb = std::function<void(const QString& error, const QString& msg)>;

    struct WebTile
    {
        ATProto::IngDaslMasl::Tile::SharedPtr mTile;
        QString mTileUri;
    };

    explicit WebTileServer(QObject* parent = nullptr);

    Q_INVOKABLE bool start();
    Q_INVOKABLE void addTile(const QString& tileUri);
    Q_INVOKABLE void removeTile(const QString& id);
    Q_INVOKABLE WebTileView getWebTileView(const QString& id) const;
    Q_INVOKABLE QUrl hostUrl(const QString& id) const;

signals:
    // clazy:excludeall=fully-qualified-moc-types
    void addTileOk(QString tileUri, QString id);
    void addTileFailed(QString tileUri, QString error);

private:
    using ResponsePromise = QPromise<QHttpServerResponse>;
    using TileSourceCb = std::function<void(QByteArray source, QString contentType)>;

    void getTileSource(const QString& tileId, const QString& path,
                       const TileSourceCb& successCb, const ErrorCb& errorCb);
    const WebTile* getWebTile(const QString& tileId) const;
    ATProto::IngDaslMasl::Resource::SharedPtr getResource(const WebTile& webTile, const QString& path) const;
    void handle(QHttpServerRequest request, std::shared_ptr<ResponsePromise> promise);
    void serveHostPage(const QString& id, std::shared_ptr<ResponsePromise> promise);
    void serveTileResource(const QString& id, QHttpServerRequest request,
                           std::shared_ptr<ResponsePromise> promise);
    QByteArray tileOrigin(const QString& id) const;
    QByteArray hostOrigin(const QString& id) const;
    QHttpHeaders tileHeaders(const QString& id) const;
    QByteArray tileCsp(const QString& id) const;
    WebTileUtils* webTileUtils();

    QHttpServer mServer;
    std::unique_ptr<QTcpServer> mTcp;
    quint16 mPort = 0;
    std::unordered_map<QString, WebTile> mWebTiles;
    std::unique_ptr<WebTileUtils> mWebTileUtils;
};

}