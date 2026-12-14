// Copyright (C) 2026 Michel de Boer
// License: GPLv3
#pragma once
#include "community_enums.h"
#include <atproto/lib/lexicon/community_lexicon_location.h>
#include <QtQmlIntegration>

namespace Skywalker {

class LocationAddress
{
    Q_GADGET
    Q_PROPERTY(CommunityEnums::LocationKind kind READ getKind CONSTANT FINAL)
    Q_PROPERTY(QString name READ getName FINAL)
    Q_PROPERTY(QString street READ getStreet FINAL)
    Q_PROPERTY(QString postalCode READ getPostalCode FINAL)
    Q_PROPERTY(QString locality READ getLocality FINAL)
    Q_PROPERTY(QString region READ getRegion FINAL)
    Q_PROPERTY(QString country READ getCountry FINAL)
    QML_VALUE_TYPE(locationaddress)

public:
    LocationAddress() = default;
    explicit LocationAddress(const ATProto::CommunityLexiconLocation::Address::SharedPtr& address);

    Q_INVOKABLE bool isNull() const { return mAddress == nullptr; }
    CommunityEnums::LocationKind static getKind() { return CommunityEnums::LOCATION_ADDRESS; }
    QString getName() const { return (mAddress && mAddress->mName) ? *mAddress->mName : ""; }
    QString getStreet() const { return (mAddress && mAddress->mStreet) ? *mAddress->mStreet : ""; }
    QString getPostalCode() const { return (mAddress && mAddress->mPostalCode) ? *mAddress->mPostalCode : ""; }
    QString getLocality() const { return (mAddress && mAddress->mLocality) ? *mAddress->mLocality : ""; }
    QString getRegion() const { return (mAddress && mAddress->mRegion) ? *mAddress->mRegion : ""; }
    QString getCountry() const { return mAddress ? mAddress->mCountry : ""; }

    Q_INVOKABLE QString getAddressLine() const;

private:
    ATProto::CommunityLexiconLocation::Address::SharedPtr mAddress;
};

// Foursquare
class LocationFsq
{
    Q_GADGET
    Q_PROPERTY(CommunityEnums::LocationKind kind READ getKind CONSTANT FINAL)
    Q_PROPERTY(QString fsqPlaceId READ getFsqPlaceId FINAL)
    Q_PROPERTY(QString latitude READ getLatitude FINAL)
    Q_PROPERTY(QString longitude READ getLongitude FINAL)
    Q_PROPERTY(QString name READ getName FINAL)
    QML_VALUE_TYPE(locationfsq)

public:
    LocationFsq() = default;
    explicit LocationFsq(const ATProto::CommunityLexiconLocation::Fsq::SharedPtr& fsq);

    Q_INVOKABLE bool isNull() const { return mFsq == nullptr; }
    CommunityEnums::LocationKind static getKind() { return CommunityEnums::LOCATION_FSQ; }
    QString getFsqPlaceId() const { return mFsq ? mFsq->mFsqPlaceId : ""; }
    QString getLatitude() const { return (mFsq && mFsq->mLatitude) ? *mFsq->mLatitude : ""; }
    QString getLongitude() const { return (mFsq && mFsq->mLongitude) ? *mFsq->mLongitude : ""; }
    QString getName() const { return (mFsq && mFsq->mName) ? *mFsq->mName : ""; }

private:
    ATProto::CommunityLexiconLocation::Fsq::SharedPtr mFsq;
};

// WGS84 coordinate
class LocationGeo
{
    Q_GADGET
    Q_PROPERTY(CommunityEnums::LocationKind kind READ getKind CONSTANT FINAL)
    Q_PROPERTY(QString name READ getName FINAL)
    Q_PROPERTY(QString altitude READ getAltitude FINAL)
    Q_PROPERTY(QString latitude READ getLatitude FINAL)
    Q_PROPERTY(QString longitude READ getLongitude FINAL)
    QML_VALUE_TYPE(locationgeo)

public:
    LocationGeo() = default;
    explicit LocationGeo(const ATProto::CommunityLexiconLocation::Geo::SharedPtr& geo);

    Q_INVOKABLE bool isNull() const { return mGeo == nullptr; }
    CommunityEnums::LocationKind static getKind() { return CommunityEnums::LOCATION_GEO; }
    QString getName() const { return (mGeo && mGeo->mName) ? *mGeo->mName : ""; }
    QString getAltitude() const { return (mGeo && mGeo->mAltitude) ? *mGeo->mAltitude : ""; }
    QString getLatitude() const { return mGeo ? mGeo->mLatitude : ""; }
    QString getLongitude() const { return mGeo ? mGeo->mLongitude : ""; }

private:
    ATProto::CommunityLexiconLocation::Geo::SharedPtr mGeo;
};

// H3 encoded location
class LocationHthree
{
    Q_GADGET
    Q_PROPERTY(CommunityEnums::LocationKind kind READ getKind CONSTANT FINAL)
    Q_PROPERTY(QString name READ getName FINAL)
    Q_PROPERTY(QString value READ getValue FINAL)
    QML_VALUE_TYPE(locationhthree)

public:
    LocationHthree() = default;
    explicit LocationHthree(const ATProto::CommunityLexiconLocation::Hthree::SharedPtr& hthree);

    Q_INVOKABLE bool isNull() const { return mHthree == nullptr; }
    CommunityEnums::LocationKind static getKind() { return CommunityEnums::LOCATION_HTHREE; }
    QString getName() const { return (mHthree && mHthree->mName) ? *mHthree->mName : ""; }
    QString getValue() const { return mHthree ? mHthree->mValue : ""; }

private:
    ATProto::CommunityLexiconLocation::Hthree::SharedPtr mHthree;
};

}