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

        if (!okB || n <= 0)
            return r;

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
    QObject(parent)
{
    mServer.route(".*",
        [this, presence=getPresence()](QHttpServerRequest request){
            auto promise = std::make_shared<ResponsePromise>();
            auto future = promise->future();
            promise->start();

            QTimer::singleShot(0, this, [this, presence, request, promise]{
                if (presence)
                    handle(std::move(request), promise);
                else
                    promise->finish();
            });

            return future;
        });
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

void WebTileServer::addTile(const QString& tileUri)
{
    qDebug() << "Add tile:" << tileUri;
    webTileUtils()->getTileRecord(tileUri,
        [this, presence=getPresence(), tileUri](const ATProto::ATUri& tileAtUri, ATProto::IngDaslMasl::Masl::SharedPtr tileRecord){
            if (!presence)
                return;

            QByteArray rnd(16, 0);
            QRandomGenerator::system()->fillRange(reinterpret_cast<quint32*>(rnd.data()), 4);
            const QString id = QString::fromLatin1(rnd.toHex());

            mWebTiles.insert({id, WebTile{tileRecord->mTile, tileAtUri.toString()}});
            qDebug() << "Added tile:" << tileUri << "name:" << tileRecord->mTile->mName << "id:" << id;
            emit addTileOk(tileUri, id);
        },
        [this, presence=getPresence(), tileUri](const QString& error, const QString& msg){
            if (!presence)
                return;

            qWarning() << "Failed to get tile:" << tileUri << "error:" << error << "-" << msg;
            emit addTileFailed(tileUri, msg);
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

QHttpHeaders WebTileServer::tileHeaders(const QString& id) const
{
    QHttpHeaders h;
    h.append("connection-allow-list", "(response-origin)");
    h.append("content-security-policy", tileCsp(id));
    h.append("referrer-policy", "no-referrer");
    h.append("x-content-type-options", "nosniff");
    h.append("x-dns-prefetch-control", "off");
    h.append("cross-origin-opener-policy", "same-origin");
    h.append("origin-agent-cluster", "?1");
    h.append("permissions-policy", "interest-cohort=(), browsing-topics=()");
    h.append("cache-control", "no-store");

    return h;
}

QByteArray WebTileServer::tileCsp(const QString& id) const
{
    // The spec's policy, plus frame-ancestors so only our framing page can embed the tile.
    QByteArray csp =
        "default-src 'self' blob: data:; "
        "script-src 'self' blob: data: 'unsafe-inline' 'unsafe-eval' 'wasm-unsafe-eval'; "
        "style-src 'self' blob: data: 'unsafe-inline'; "
        "connect-src 'self' blob: data:; "
        "frame-src 'self' blob: data:; "
        "form-action 'self'; "
        "manifest-src 'none'; "
        "object-src 'none'; "
        "base-uri 'self'; "
        "sandbox allow-downloads allow-forms allow-modals allow-same-origin allow-scripts";

    if (!id.isEmpty())
        csp.append("; frame-ancestors " + hostOrigin(id));

    return csp;
}

void WebTileServer::handle(QHttpServerRequest request, std::shared_ptr<ResponsePromise> promise)
{
    qDebug() << request;
    if (request.method() != QHttpServerRequest::Method::Get)
    {
        QHttpServerResponse response(Status::MethodNotAllowed);
        response.setHeaders(tileHeaders({}));
        promise->addResult(std::move(response));
        promise->finish();
        return;
    }

    // "host-<id>.localhost:port" or "tile-<id>.localhost:port"
    const QString host = QString::fromLatin1(request.headers().value(Header::Host)).section(':', 0, 0).toLower();
    const QString label = host.section('.', 0, 0);
    const QString id = label.section('-', 1);

    if (!host.endsWith(".localhost") || !mWebTiles.contains(id))
    {
        QHttpServerResponse response(Status::NotFound);
        response.setHeaders(tileHeaders({}));
        promise->addResult(std::move(response));
        promise->finish();
        return;
    }

    if (label.startsWith("host-"))
    {
        if (serveHostPage(id, std::move(request), promise))
            return;
    }
    else if (label.startsWith("tile-"))
    {
        serveTileResource(id, std::move(request), promise);
        return;
    }

    QHttpServerResponse response(Status::NotFound);
    response.setHeaders(tileHeaders({}));
    promise->addResult(std::move(response));
    promise->finish();
}

bool WebTileServer::serveHostPage(const QString& id, QHttpServerRequest request,
                                  std::shared_ptr<ResponsePromise> promise)
{
    QByteArray html;
    QString contentType;
    const QByteArray origin = tileOrigin(id);
    const QString path = request.url().path();

    if (path.startsWith("/.well-known/skywalker/"))
    {
        html = getSkywalkerScript(id, path);

        if (html.isEmpty())
            return false;

        contentType = "text/javascript; charset=utf-8";
    }

    if (html.isEmpty())
    {
        html = QString(R"(
            <!doctype html>
            <html>
            <head>
                <meta name=viewport content='width=device-width,initial-scale=1'>
                <style>html,body,iframe{margin:0;border:0;width:100%;height:100%}</style>
            </head>
            <body>
                <iframe src='%1' sandbox='allow-downloads allow-forms allow-modals allow-same-origin allow-scripts'>
                </iframe>
                <script src="/.well-known/skywalker/message-listener.js"></script>
            </body>
            </html>
        )").arg(origin).toLatin1();

        contentType = "text/html; charset=utf-8";
    }

    QHttpHeaders h;
    h.append("content-type", contentType);
    h.append("content-security-policy", "default-src 'none'; script-src 'self'; style-src 'unsafe-inline'; frame-src " + origin);
    h.append("referrer-policy", "no-referrer");
    h.append("cache-control", "no-store");
    QHttpServerResponse response(html);
    response.setHeaders(h);
    promise->addResult(std::move(response));
    promise->finish();
    return true;
}

static QByteArray insertScript(const QByteArray& source)
{
    const QByteArray scriptTag = R"(<script src="/.well-known/skywalker/link-catcher.js"></script>)";
    QByteArray result = source;
    int idx = result.lastIndexOf("</body>");

    if (idx == -1)
        idx = result.lastIndexOf("</BODY>");

    if (idx != -1)
        result.insert(idx, scriptTag);
    else
        result.append(scriptTag);

    return result;
}

void WebTileServer::serveTileResource(const QString& id, QHttpServerRequest request,
                                      std::shared_ptr<ResponsePromise> promise)
{
    const QString path = request.url().path();

    // TODO: verify hashs
    getTileSource(id, path,
        [this, presence=getPresence(), id, request, promise](QByteArray source, QString contentType){
            if (!presence || promise->isCanceled())
            {
                promise->finish();
                return;
            }

            const qint64 size = source.size();
            qDebug() << "Got tile:" << id << "sourceSize:" << size << "contentType:" << contentType;

            QHttpHeaders h = tileHeaders(id);
            h.append("content-type", contentType);
            h.append("accept-ranges", "bytes");

            const ByteRange range = parseRange(request.headers().value(Header::Range), size);

            if (range.present && !range.valid)
            {
                h.append("content-range", "bytes */" + QByteArray::number(size));
                QHttpServerResponse response(Status::RequestRangeNotSatisfiable);
                response.setHeaders(h);
                promise->addResult(std::move(response));
            }
            else if (range.valid)
            {
                h.append("content-range", "bytes " + QByteArray::number(range.start) + "-" +
                         QByteArray::number(range.end) + "/" + QByteArray::number(size));
                QHttpServerResponse response(source.mid(range.start, range.end - range.start + 1), Status::PartialContent);
                response.setHeaders(h);
                promise->addResult(std::move(response));
            }
            else
            {
                const QByteArray body = contentType.startsWith("text/html") ? insertScript(source) : source;
                QHttpServerResponse response(body);
                response.setHeaders(h);
                promise->addResult(std::move(response));
            }

            promise->finish();
        },
        [this, presence=getPresence(), id, path, promise](const QString& error, const QString& msg){
            if (!presence || promise->isCanceled())
            {
                promise->finish();
                return;
            }

            qWarning() << "Failed to serve tile:" << id << "path:" << path << "error:" << error << "-" << msg;
            QHttpHeaders h = tileHeaders(id);
            QHttpServerResponse response(Status::NotFound);
            response.setHeaders(h);
            promise->addResult(std::move(response));
            promise->finish();
        });
}

QByteArray WebTileServer::getSkywalkerScript(const QString& tileId, const QString& path) const
{
    QByteArray script;

    if (path == "/.well-known/skywalker/link-catcher.js")
    {
        script = QString(R"(
            document.addEventListener('click', function(event) {
                const anchor = event.target.closest('a');
                if (!anchor || !anchor.href) return;
                const url = new URL(anchor.href, window.location.href);
                if (anchor.target === '_blank' || url.origin !== window.location.origin) {
                    event.preventDefault();
                    window.parent.postMessage({
                        tilesHost: 1,
                        event: 'link',
                        url: url.href
                    }, '%1');
                }
            }, true);
        )").arg(hostOrigin(tileId)).toLatin1();
    }
    else if (path == "/.well-known/skywalker/message-listener.js")
    {
        script = R"(
            window.addEventListener('message', function(event) {
                if (event.data && event.data.tilesHost === 1) {
                    const envelope = {
                        ts: Date.now(),
                        payload: event.data
                    };
                    document.title='QMLBRIDGE:' + JSON.stringify(envelope);
                }
            });
        )";
    }

    return script;
}

void WebTileServer::getTileSource(const QString& tileId, const QString& path,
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
        const auto script = getSkywalkerScript(tileId, path);

        if (!script.isEmpty())
        {
            qDebug() << "Got script for:" << path;

            if (successCb)
                successCb(script, "text/javascript; charset=utf-8");

            return;
        }

        if (errorCb)
            errorCb(ATProto::ATProtoErrorMsg::NOT_FOUND, QString("Path not found: %1").arg(path));

        return;
    }

    qDebug() << "Resource:" << resource->mSrc->mRefLink << "contentType:" << resource->mContentType << "size:" << resource->mSrc->mSize;
    ATProto::ATUri tileAtUri{webTile->mTileUri};

    mBskyClient()->getBlob(tileAtUri.getAuthority(), resource->mSrc->mRefLink,
        [tileId, path, resource, successCb, errorCb](QByteArray blob, QString contentType){
            qDebug() << "Got tile:" << path << "size:" << blob.size() << "contentType:" << contentType;

            // NOTE: the content-type in the resource is the real type.
            // The blob always has content-type "application/octet-stream"
            if (blob.size() != resource->mSrc->mSize)
            {
                qWarning() << "Content size mismatch:" << tileId << path << "expected:" << resource->mSrc->mSize << "got:" << blob.size();

                if (errorCb)
                    errorCb(ATProto::ATProtoErrorMsg::INVALID_REQUEST, QString("Content size mismatch for: %1").arg(path));

                return;
            }

            if (successCb)
                successCb(std::move(blob), resource->mContentType);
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

WebTileUtils* WebTileServer::webTileUtils()
{
    if (!mWebTileUtils)
    {
        mWebTileUtils = std::make_unique<WebTileUtils>(this);
        mWebTileUtils->setUserDid(mUserDid);
        mWebTileUtils->setBskyClient(mBskyClient);
    }

    return mWebTileUtils.get();
}

}