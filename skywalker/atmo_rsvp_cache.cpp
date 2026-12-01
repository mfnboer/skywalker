// Copyright (C) 2026 Michel de Boer
// License: GPLv3
#include "atmo_rsvp_cache.h"

namespace Skywalker {

std::unique_ptr<AtmoRsvpCache> AtmoRsvpCache::sInstance;

AtmoRsvpCache::AtmoRsvpCache(QObject* parent) :
    QObject(parent)
{
}

void AtmoRsvpCache::insert(const QString& eventUri, AtmoRsvpRsvp* rsvp)
{
    mCache.insert(eventUri, rsvp);
    emit rsvpInserted(eventUri);
}

AtmoRsvpRsvp* AtmoRsvpCache::object(const QString& eventUri) const
{
    return mCache.object(eventUri);
}

AtmoRsvpCache& AtmoRsvpCache::instance()
{
    if (!sInstance)
        sInstance = std::unique_ptr<AtmoRsvpCache>(new AtmoRsvpCache);

    return *sInstance;
}

}