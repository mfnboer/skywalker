// Copyright (C) 2026 Michel de Boer
// License: GPLv3
#include "web_tile_utils.h"
#include "skywalker.h"
#include "utils.h"

namespace Skywalker {

WebTileUtils::WebTileUtils(QObject* parent) :
    WrappedSkywalker(parent)
{
}

void WebTileUtils::getTileRecord(const QString& tileUri, const TileRecordCb& successCb, const ErrorCb& errorCb)
{
    qDebug() << "Get tile record:" << tileUri;
    ATProto::ATUri tileAtUri{tileUri};

    if (!tileAtUri.isValid())
    {
        qWarning() << "Invalid tile uri:" << tileUri;

        if (errorCb)
            errorCb(ATProto::ATProtoErrorMsg::INVALID_REQUEST, QString("Invalid tile uri: %1").arg(tileUri));

        return;
    }

    if (!tileAtUri.authorityIsHandle())
    {
        getTileRecordContinue(tileUri, tileAtUri, successCb, errorCb);
        return;
    }

    bskyClient()->resolveHandle(tileAtUri.getAuthority(),
        [this, presence=getPresence(), tileUri, tileAtUri, successCb, errorCb](auto output){
            if (!presence)
                return;

            auto newAtUri = tileAtUri;
            newAtUri.setAuthority(output->mDid);
            newAtUri.setAuthorityIsHandle(false);
            getTileRecordContinue(tileUri, newAtUri, successCb, errorCb);
        },
        errorCb);
}

void WebTileUtils::getTileRecordContinue(const QString& tileUri, const ATProto::ATUri& tileAtUri, const TileRecordCb& successCb, const ErrorCb& errorCb)
{
    // NOTE: We do not pass the CID of the tile. This allows for updated tiles.
    repoMaster()->getRecord<ATProto::IngDaslMasl::Masl>(tileAtUri.getAuthority(), tileAtUri.getRkey(), {},
        [tileUri, tileAtUri, successCb](auto record){
            qDebug() << "Got tile record:" << tileUri << "name:" << record->mEntity->mTile->mName;

            if (successCb)
                successCb(tileAtUri, record->mEntity);
        },
        errorCb);
}

int WebTileUtils::createWebTileListModel(WebTileListModel::Type type, const QString& atId)
{
    qDebug() << "Create web tile list model:" << type << "atId:" << atId;
    auto model = std::make_unique<WebTileListModel>(type, atId, mSkywalker->getUserDid(), this);
    const int id = mWebTileListModels.put(std::move(model));
    return id;
}

WebTileListModel* WebTileUtils::getWebTileListModel(int id)
{
    qDebug() << "Get web tile list model:" << id;
    auto* model = mWebTileListModels.get(id);
    return model ? model->get() : nullptr;
}

void WebTileUtils::removeWebTileListModel(int id)
{
    qDebug() << "Remove web tile list model:" << id;
    mWebTileListModels.remove(id);
}

void WebTileUtils::getWebTileList(int modelId, int limit, int maxPages, int minEntries,  const QString& cursor)
{
    qDebug() << "Get web tile list:" << modelId << "cursor:" << cursor;

    auto* model = getWebTileListModel(modelId);
    Q_ASSERT(model);

    if (!model)
    {
        qWarning() << "Model does not exist:" << modelId;
        return;
    }

    if (model->isGetFeedInProgress())
    {
        qDebug() << "Get author starter pack list still in progress";
        return;
    }

    model->setGetFeedInProgress(true);

    repoMaster()->listRecords<ATProto::IngDaslMasl::Install>(model->getAtId(), limit, Utils::makeOptionalString(cursor),
        [this, presence=getPresence(), modelId, limit, maxPages, minEntries, cursor](auto installRecords, std::optional<QString> newCursor){
            if (!presence)
                return;

            std::vector<QString> tileUris;
            tileUris.reserve(installRecords.size());

            for (const auto& record : installRecords)
                tileUris.push_back(record->mEntity->mSubject->mUri);

            getWebTileListContinue(modelId, limit, maxPages, minEntries, cursor,
                                   tileUris, std::move(newCursor));
        },
        [this, presence=getPresence(), modelId](const QString& error, const QString& msg){
            if (!presence)
                return;

            qDebug() << "getWebTileList failed:" << error << " - " << msg;
            auto* model = getWebTileListModel(modelId);

            if (model)
                model->setGetFeedInProgress(false);

            mSkywalker->statusMessage(mSkywalker->getUserDid(), msg, QEnums::STATUS_LEVEL_ERROR);
        });
}

void WebTileUtils::getWebTileListContinue(int modelId, int limit, int maxPages, int minEntries,  const QString& cursor,
                            const std::vector<QString>& tileUris, std::optional<QString> newCursor)
{
    repoMaster()->getRecords<ATProto::IngDaslMasl::Masl>(tileUris,
        [this, presence=getPresence(), modelId, limit, maxPages, minEntries, cursor, newCursor](auto tileRecords){
            if (!presence)
                return;

            auto* model = getWebTileListModel(modelId);

            if (!model)
                return;

            model->setGetFeedInProgress(false);

            if (cursor.isEmpty())
                model->clear();

            const int added = model->addWebTiles(std::move(tileRecords), newCursor.value_or(""));
            const int toAdd = minEntries - added;

            if (toAdd > 0)
                getWebTileListNextPage(modelId, limit, maxPages - 1, toAdd);
        });
}

void WebTileUtils::getWebTileListNextPage(int modelId, int limit, int maxPages, int minEntries)
{
    qDebug() << "Get web tile list next page:" << modelId;

    if (maxPages <= 0)
    {
        qDebug() << "Max pages reached";
        return;
    }

    auto* model = getWebTileListModel(modelId);
    Q_ASSERT(model);

    if (!model)
    {
        qWarning() << "Model does not exist:" << modelId;
        return;
    }

    const auto& cursor = model->getCursor();

    if (cursor.isEmpty())
    {
        qDebug() << "End of feed reached.";
        return;
    }


    getWebTileList(modelId, limit, maxPages, minEntries, cursor);
}

ATProto::RepoMaster* WebTileUtils::repoMaster()
{
    if (!mRepoMaster)
        mRepoMaster = std::make_unique<ATProto::RepoMaster>(*bskyClient());

    return mRepoMaster.get();
}

}