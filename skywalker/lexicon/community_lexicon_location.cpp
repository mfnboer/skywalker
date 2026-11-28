// Copyright (C) 2026 Michel de Boer
// License: GPLv3
#include "community_lexicon_location.h"
#include <atproto/lib/xjson.h>

namespace ATProto::CommunityLexiconLocation {

Address::SharedPtr Address::fromJson(const QJsonObject& json)
{
    auto address = std::make_shared<Address>();
    XJsonObject xjson(json);
    address->mName = xjson.getOptionalString("name");
    address->mStreet = xjson.getOptionalString("street");
    address->mPostalCode = xjson.getOptionalString("postalCode");
    address->mLocality = xjson.getOptionalString("locality");
    address->mRegion = xjson.getOptionalString("region");
    address->mCountry = xjson.getRequiredString("country");
    return address;
}

Fsq::SharedPtr Fsq::fromJson(const QJsonObject& json)
{
    auto fsq = std::make_shared<Fsq>();
    XJsonObject xjson(json);
    fsq->mFsqPlaceId = xjson.getRequiredString("fsq_place_id");
    fsq->mLatitude = xjson.getOptionalString("latitude");
    fsq->mLongitude = xjson.getOptionalString("longitude");
    fsq->mName = xjson.getOptionalString("name");
    return fsq;
}

Geo::SharedPtr Geo::fromJson(const QJsonObject& json)
{
    auto geo = std::make_shared<Geo>();
    XJsonObject xjson(json);
    geo->mAltitude = xjson.getOptionalString("altitude");
    geo->mLatitude = xjson.getRequiredString("latitude");
    geo->mLongitude = xjson.getRequiredString("longitude");
    geo->mName = xjson.getOptionalString("name");
    return geo;
}

Hthree::SharedPtr Hthree::fromJson(const QJsonObject& json)
{
    auto hthree = std::make_shared<Hthree>();
    XJsonObject xjson(json);
    hthree->mName = xjson.getOptionalString("name");
    hthree->mValue = xjson.getRequiredString("value");
    return hthree;
}

}