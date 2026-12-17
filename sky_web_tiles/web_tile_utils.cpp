// Copyright (C) 2026 Michel de Boer
// License: GPLv3
#include "web_tile_utils.h"
#include <sky_tools/network_holder.h>
#include <sky_tools/string_utils.h>

namespace Skywalker {

WebTileUtils::WebTileUtils(QObject* parent) :
    QObject(parent)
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
        getInstalledTileRecordContinue(tileUri, tileAtUri, successCb, errorCb);
        return;
    }

    mBskyClient()->resolveHandle(tileAtUri.getAuthority(),
        [this, presence=getPresence(), tileUri, tileAtUri, successCb, errorCb](auto output){
            if (!presence)
                return;

            auto newAtUri = tileAtUri;
            newAtUri.setAuthority(output->mDid);
            newAtUri.setAuthorityIsHandle(false);
            getInstalledTileRecordContinue(tileUri, newAtUri, successCb, errorCb);
        },
        errorCb);
}

void WebTileUtils::getInstalledTileRecordContinue(const QString& tileUri, const ATProto::ATUri& tileAtUri, const TileRecordCb& successCb, const ErrorCb& errorCb)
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
    auto model = std::make_unique<WebTileListModel>(type, atId, mUserDid, this);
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

void WebTileUtils::getInstalledWebTileList(int modelId, int limit, int maxPages, int minEntries,  const QString& cursor)
{
    qDebug() << "Get installed web tile list:" << modelId << "cursor:" << cursor;

    auto* model = getWebTileListModel(modelId);

    if (!model)
        return;

    model->setGetFeedInProgress(true);

    repoMaster()->listRecords<ATProto::IngDaslMasl::Install>(model->getAtId(), limit, StringUtils::makeOptionalString(cursor),
        [this, presence=getPresence(), modelId, limit, maxPages, minEntries](auto installRecords, std::optional<QString> newCursor){
            if (!presence)
                return;

            std::vector<QString> tileUris;
            tileUris.reserve(installRecords.size());

            for (const auto& record : installRecords)
                tileUris.push_back(record->mEntity->mSubject->mUri);

            getInstalledWebTileListContinue(modelId, limit, maxPages, minEntries,
                                   tileUris, std::move(newCursor));
        },
        [this, presence=getPresence(), modelId](const QString& error, const QString& msg){
            if (!presence)
                return;

            qDebug() << "getWebTileList failed:" << error << " - " << msg;
            auto* model = getWebTileListModel(modelId);

            if (model)
                model->setGetFeedInProgress(false);

            emit failure(msg);
        });
}

void WebTileUtils::getInstalledWebTileListContinue(int modelId, int limit, int maxPages, int minEntries,
                            const std::vector<QString>& tileUris, std::optional<QString> newCursor)
{
    repoMaster()->getRecords<ATProto::IngDaslMasl::Masl>(tileUris,
        [this, presence=getPresence(), modelId, limit, maxPages, minEntries, newCursor](auto tileRecords){
            if (!presence)
                return;

            auto* model = getWebTileListModel(modelId);

            if (!model)
                return;

            model->setGetFeedInProgress(false);

            const int added = model->addWebTiles(std::move(tileRecords), newCursor.value_or(""));
            const int toAdd = minEntries - added;

            if (toAdd > 0)
                getWebTileListNextPage(modelId, limit, maxPages - 1, toAdd);
        });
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
        qDebug() << "Get web tiles list still in progress";
        return;
    }

    const WebTileListModel::Type type = model->getType();
    const auto& atId = model->getAtId();
    qDebug() << "Get web tile list:" << atId << "type:" << type;

    if (cursor.isEmpty())
        model->clear();

    switch (type)
    {
    case WebTileListModel::Type::WEB_TILE_TYPE_INSTALLED:
        getInstalledWebTileList(modelId, limit, maxPages, minEntries, cursor);
        break;
    case WebTileListModel::Type::WEB_TILE_TYPE_CATEGORY:
        getCategoryWebTileList(atId, modelId, cursor);
        break;
    case WebTileListModel::Type::WEB_TILE_TYPE_SEARCH:
        getSearchWebTileList(atId, modelId, cursor);
        break;
    }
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

void WebTileUtils::getCategoryWebTileList(const QString& category, int modelId, const QString& cursor)
{
    qDebug() << "Get category web tile list:" << modelId << "category:" << category << "cursor:" << cursor;

    auto* model = getWebTileListModel(modelId);

    if (!model)
        return;

    model->setGetFeedInProgress(true);
    std::optional<int> page;

    if (!cursor.isEmpty())
        page = cursor.toInt();

    webTileClient()->getTiles(StringUtils::makeOptionalString(category), page,
        [this, presence=getPresence(), modelId](WebTileClient::TilesOutput::SharedPtr output){
            if (presence)
                processTiles(modelId, std::move(output));
        },
        [this, presence=getPresence(), modelId](const QString& error, const QString& message){
            if (presence)
                processError(modelId, error, message);
        });
}

void WebTileUtils::getSearchWebTileList(const QString& q, int modelId, const QString& cursor)
{
    qDebug() << "Get search web tile list:" << modelId << "search:" << q << "cursor:" << cursor;

    auto* model = getWebTileListModel(modelId);

    if (!model)
        return;

    model->setGetFeedInProgress(true);
    std::optional<int> page;

    if (!cursor.isEmpty())
        page = cursor.toInt();

    webTileClient()->searchTiles(q, page,
        [this, presence=getPresence(), modelId](WebTileClient::TilesOutput::SharedPtr output){
            if (presence)
                processTiles(modelId, std::move(output));
        },
        [this, presence=getPresence(), modelId](const QString& error, const QString& message){
            if (presence)
                processError(modelId, error, message);
        });
}

void WebTileUtils::processTiles(int modelId, WebTileClient::TilesOutput::SharedPtr output)
{
    auto* model = getWebTileListModel(modelId);

    if (!model)
        return;

    model->setGetFeedInProgress(false);
    QString nextCursor;

    if (output->mPage < output->mPages)
        nextCursor = QString::number(output->mPage + 1);

    model->addWebTiles(output->mTiles, nextCursor);
}

void WebTileUtils::processError(int modelId, const QString& error, const QString& message)
{
    auto* model = getWebTileListModel(modelId);

    if (!model)
        return;

    model->setGetFeedInProgress(false);

    qWarning() << "Failed to get web tiles:" << error << " - " << message;
    emit failure(message);
}

ATProto::RepoMaster* WebTileUtils::repoMaster()
{
    if (!mRepoMaster)
        mRepoMaster = std::make_unique<ATProto::RepoMaster>(*mBskyClient());

    return mRepoMaster.get();
}

WebTileClient* WebTileUtils::webTileClient()
{
    if (!mWebTileClient)
        mWebTileClient = std::make_unique<WebTileClient>(NetworkHolder::network());

    return mWebTileClient.get();
}

}