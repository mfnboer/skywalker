// Copyright (C) 2026 Michel de Boer
// License: GPLv3
#pragma once
#include "item_store.h"
#include <sky_tools/presence.h>
#include "web_tile_list_model.h"
#include "wrapped_skywalker.h"
#include <atproto/lib/lexicon/ing_dasl_masl.h>
#include <atproto/lib/repo_master.h>
#include <QtQml>

namespace Skywalker {

class WebTileUtils : public WrappedSkywalker, public Presence
{
    Q_OBJECT
    QML_ELEMENT

public:
    // tileAtUri has a DID as authority
    using TileRecordCb = std::function<void(const ATProto::ATUri& tileAtUri, ATProto::IngDaslMasl::Masl::SharedPtr)>;
    using ErrorCb = std::function<void(const QString& error, const QString& msg)>;

    explicit WebTileUtils(QObject* parent = nullptr);

    void getTileRecord(const QString& tileUri, const TileRecordCb& successCb, const ErrorCb& errorCb);

    Q_INVOKABLE int createWebTileListModel(WebTileListModel::Type type, const QString& atId);
    Q_INVOKABLE WebTileListModel* getWebTileListModel(int id);
    Q_INVOKABLE void removeWebTileListModel(int id);

    Q_INVOKABLE void getWebTileList(int modelId, int limit = 25, int maxPages = 1, int minEntries = 0,  const QString& cursor = {});
    Q_INVOKABLE void getWebTileListNextPage(int modelId, int limit = 25, int maxPages = 1, int minEntries = 0);

private:
    // tileAtUri has a DID, whereas tileUri may have a handle as authority
    void getTileRecordContinue(const QString& tileUri, const ATProto::ATUri& tileAtUri, const TileRecordCb& successCb, const ErrorCb& errorCb);
    void getWebTileListContinue(int modelId, int limit, int maxPages, int minEntries,  const QString& cursor,
                                const std::vector<QString>& tileUris, std::optional<QString> newCursor);
    ATProto::RepoMaster* repoMaster();

    ItemStore<WebTileListModel::Ptr> mWebTileListModels;
    std::unique_ptr<ATProto::RepoMaster> mRepoMaster;
};

}