// Copyright (C) 2026 Michel de Boer
// License: GPLv3
#pragma once
#include "presence.h"
#include "web_tile_view.h"
#include "wrapped_skywalker.h"
#include "lexicon/ing_dasl_masl.h"
#include <atproto/lib/repo_master.h>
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
    // tileAtUri has a DID as authority
    using TileRecordCb = std::function<void(const ATProto::ATUri& tileAtUri, ATProto::IngDaslMasl::Masl::SharedPtr)>;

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

    void getTileRecord(const QString& tileUri, const TileRecordCb& successCb, const ErrorCb& errorCb);

signals:
    // clazy:excludeall=fully-qualified-moc-types
    void addTileOk(QString tileUri, QString id);
    void addTileFailed(QString tileUri, QString error);

private:
    using TileSourceCb = std::function<void(QByteArray source, QString contentType)>;

    // tileAtUri has a DID, whereas tileUri may have a handle as authority
    void getTileRecordContinue(const QString& tileUri, const ATProto::ATUri& tileAtUri, const TileRecordCb& successCb, const ErrorCb& errorCb);

    void getTileSource(const QString& tileId, const QString& path,
                       const TileSourceCb& successCb, const ErrorCb& errorCb);
    const WebTile* getWebTile(const QString& tileId) const;
    ATProto::IngDaslMasl::Resource::SharedPtr getResource(const WebTile& webTile, const QString& path) const;
    void handle(const QHttpServerRequest& request, QHttpServerResponder& responder);
    void serveHostPage(const QString& id, QHttpServerResponder& responder);
    void serveTileResource(const QString& id, const QString& path,
                           const QHttpServerRequest& request, QHttpServerResponder& responder);
    QByteArray tileOrigin(const QString& id) const;
    QByteArray hostOrigin(const QString& id) const;
    QHttpHeaders tileHeaders(const QString& id) const;
    QByteArray tileCsp(const QString& id) const;
    ATProto::RepoMaster* repoMaster();

    QHttpServer mServer;
    std::unique_ptr<QTcpServer> mTcp;
    quint16 mPort = 0;
    std::unordered_map<QString, WebTile> mWebTiles;
    ATProto::IngDaslMasl::Tile::SharedPtr mTile;
    std::unique_ptr<ATProto::RepoMaster> mRepoMaster;
};

}