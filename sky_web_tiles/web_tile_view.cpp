// Copyright (C) 2026 Michel de Boer
// License: GPLv3
#include "web_tile_view.h"
#include <atproto/lib/at_uri.h>
#include <atproto/lib/client.h>

namespace Skywalker {

WebTileSizing::WebTileSizing(const ATProto::IngDaslMasl::Sizing::SharedPtr& sizing) :
    mSizing(sizing)
{
}

WebTileScreenShot::WebTileScreenShot(const ATProto::IngDaslMasl::ScreenShot::SharedPtr& screenshot) :
    mScreenShot(screenshot)
{
}

WebTileScreenShot::List WebTileScreenShot::makeList(const ATProto::IngDaslMasl::ScreenShot::List& list)
{
    WebTileScreenShot::List result;
    result.reserve(list.size());

    for (const auto& screenShot : list)
        result.push_back(WebTileScreenShot{screenShot});

    return result;
}

WebTileView::WebTileView(const ATProto::IngDaslMasl::Tile::SharedPtr& tile) :
    mTile(tile)
{
}

ATProto::IngDaslMasl::Resource::SharedPtr WebTileView::getResource(const QString& path) const
{
    if (!mTile)
        return nullptr;

    if (!mTile->mResources.contains(path))
        return nullptr;

    return mTile->mResources.at(path);
}

WebTileRootView::WebTileRootView(const QString& uri, const ATProto::IngDaslMasl::Masl::SharedPtr& root) :
    mUri(uri),
    mRoot(root)
{
}

QString WebTileRootView::getThumb() const
{
    if (isNull())
        return {};

    const ATProto::ATUri atUri(mUri);

    if (!atUri.isValid())
        return {};

    const WebTileView tile = getTile();
    const WebTileScreenShot::List screenShots = tile.getScreenShots();

    if (screenShots.empty())
        return {};

    const auto& screenShot = screenShots.front();
    const QString path = screenShot.getSource();
    auto resource = tile.getResource(path);

    if (!resource || !resource->mContentType.startsWith("image/"))
    {
        qWarning() << "Could not get resource for:" << path;
        return {};
    }

    const QString cid = resource->mSrc->mRefLink;
    const auto thumb = QString("%1/img/feed_thumbnail/plain/%2/%3@webp")
                           .arg(ATProto::Client::CDN_HOST, atUri.getAuthority(), cid);
    qDebug() << "Thumb:" << thumb;

    return thumb;
}

QString WebTileRootView::getOwnerDid() const
{
    if (isNull())
        return {};

    ATProto::ATUri atUri(mUri);

    if (!atUri.isValid())
        return {};

    return atUri.getAuthority();
}

}
