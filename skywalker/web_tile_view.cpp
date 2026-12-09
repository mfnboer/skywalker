// Copyright (C) 2026 Michel de Boer
// License: GPLv3
#include "web_tile_view.h"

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

}