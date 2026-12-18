// Copyright (C) 2026 Michel de Boer
// License: GPLv3
#pragma once
#include "web_tile_client.h"
#include "web_tile_list_model.h"
#include <atproto/lib/lexicon/ing_dasl_masl.h>
#include <atproto/lib/repo_master.h>
#include <sky_tools/bsky_client_holder.h>
#include <sky_tools/item_store.h>
#include <sky_tools/presence.h>
#include <QtQml>

namespace Skywalker {

class WebTileUtils : public QObject, public Presence
{
    Q_OBJECT
    Q_PROPERTY(QString userDid READ getUserDid WRITE setUserDid FINAL)
    Q_PROPERTY(BskyClientHolder bskyClient READ getBskyClient WRITE setBskyClient FINAL)
    Q_PROPERTY(bool installing READ isInstalling NOTIFY installingChanged FINAL)
    Q_PROPERTY(bool installedWebTilesLoaded READ getInstalledWebTilesLoaded NOTIFY installedWebTilesLoadedChanged FINAL)
    QML_ELEMENT

public:
    // tileAtUri has a DID as authority
    using TileRecordCb = std::function<void(const ATProto::ATUri& tileAtUri, ATProto::IngDaslMasl::Masl::SharedPtr)>;
    using ErrorCb = std::function<void(const QString& error, const QString& msg)>;

    explicit WebTileUtils(QObject* parent = nullptr);

    const QString& getUserDid() const { return mUserDid; }
    void setUserDid(const QString& userDid) { mUserDid = userDid; }
    const BskyClientHolder& getBskyClient() const { return mBskyClient; }
    void setBskyClient(const BskyClientHolder& bskyClient) { mBskyClient = bskyClient; }

    void getTileRecord(const QString& tileUri, const TileRecordCb& successCb, const ErrorCb& errorCb);

    Q_INVOKABLE int createWebTileListModel(WebTileListModel::Type type, const QString& atId);
    Q_INVOKABLE WebTileListModel* getWebTileListModel(int id);
    Q_INVOKABLE void removeWebTileListModel(int id);

    Q_INVOKABLE void getWebTileList(int modelId, int limit = 25, int maxPages = 1, int minEntries = 0,  const QString& cursor = {});
    Q_INVOKABLE void getWebTileListNextPage(int modelId, int limit = 25, int maxPages = 1, int minEntries = 0);

    Q_INVOKABLE void loadInstalledWebTiles(int maxPages = 5, const QString& cursor = {});
    Q_INVOKABLE bool isWebTileInstalled(const QString& tileUri);
    Q_INVOKABLE void installWebTile(const QString& tileUri, const QString& tileCid);
    Q_INVOKABLE void uninstallWebTile(const QString& tileUri);

    bool isInstalling() const { return mInstalling; }
    bool getInstalledWebTilesLoaded() const;

signals:
    void failure(QString error);
    void installingChanged();
    void installedWebTilesLoadedChanged();
    void webTileInstalled(QString tileUri);
    void webTileUninstalled(QString tileUri);

private:
    void getInstalledWebTileList(int modelId, int limit, int maxPages, int minEntries,  const QString& cursor);

    // tileAtUri has a DID, whereas tileUri may have a handle as authority
    void getInstalledTileRecordContinue(const QString& tileUri, const ATProto::ATUri& tileAtUri, const TileRecordCb& successCb, const ErrorCb& errorCb);
    void getInstalledWebTileListContinue(int modelId, int limit, int maxPages, int minEntries,
                                const std::vector<QString>& tileUris, std::optional<QString> newCursor);

    void getCategoryWebTileList(const QString& category, int modelId, const QString& cursor);
    void getSearchWebTileList(const QString& q, int modelId, const QString& cursor);

    void processTiles(int modelId, WebTileClient::TilesOutput::SharedPtr output);
    void processError(int modelId, const QString& error, const QString& message);

    void refreshInstalledWebTileModels();
    void setInstalling(bool installing);

    static void addInstalledWebTilesUser(WebTileUtils* user);
    static void removeInstalledWebTilesUser(WebTileUtils* user);

    ATProto::RepoMaster* repoMaster();
    WebTileClient* webTileClient();

    QString mUserDid;
    BskyClientHolder mBskyClient;
    ItemStore<WebTileListModel::Ptr> mWebTileListModels;
    std::unique_ptr<ATProto::RepoMaster> mRepoMaster;
    std::unique_ptr<WebTileClient> mWebTileClient;
    bool mInstalling = false;
    bool mTileAddedListenerInstalled = false;
};

}