// Copyright (C) 2026 Michel de Boer
// License: GPLv3
#pragma once
#include <atproto/lib/repo_master.h>
#include <sky_tools/bsky_client_holder.h>
#include <sky_tools/presence.h>
#include <QObject>

namespace Skywalker {

class InstalledWebTileCache : public QObject, public Presence
{
    Q_OBJECT

public:
    static InstalledWebTileCache* instance(const QString& did, const BskyClientHolder& bskyClient, const QObject* cacheUser);

    InstalledWebTileCache(const QString& userDid, const BskyClientHolder& bskyClient, QObject* parent = nullptr);

    // Returs true if already loaded
    bool load(int maxPages = 5, const QString& cursor = {});

    bool isLoaded() const { return mIsLoaded; }
    bool isWebTileInstalled(const QString& tileUri) const;
    QString getInstallUri(const QString& tileUri) const;
    void addTile(const QString& tileUri, const QString& installUri);
    void removeTile(const QString& tileUri);

signals:
    void loaded();
    void loadFailed(QString error);
    void tileAdded(QString tileUri, QString installUri);
    void tileRemoved(QString tileUri);

private:
    void addCacheUser(const QObject* cacheUser);
    void removeCacheUser(const QObject* cacheUser);
    void cleanup();
    void startCleanupTimer();
    void stopCleanupTimer();

    ATProto::RepoMaster* repoMaster();

    QString mUserDid;
    BskyClientHolder mBskyClient;
    std::unique_ptr<ATProto::RepoMaster> mRepoMaster;
    std::unordered_map<QString, QString> mInstalledWebTiles; // tileUri -> installUri
    bool mIsLoaded = false;
    bool mIsLoading = false;
    std::unordered_set<const QObject*> mCacheUsers;
    QTimer mCleanupTimer;

    // DID -> cache
    static std::unordered_map<QString, std::unique_ptr<InstalledWebTileCache>> sCaches;
};

}