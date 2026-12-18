// Copyright (C) 2026 Michel de Boer
// License: GPLv3
#include "installed_web_tile_cache.h"
#include <atproto/lib/lexicon/ing_dasl_masl.h>
#include <sky_tools/string_utils.h>

namespace Skywalker {

using namespace std::chrono_literals;

static constexpr auto CLEANUP_INTERVAL = 120s;

std::unordered_map<QString, std::unique_ptr<InstalledWebTileCache>> InstalledWebTileCache::sCaches;

InstalledWebTileCache* InstalledWebTileCache::instance(const QString& did, const BskyClientHolder& bskyClient, const QObject* cacheUser)
{
    Q_ASSERT(!did.isEmpty());

    if (!sCaches.contains(did))
    {
        auto cache = std::make_unique<InstalledWebTileCache>(did, bskyClient);
        sCaches[did] = std::move(cache);
    }

    auto* cache = sCaches[did].get();
    cache->addCacheUser(cacheUser);
    return cache;
}

InstalledWebTileCache::InstalledWebTileCache(const QString& userDid, const BskyClientHolder& bskyClient, QObject* parent) :
    QObject(parent),
    mUserDid(userDid),
    mBskyClient(bskyClient)
{
    connect(&mCleanupTimer, &QTimer::timeout, this, [this]{ cleanup(); });
}

bool InstalledWebTileCache::load(int maxPages, const QString& cursor)
{
    qDebug() << "Load installed web tiles, maxPages:" << maxPages << "cursor:" << cursor << "did:" << mUserDid;

    if (mIsLoaded)
    {
        qDebug() << "Already loaded:" << mUserDid;
        return true;
    }

    if (maxPages <= 0) {
        qWarning() << "Max pages reached:" << mUserDid;
        return true;
    }

    if (mIsLoading)
    {
        qDebug() << "Loading in progress";
        return false;
    }

    mIsLoading = true;

    if (cursor.isEmpty())
    {
        mInstalledWebTiles.clear();
        mIsLoaded = false;
    }

    repoMaster()->listRecords<ATProto::IngDaslMasl::Install>(mUserDid, 100, StringUtils::makeOptionalString(cursor),
        [this, presence=getPresence(), maxPages](auto installRecords, std::optional<QString> newCursor){
            if (!presence)
                return;

            qDebug() << "Got records:" << installRecords.size() << mUserDid;
            mIsLoading = false;

            for (const auto& record : installRecords)
                addTile(record->mEntity->mSubject->mUri, record->mUri);

            if (newCursor && !newCursor.value().isEmpty())
            {
                if (!load(maxPages - 1, *newCursor))
                    return;
            }

            qDebug() << "Loaded:" << mInstalledWebTiles.size() << mUserDid;
            mIsLoaded = true;
            emit loaded();
        },
        [this, presence=getPresence()](const QString& error, const QString& msg){
            if (!presence)
                return;

            mIsLoading = false;

            if (ATProto::ATProtoErrorMsg::isRecordNotFound(error))
            {
                qDebug() << "No records found:" << mUserDid;
                mIsLoaded = true;
                emit loaded();
                return;
            }

            qWarning() << "Failed to load installed web tiles:" << mUserDid << error << " - " << msg;
            mIsLoaded = false;
            emit loadFailed(msg);
        });

    return false;
}

bool InstalledWebTileCache::isWebTileInstalled(const QString& tileUri) const
{
    return mInstalledWebTiles.contains(tileUri);
}

QString InstalledWebTileCache::getInstallUri(const QString& tileUri) const
{
    const auto it = mInstalledWebTiles.find(tileUri);
    return it != mInstalledWebTiles.end() ? it->second : "";
}

void InstalledWebTileCache::addTile(const QString& tileUri, const QString& installUri)
{
    mInstalledWebTiles[tileUri] = installUri;
    emit tileAdded(tileUri, installUri);
}

void InstalledWebTileCache::removeTile(const QString& tileUri)
{
    mInstalledWebTiles.erase(tileUri);
    emit tileRemoved(tileUri);
}

void InstalledWebTileCache::addCacheUser(const QObject* cacheUser)
{
    if (mCacheUsers.contains(cacheUser))
        return;

    mCacheUsers.insert(cacheUser);
    qDebug() << "Cache users:" << mCacheUsers.size() << "did:" << mUserDid;
    stopCleanupTimer();

    connect(cacheUser, &QObject::destroyed, this, &InstalledWebTileCache::removeCacheUser);
}

void InstalledWebTileCache::removeCacheUser(const QObject* cacheUser)
{
    mCacheUsers.erase(cacheUser);
    qDebug() << "Cache users:" << mCacheUsers.size() << "did:" << mUserDid;

    if (mCacheUsers.empty())
        startCleanupTimer();
}

void InstalledWebTileCache::cleanup()
{
    qDebug() << "Cleanup:" << mUserDid;
    Q_ASSERT(mCacheUsers.empty());

    if (!mCacheUsers.empty())
    {
        qWarning() << "This cache is still in use:" << mUserDid;
        return;
    }

    // NOTE: This will destroy *this
    sCaches.erase(mUserDid);
}

void InstalledWebTileCache::startCleanupTimer()
{
    qDebug() << "Start cleanup timer:" << mUserDid;
    mCleanupTimer.start(CLEANUP_INTERVAL);
}

void InstalledWebTileCache::stopCleanupTimer()
{
    qDebug() << "Stop cleanup timer:" << mUserDid;
    mCleanupTimer.stop();
}

ATProto::RepoMaster* InstalledWebTileCache::repoMaster()
{
    if (!mRepoMaster)
    {
        auto* bskyClient = mBskyClient();
        Q_ASSERT(bskyClient);
        mRepoMaster = std::make_unique<ATProto::RepoMaster>(*bskyClient);
    }

    return mRepoMaster.get();
}

}