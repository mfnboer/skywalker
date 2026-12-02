// Copyright (C) 2026 Michel de Boer
// License: GPLv3
#include "atmo_rsvp_cache.h"

namespace Skywalker {

std::unique_ptr<AtmoRsvpCache> AtmoRsvpCache::sInstance;

AtmoRsvpCache::AtmoRsvpCache(QObject* parent) :
    QObject(parent)
{
    mCleanupTimer.setSingleShot(true);
    mCleanupTimer.setInterval(EXPIRY_INTERVAL);
    connect(&mCleanupTimer, &QTimer::timeout, this, &AtmoRsvpCache::clear);
}

void AtmoRsvpCache::insert(const QString& did, const QString& eventUri, AtmoRsvpRsvp* rsvp)
{
    mCache.insert({did, eventUri}, rsvp);
    mCleanupTimer.start();
    emit rsvpInserted(eventUri);
}

AtmoRsvpRsvp* AtmoRsvpCache::object(const QString& did, const QString& eventUri) const
{
    return mCache.object({did, eventUri});
}

void AtmoRsvpCache::clear()
{
    qDebug() << "Clear rsvp cache";
    mCache.clear();
}

AtmoRsvpCache& AtmoRsvpCache::instance()
{
    if (!sInstance)
        sInstance = std::unique_ptr<AtmoRsvpCache>(new AtmoRsvpCache);

    return *sInstance;
}

}