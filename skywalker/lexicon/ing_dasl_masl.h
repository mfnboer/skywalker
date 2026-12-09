// Copyright (C) 2026 Michel de Boer
// License: GPLv3
#pragma once
#include <atproto/lib/string_enum.h>
#include <atproto/lib/lexicon/com_atproto_repo.h>
#include <atproto/lib/lexicon/lexicon.h>
#include <QDateTime>
#include <QJsonDocument>
#include <QString>

namespace ATProto::IngDaslMasl {

struct Icon
{
    QString mSrc;
    std::optional<QString> mSizes;
    std::optional<QString> mPurpose;

    using SharedPtr = std::shared_ptr<Icon>;
    using List = std::vector<SharedPtr>;
    static SharedPtr fromJson(const QJsonObject& json);
};

struct ScreenShot
{
    QString mSrc;
    std::optional<QString> mSizes;
    std::optional<QString> mLabel;

    using SharedPtr = std::shared_ptr<ScreenShot>;
    using List = std::vector<SharedPtr>;
    static SharedPtr fromJson(const QJsonObject& json);
};

enum class SizingFitEnum
{
    NONE,
    WIDTH,
    HEIGHT,
    BOTH,
    UNKNOWN
};
using SizingFit = StringEnum<SizingFitEnum, SizingFitEnum::UNKNOWN>;

struct Sizing
{
    std::optional<int> mWidth;
    std::optional<int> mHeight;
    std::optional<int> mMinWidth;
    std::optional<int> mMinHeight;
    std::optional<int> mMaxWidth;
    std::optional<int> mMaxHeight;
    std::optional<SizingFit> mFit;

    using SharedPtr = std::shared_ptr<Sizing>;
    static SharedPtr fromJson(const QJsonObject& json);
};

struct Resource
{
    QString mContentType;
    ATProto::Blob::SharedPtr mSrc;

    using SharedPtr = std::shared_ptr<Resource>;
    using Map = std::unordered_map<QString, SharedPtr>; // path -> resource
    static SharedPtr fromJson(const QJsonObject& json);
};

// ing.dasl.masl#masl
struct Tile {
    QString mName;
    std::optional<QString> mDescription;
    QStringList mCategories; // optional
    std::optional<QString> mBackgroundColor;
    Icon::List mIcons; // optional
    ScreenShot::List mScreenShots; // optional
    Sizing::SharedPtr mSizing; // optional
    Resource::Map mResources;
    std::optional<QString> mShortName;
    std::optional<QString> mThemeColor;
    // NOT IMPLEMENTED prev cid-link, version, roots

    using SharedPtr = std::shared_ptr<Tile>;
    static SharedPtr fromJson(const QJsonObject& json);
};

// ing.dasl.masl
struct Masl
{
    QString mCid;
    Tile::SharedPtr mTile;
    QDateTime mCreatedAt;

    using SharedPtr = std::shared_ptr<Masl>;
    using List = std::vector<SharedPtr>;
    static SharedPtr fromJson(const QJsonObject& json);
    static constexpr char const* TYPE = "ing.dasl.masl";
};

// ing.dasl.install
struct Install
{
    QDateTime mCreatedAt;
    ComATProtoRepo::StrongRef::SharedPtr mSubject;

    using SharedPtr = std::shared_ptr<Install>;
    using List = std::vector<SharedPtr>;
    static SharedPtr fromJson(const QJsonObject& json);
    static constexpr char const* TYPE = "ing.dasl.install";
};

}

namespace ATProto {

    template<>
    std::unordered_map<QString, IngDaslMasl::SizingFitEnum> IngDaslMasl::SizingFit::sStringToEnumMap;

};
