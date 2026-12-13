// Copyright (C) 2026 Michel de Boer
// License: GPLv3
#pragma once
#include <atproto/lib/lexicon/ing_dasl_masl.h>

namespace Skywalker {

class WebTileSizing
{
    Q_GADGET
    Q_PROPERTY(int width READ getWidth FINAL)
    Q_PROPERTY(int height READ getHeight FINAL)
    Q_PROPERTY(int minWidth READ getMinWidth FINAL)
    Q_PROPERTY(int minHeight READ getMinHeight FINAL)
    Q_PROPERTY(int maxWidth READ getMaxWidth FINAL)
    Q_PROPERTY(int maxHeight READ getMaxHeight FINAL)
    Q_PROPERTY(Fit fit READ getFit FINAL)
    QML_VALUE_TYPE(webtilesizing)

public:
    enum Fit
    {
        FIT_NONE = (int)ATProto::IngDaslMasl::SizingFitEnum::NONE,
        FIT_WIDTH = (int)ATProto::IngDaslMasl::SizingFitEnum::WIDTH,
        FIT_HEIGHT = (int)ATProto::IngDaslMasl::SizingFitEnum::HEIGHT,
        FIT_BOTH = (int)ATProto::IngDaslMasl::SizingFitEnum::BOTH,
        FIT_UNKNOWN = (int)ATProto::IngDaslMasl::SizingFitEnum::UNKNOWN
    };
    Q_ENUM(Fit)

    WebTileSizing() = default;
    explicit WebTileSizing(const ATProto::IngDaslMasl::Sizing::SharedPtr& sizing);

    Q_INVOKABLE bool isNull() const { return mSizing == nullptr; }
    int getWidth() const { return (mSizing && mSizing->mWidth) ? *mSizing->mWidth : -1; }
    int getHeight() const { return (mSizing && mSizing->mHeight) ? *mSizing->mHeight : -1; }
    int getMinWidth() const { return (mSizing && mSizing->mMinWidth) ? *mSizing->mMinWidth : -1; }
    int getMinHeight() const { return (mSizing && mSizing->mMinHeight) ? *mSizing->mMinHeight : -1; }
    int getMaxWidth() const { return (mSizing && mSizing->mMaxWidth) ? *mSizing->mMaxWidth : -1; }
    int getMaxHeight() const { return (mSizing && mSizing->mMaxHeight) ? *mSizing->mMaxHeight : -1; }
    Fit getFit() const { return (mSizing && mSizing->mFit) ? (Fit)mSizing->mFit->value() : Fit::FIT_NONE; }

private:
    ATProto::IngDaslMasl::Sizing::SharedPtr mSizing;
};

class WebTileScreenShot
{
    Q_GADGET
    Q_PROPERTY(QString source READ getSource FINAL)
    Q_PROPERTY(QString sizes READ getSizes FINAL)
    Q_PROPERTY(QString label READ getLabel FINAL)
    QML_VALUE_TYPE(webtilescreenshot)

public:
    using List = QList<WebTileScreenShot>;
    static List makeList(const ATProto::IngDaslMasl::ScreenShot::List& list);

    WebTileScreenShot() = default;
    explicit WebTileScreenShot(const ATProto::IngDaslMasl::ScreenShot::SharedPtr& screenshot);

    Q_INVOKABLE bool isNull() const { return mScreenShot == nullptr; }
    QString getSource() const { return mScreenShot ? mScreenShot->mSrc : ""; }
    QString getSizes() const { return (mScreenShot && mScreenShot->mSizes) ? *mScreenShot->mSizes : ""; }
    QString getLabel() const { return (mScreenShot && mScreenShot->mLabel) ? *mScreenShot->mLabel : ""; }

private:
    ATProto::IngDaslMasl::ScreenShot::SharedPtr mScreenShot;
};

class WebTileView
{
    Q_GADGET
    Q_PROPERTY(QString name READ getName FINAL)
    Q_PROPERTY(QString description READ getDescription FINAL)
    Q_PROPERTY(QString backgroundColor READ getBackgroundColor FINAL)
    Q_PROPERTY(WebTileSizing sizing READ getSizing FINAL)
    Q_PROPERTY(WebTileScreenShot::List screenShots READ getScreenShots FINAL)
    QML_VALUE_TYPE(webtileview)

public:
    WebTileView() = default;
    explicit WebTileView(const ATProto::IngDaslMasl::Tile::SharedPtr& tile);

    Q_INVOKABLE bool isNull() const { return mTile == nullptr; }
    QString getName() const { return mTile ? mTile->mName : ""; }
    QString getDescription() const { return (mTile && mTile->mDescription) ? *mTile->mDescription : ""; }
    QString getBackgroundColor() const { return (mTile && mTile->mBackgroundColor) ? *mTile->mBackgroundColor : ""; }
    WebTileSizing getSizing() const { return mTile ? WebTileSizing{mTile->mSizing} : WebTileSizing{}; }
    WebTileScreenShot::List getScreenShots() const { return mTile ? WebTileScreenShot::makeList(mTile->mScreenShots) : WebTileScreenShot::List{}; }

    ATProto::IngDaslMasl::Resource::SharedPtr getResource(const QString& path) const;

private:
    ATProto::IngDaslMasl::Tile::SharedPtr mTile;
};

class WebTileRootView
{
    Q_GADGET
    Q_PROPERTY(QString uri READ getUri FINAL)
    Q_PROPERTY(QString cid READ getCid FINAL)
    Q_PROPERTY(WebTileView tile READ getTile FINAL)
    Q_PROPERTY(QDateTime createdAt READ getCreatedAt FINAL)
    Q_PROPERTY(QString thumb READ getThumb FINAL)
    Q_PROPERTY(QString ownerDid READ getOwnerDid FINAL)
    QML_VALUE_TYPE(webtilerootview)

public:
    WebTileRootView() = default;
    WebTileRootView(const QString& uri, const ATProto::IngDaslMasl::Masl::SharedPtr& root);

    Q_INVOKABLE bool isNull() const { return mRoot == nullptr; }
    QString getUri() const { return mUri; }
    QString getCid() const { return mRoot ? mRoot->mCid : ""; }
    WebTileView getTile() const { return mRoot ? WebTileView{mRoot->mTile} : WebTileView{}; }
    QDateTime getCreatedAt() const { return mRoot ? mRoot->mCreatedAt : QDateTime{}; }
    QString getThumb() const;
    QString getOwnerDid() const;

private:
    QString mUri;
    ATProto::IngDaslMasl::Masl::SharedPtr mRoot;
};

namespace WebTileSizingForeign
{
    Q_NAMESPACE
    QML_FOREIGN_NAMESPACE(WebTileSizing)
    QML_NAMED_ELEMENT(WebTileSizing)
}

}
