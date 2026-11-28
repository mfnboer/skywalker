// Copyright (C) 2026 Michel de Boer
// License: GPLv3
#pragma once
#include <QJsonDocument>
#include <QString>

namespace ATProto::CommunityLexiconLocation {

// community.lexicon.location.address
struct Address
{
    std::optional<QString> mName;
    std::optional<QString> mStreet;
    std::optional<QString> mPostalCode;
    std::optional<QString> mLocality;
    std::optional<QString> mRegion;
    QString mCountry; // 2-letter code

    using SharedPtr = std::shared_ptr<Address>;
    static SharedPtr fromJson(const QJsonObject& json);
    static constexpr char const* TYPE = "community.lexicon.location.address";
};

// Foursquare
// community.lexicon.location.fsq
struct Fsq
{
    QString mFsqPlaceId;
    std::optional<QString> mLatitude;
    std::optional<QString> mLongitude;
    std::optional<QString> mName;

    using SharedPtr = std::shared_ptr<Fsq>;
    static SharedPtr fromJson(const QJsonObject& json);
    static constexpr char const* TYPE = "community.lexicon.location.fsq";
};

// WGS84 coordinate
// community.lexicon.location.geo
struct Geo
{
    std::optional<QString> mAltitude;
    QString mLatitude;
    QString mLongitude;
    std::optional<QString> mName;

    using SharedPtr = std::shared_ptr<Geo>;
    static SharedPtr fromJson(const QJsonObject& json);
    static constexpr char const* TYPE = "community.lexicon.location.geo";
};

// H3 encoded location
// community.lexicon.location.hthree
struct Hthree
{
    std::optional<QString> mName;
    QString mValue; // H3 encode location

    using SharedPtr = std::shared_ptr<Hthree>;
    static SharedPtr fromJson(const QJsonObject& json);
    static constexpr char const* TYPE = "community.lexicon.location.hthree";
};

}