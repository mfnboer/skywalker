// Copyright (C) 2026 Michel de Boer
// License: GPLv3
#include "community_location.h"

namespace Skywalker {

LocationAddress::LocationAddress(const ATProto::CommunityLexiconLocation::Address::SharedPtr& address) :
    mAddress(address)
{
}

QString LocationAddress::getAddressLine() const
{
    if (!mAddress)
        return {};

    QStringList addressItems;

    if (mAddress->mStreet)
        addressItems.push_back(*mAddress->mStreet);
    if (mAddress->mLocality)
        addressItems.push_back(*mAddress->mLocality);
    if (mAddress->mRegion)
        addressItems.push_back(*mAddress->mRegion);

    addressItems.push_back(mAddress->mCountry);
    return addressItems.join(", ");
}

LocationFsq::LocationFsq(const ATProto::CommunityLexiconLocation::Fsq::SharedPtr& fsq) :
    mFsq(fsq)
{
}

LocationGeo::LocationGeo(const ATProto::CommunityLexiconLocation::Geo::SharedPtr& geo) :
    mGeo(geo)
{
}

LocationHthree::LocationHthree(const ATProto::CommunityLexiconLocation::Hthree::SharedPtr& hthree) :
    mHthree(hthree)
{
}

}