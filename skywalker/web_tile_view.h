// Copyright (C) 2026 Michel de Boer
// License: GPLv3
#pragma once
#include "lexicon/ing_dasl_masl.h"

namespace Skywalker {

class WebTileSizing
{
    Q_GADGET
    Q_PROPERTY(int width READ getWidth FINAL)
    Q_PROPERTY(int height READ getHeight FINAL)
    QML_VALUE_TYPE(webtilesizing)

public:
    WebTileSizing() = default;
    explicit WebTileSizing(const ATProto::IngDaslMasl::Sizing::SharedPtr& sizing);

    Q_INVOKABLE bool isNull() const { return mSizing == nullptr; }
    int getWidth() const { return (mSizing && mSizing->mWidth) ? *mSizing->mWidth : -1; }
    int getHeight() const { return (mSizing && mSizing->mHeight) ? *mSizing->mHeight : -1; }

private:
    ATProto::IngDaslMasl::Sizing::SharedPtr mSizing;
};

class WebTileView
{
    Q_GADGET
    Q_PROPERTY(QString name READ getName FINAL)
    Q_PROPERTY(QString description READ getDescription FINAL)
    Q_PROPERTY(QString backgroundColor READ getBackgroundColor FINAL)
    Q_PROPERTY(WebTileSizing sizing READ getSizing FINAL)
    QML_VALUE_TYPE(webtileview)

public:
    WebTileView() = default;
    explicit WebTileView(const ATProto::IngDaslMasl::Tile::SharedPtr& tile);

    Q_INVOKABLE bool isNull() const { return mTile == nullptr; }
    QString getName() const { return mTile ? mTile->mName : ""; }
    QString getDescription() const { return (mTile && mTile->mDescription) ? *mTile->mDescription : ""; }
    QString getBackgroundColor() const { return (mTile && mTile->mBackgroundColor) ? *mTile->mBackgroundColor : ""; }
    WebTileSizing getSizing() const { return mTile ? WebTileSizing{mTile->mSizing} : WebTileSizing{}; }

private:
    ATProto::IngDaslMasl::Tile::SharedPtr mTile;
};

}