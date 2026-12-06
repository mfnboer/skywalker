// Copyright (C) 2026 Michel de Boer
// License: GPLv3
#include "web_tile_server.h"
#include <atproto/lib/at_uri.h>
#include <QHttpHeaders>
#include <QRandomGenerator>

namespace Skywalker {

namespace {

using Header = QHttpHeaders::WellKnownHeader;
using Status = QHttpServerResponder::StatusCode;

struct ByteRange
{
    bool present = false;   // a Range header was sent
    bool valid = false;     // it was a single satisfiable range
    qint64 start = 0;
    qint64 end = 0;         // inclusive
};

// Single "bytes=a-b", "bytes=a-" or "bytes=-n". Anything else: not present (serve whole body).
ByteRange parseRange(QByteArrayView header, qint64 size)
{
    ByteRange r;

    if (header.isEmpty() || !header.startsWith("bytes=") || header.contains(','))
        return r;

    r.present = true;
    const QByteArray spec = header.sliced(6).toByteArray();
    const int dash = spec.indexOf('-');

    if (dash < 0)
        return r;

    const QByteArray a = spec.left(dash).trimmed();
    const QByteArray b = spec.mid(dash + 1).trimmed();
    bool okA = true, okB = true;

    if (a.isEmpty())
    {
        // suffix: last n bytes
        const qint64 n = b.toLongLong(&okB);
        if (!okB || n <= 0) return r;
        r.start = qMax<qint64>(0, size - n);
        r.end = size - 1;
    }
    else
    {
        r.start = a.toLongLong(&okA);
        r.end = b.isEmpty() ? size - 1 : qMin<qint64>(b.toLongLong(&okB), size - 1);

        if (!okA || !okB || r.start > r.end || r.start >= size)
            return r;
    }

    r.valid = true;
    return r;
}

}

WebTileServer::WebTileServer(QObject* parent) :
    WrappedSkywalker(parent)
{
    // No routes: everything lands in the missing handler, where we dispatch on Host + path.
    mServer.setMissingHandler(this,
        [this](const QHttpServerRequest& req, QHttpServerResponder& resp){ handle(req, resp); });
}

bool WebTileServer::start()
{
    qDebug() << "Start server";

    if (mTcp)
    {
        qWarning() << "Server already started";
        return true;
    }

    mTcp = std::make_unique<QTcpServer>(this);

    if (!mTcp->listen(QHostAddress::LocalHost, 0))
    {
        mTcp = nullptr;
        return false;
    }

    mPort = mTcp->serverPort();

    if (!mServer.bind(mTcp.get()))
    {
        mTcp = nullptr;
        return false;
    }

    return true;
}

void WebTileServer::addTile(const StrongRef& tileRef)
{
    qDebug() << "Add:" << tileRef.getUri() << "cid:" << tileRef.getCid();

    ATProto::ATUri tileUri{tileRef.getUri()};

    if (!tileUri.isValid())
    {
        qWarning() << "Invalid tile uri:" << tileRef.getUri();
        emit addTileFailed(tileRef, QString("Invalid tile uri: %1").arg(tileRef.getUri()));
        return;
    }

    // TODO: check cid
    repoMaster()->getRecord<ATProto::IngDaslMasl::Masl>(tileUri.getAuthority(), tileUri.getRkey(), {}/*tileRef.getCid()*/,
        [this, presence=getPresence(), tileRef](auto record){
            if (!presence)
                return;

            QByteArray rnd(16, 0);
            QRandomGenerator::system()->fillRange(reinterpret_cast<quint32*>(rnd.data()), 4);
            const QString id = QString::fromLatin1(rnd.toHex());

            mWebTiles.insert({id, WebTile{record->mEntity->mTile, tileRef}});
            qDebug() << "Added tile:" << tileRef.getUri() << "name:" << record->mEntity->mTile->mName << "id:" << id;
            emit addTileOk(tileRef, id);
        },
        [this, presence=getPresence(), tileRef](const QString& error, const QString& msg){
            if (!presence)
                return;

            qWarning() << "Failed to get tile:" << tileRef.getUri() << "error:" << error << "-" << msg;
            emit addTileFailed(tileRef, msg);
        });
}

void WebTileServer::removeTile(const QString& id)
{
    mWebTiles.erase(id);
}

WebTileView WebTileServer::getWebTileView(const QString& id) const
{
    if (!mWebTiles.contains(id))
        return {};

    const auto& tile = mWebTiles.at(id);
    return WebTileView{tile.mTile};
}

QUrl WebTileServer::hostUrl(const QString& id) const
{
    return QUrl(QString::fromLatin1(hostOrigin(id) + "/"));
}

QByteArray WebTileServer::hostOrigin(const QString& id) const
{
    return "http://host-" + id.toLatin1() + ".localhost:" + QByteArray::number(mPort);
}

QByteArray WebTileServer::tileOrigin(const QString& id) const
{
    return "http://tile-" + id.toLatin1() + ".localhost:" + QByteArray::number(mPort);
}

QByteArray WebTileServer::tileCsp(const QString& id) const
{
    // The spec's policy, plus frame-ancestors so only our framing page can embed the tile.
    return "default-src 'self' blob: data:; "
           "script-src 'self' blob: data: 'unsafe-inline' 'unsafe-eval' 'wasm-unsafe-eval'; "
           "style-src 'self' blob: data: 'unsafe-inline'; "
           "connect-src 'self' blob: data:; frame-src 'self' blob: data:; "
           "form-action 'self'; manifest-src 'none'; object-src 'none'; base-uri 'self'; "
           "sandbox allow-downloads allow-forms allow-modals allow-same-origin allow-scripts; "
           "frame-ancestors " + hostOrigin(id);
}

void WebTileServer::handle(const QHttpServerRequest& request, QHttpServerResponder& responder)
{
    if (request.method() != QHttpServerRequest::Method::Get)
        return responder.write(Status::MethodNotAllowed);

    // "host-<id>.localhost:port" or "tile-<id>.localhost:port"
    const QString host = QString::fromLatin1(request.headers().value(Header::Host)).section(':', 0, 0).toLower();
    const QString label = host.section('.', 0, 0);
    const QString id = label.section('-', 1);

    if (!host.endsWith(".localhost") || !mWebTiles.contains(id))
        return responder.write(Status::NotFound);

    if (label.startsWith("host-"))
        return serveHostPage(id, responder);

    if (label.startsWith("tile-"))
        return serveTileResource(id, request.url().path(), request, responder);

    responder.write(Status::NotFound);
}

void WebTileServer::serveHostPage(const QString& id, QHttpServerResponder& responder)
{
    const QByteArray origin = tileOrigin(id);
    const QByteArray html =
        "<!doctype html><meta name=viewport content='width=device-width,initial-scale=1'>"
        "<style>html,body,iframe{margin:0;border:0;width:100%;height:100%}</style>"
        "<iframe src='" + origin + "/' "
        "sandbox='allow-downloads allow-forms allow-modals allow-same-origin allow-scripts'></iframe>";

    QHttpHeaders h;
    h.append("Content-Type", "text/html; charset=utf-8");
    h.append("Content-Security-Policy", "default-src 'none'; style-src 'unsafe-inline'; frame-src " + origin);
    h.append("Referrer-Policy", "no-referrer");
    h.append("Cache-Control", "no-store");
    responder.write(html, h, Status::Ok);
}

void WebTileServer::serveTileResource(const QString& id, const QString& path,
                                   const QHttpServerRequest& request, QHttpServerResponder& rspdr)
{
    auto* responder = new QHttpServerResponder(std::move(rspdr));

    getTileSource(id, path,
        [this, presence=getPresence(), id, request, responder](QByteArray source, QString contentType){
            if (!presence)
                return;

            const qint64 size = source.size();
            qDebug() << "Got tile:" << id << "sourceSize:" << size << "contentType:" << contentType;

            QHttpHeaders h;
            h.append("Content-Type", contentType);
            h.append("Content-Security-Policy", tileCsp(id));  // a manifest CSP would be a second header
            h.append("Referrer-Policy", "no-referrer");
            h.append("X-Content-Type-Options", "nosniff");
            h.append("X-DNS-Prefetch-Control", "off");
            h.append("Cross-Origin-Opener-Policy", "same-origin");
            h.append("Origin-Agent-Cluster", "?1");
            h.append("Permissions-Policy", "interest-cohort=(), browsing-topics=()");
            h.append("Cache-Control", "no-store");
            h.append("Accept-Ranges", "bytes");

            const ByteRange range = parseRange(request.headers().value(Header::Range), size);

            if (range.present && !range.valid)
            {
                h.append("Content-Range", "bytes */" + QByteArray::number(size));
                responder->write(h, Status::RequestRangeNotSatisfiable);
                delete responder;
                return;
            }

            if (range.valid)
            {
                h.append("Content-Range", "bytes " + QByteArray::number(range.start) + "-" +
                         QByteArray::number(range.end) + "/" + QByteArray::number(size));
                responder->write(source.mid(range.start, range.end - range.start + 1), h,
                                Status::PartialContent);
                delete responder;
                return;
            }

            responder->write(source, h, Status::Ok);
            delete responder;
        },
        [id, path, responder](const QString& error, const QString& msg){
            qWarning() << "Failed to serve tile:" << id << "path:" << path << "error:" << error << "-" << msg;
            responder->write(Status::NotFound);
            delete responder;
        });
}

void WebTileServer::getTileSource(const QString& tileId,const QString& path,
                                  const TileSourceCb& successCb, const ErrorCb& errorCb)
{
    qDebug() << "Get tile source:" << tileId << "path:" << path;

    const auto* webTile = getWebTile(tileId);

    if (!webTile)
    {
        if (errorCb)
            errorCb(ATProto::ATProtoErrorMsg::NOT_FOUND, QString("Tile not found: %1").arg(tileId));

        return;
    }

    const auto resource = getResource(*webTile, path);


    if (!resource)
    {
        if (errorCb)
            errorCb(ATProto::ATProtoErrorMsg::NOT_FOUND, QString("Path not found: %1").arg(path));

        return;
    }

    qDebug() << "Resource:" << resource->mSrc->mRefLink << "contentType:" << resource->mContentType;
    ATProto::ATUri tileUri{webTile->mTileRef.getUri()};

    bskyClient()->getBlob(tileUri.getAuthority(), resource->mSrc->mRefLink,
        [tileId, path, resourceContentType=resource->mContentType, successCb, errorCb](QByteArray blob, QString contentType){
            qDebug() << "Got tile:" << path << "size:" << blob.size() << "contentType:" << contentType;

            if (successCb)
                successCb(std::move(blob), resourceContentType);
        },
        errorCb);
}

const WebTileServer::WebTile* WebTileServer::getWebTile(const QString& tileId) const
{
    if (!mWebTiles.contains(tileId))
    {
        qWarning() << "Tile not found:" << tileId;
        return nullptr;
    }

    return &mWebTiles.at(tileId);
}

ATProto::IngDaslMasl::Resource::SharedPtr WebTileServer::getResource(const WebTile& webTile, const QString& path) const
{
    if (!webTile.mTile->mResources.contains(path))
    {
        qWarning() << "Path not found:" << path;
        return nullptr;
    }

    auto resource = webTile.mTile->mResources.at(path);

    if (!resource)
    {
        qWarning() << "No resource:" << path;
        return nullptr;
    }

    return resource;
}

ATProto::RepoMaster* WebTileServer::repoMaster()
{
    if (!mRepoMaster)
        mRepoMaster = std::make_unique<ATProto::RepoMaster>(*bskyClient());

    return mRepoMaster.get();
}

}