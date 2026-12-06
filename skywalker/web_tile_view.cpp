// Copyright (C) 2026 Michel de Boer
// License: GPLv3
#include "web_tile_view.h"

namespace Skywalker {

WebTileSizing::WebTileSizing(const ATProto::IngDaslMasl::Sizing::SharedPtr& sizing) :
    mSizing(sizing)
{
}

WebTileView::WebTileView(const ATProto::IngDaslMasl::Tile::SharedPtr& tile) :
    mTile(tile)
{
}

}