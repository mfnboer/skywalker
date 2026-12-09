// Copyright (C) 2026 Michel de Boer
// License: GPLv3
#include "ing_dasl_masl.h"
#include <atproto/lib/xjson.h>

namespace ATProto {

template<>
std::unordered_map<QString, IngDaslMasl::SizingFitEnum> IngDaslMasl::SizingFit::sStringToEnumMap = {
    { "none", IngDaslMasl::SizingFitEnum::NONE },
    { "width", IngDaslMasl::SizingFitEnum::WIDTH },
    { "height", IngDaslMasl::SizingFitEnum::HEIGHT },
    { "both", IngDaslMasl::SizingFitEnum::BOTH }
};

}

namespace ATProto::IngDaslMasl {

Icon::SharedPtr Icon::fromJson(const QJsonObject& json)
{
    auto icon = std::make_shared<Icon>();
    XJsonObject xjson(json);
    icon->mSrc = xjson.getRequiredString("src");
    icon->mSizes = xjson.getOptionalString("sizes");
    icon->mPurpose = xjson.getOptionalString("purpose");
    return icon;
}

ScreenShot::SharedPtr ScreenShot::fromJson(const QJsonObject& json)
{
    auto screenShot = std::make_shared<ScreenShot>();
    XJsonObject xjson(json);
    screenShot->mSrc = xjson.getRequiredString("src");
    screenShot->mSizes = xjson.getOptionalString("sizes");
    screenShot->mLabel = xjson.getOptionalString("label");
    return screenShot;
}

Sizing::SharedPtr Sizing::fromJson(const QJsonObject& json)
{
    auto sizing = std::make_shared<Sizing>();
    XJsonObject xjson(json);
    sizing->mWidth = xjson.getOptionalInt("width");
    sizing->mHeight = xjson.getOptionalInt("height");
    sizing->mMinWidth = xjson.getOptionalInt("minWidth");
    sizing->mMinHeight = xjson.getOptionalInt("minHeight");
    sizing->mMaxWidth = xjson.getOptionalInt("maxWidth");
    sizing->mMaxHeight = xjson.getOptionalInt("maxHeight");
    sizing->mFit = xjson.getOptionalEnum<SizingFit>("fit");
    return sizing;
}

Resource::SharedPtr Resource::fromJson(const QJsonObject& json)
{
    auto resource = std::make_shared<Resource>();
    XJsonObject xjson(json);
    resource->mContentType = xjson.getRequiredString("content-type");
    resource->mSrc = xjson.getRequiredObject<Blob>("src");
    return resource;
}

Tile::SharedPtr Tile::fromJson(const QJsonObject& json)
{
    auto tile = std::make_shared<Tile>();
    XJsonObject xjson(json);
    tile->mName = xjson.getRequiredString("name");
    tile->mDescription = xjson.getOptionalString("description");
    tile->mCategories = xjson.getOptionalStringList("categories");
    tile->mBackgroundColor = xjson.getOptionalString("background_color");
    tile->mIcons = xjson.getOptionalVector<Icon>("icons");
    tile->mScreenShots = xjson.getOptionalVector<ScreenShot>("screenshots");
    tile->mSizing = xjson.getOptionalObject<Sizing>("sizing");

    const auto resources = xjson.getRequiredJsonObject("resources");

    for (const auto& [path, resourceJson] : resources.asKeyValueRange())
    {
        if (!resourceJson.isObject())
        {
            qWarning() << "PROTO ERROR invalid resource: not an object, path:" << path;
            throw InvalidJsonException("PROTO ERROR invalid resource: " + path.toString());
        }

        auto resource = Resource::fromJson(resourceJson.toObject());
        tile->mResources.insert({path.toString(), resource});
    }

    tile->mShortName = xjson.getOptionalString("short_name");
    tile->mThemeColor = xjson.getOptionalString("theme_color");
    return tile;
}

Masl::SharedPtr Masl::fromJson(const QJsonObject& json)
{
    auto masl = std::make_shared<Masl>();
    XJsonObject xjson(json);
    masl->mCid = xjson.getRequiredString("cid");
    masl->mTile = xjson.getRequiredObject<Tile>("tile");
    masl->mCreatedAt = xjson.getRequiredDateTime("createdAt");
    return masl;
}

Install::SharedPtr Install::fromJson(const QJsonObject& json)
{
    auto install = std::make_shared<Install>();
    XJsonObject xjson(json);
    install->mCreatedAt = xjson.getRequiredDateTime("createdAt");
    install->mSubject = xjson.getRequiredObject<ComATProtoRepo::StrongRef>("subject");
    return install;
}

}