// Copyright (C) 2026 Michel de Boer
// License: GPLv3
#include "web_tile_utils.h"
#include "installed_web_tile_cache.h"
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

    if (type == WebTileListModel::Type::WEB_TILE_TYPE_INSTALLED)
    {
        auto* cache = InstalledWebTileCache::instance(mUserDid, mBskyClient, this);
        connect(cache, &InstalledWebTileCache::tileRemoved, model.get(),
                &WebTileListModel::removeWebTile);

        if (!mTileAddedListenerInstalled)
        {
            connect(cache, &InstalledWebTileCache::tileAdded, this, [this]{ refreshInstalledWebTileModels(); });
            mTileAddedListenerInstalled = true;
        }
    }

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
            {
                tileUris.push_back(record->mEntity->mSubject->mUri);
                auto* cache = InstalledWebTileCache::instance(mUserDid, mBskyClient, this);
                cache->addTile(record->mEntity->mSubject->mUri, record->mUri);
            }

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

// If a user has more than 500 tiles installed then the check for an installed tile
// may fail.
void WebTileUtils::loadInstalledWebTiles(int maxPages, const QString& cursor)
{
    auto* cache = InstalledWebTileCache::instance(mUserDid, mBskyClient, this);
    connect(cache, &InstalledWebTileCache::loaded, this, [this]{ emit installedWebTilesLoadedChanged(); });

    if (cache->load(maxPages, cursor))
        emit installedWebTilesLoadedChanged();
}

bool WebTileUtils::isWebTileInstalled(const QString& tileUri)
{
    auto* cache = InstalledWebTileCache::instance(mUserDid, mBskyClient, this);
    return cache->isWebTileInstalled(tileUri);
}

void WebTileUtils::installWebTile(const QString& tileUri, const QString& tileCid)
{
    qDebug() << "Install:" << tileUri << tileCid;

    if (mInstalling)
    {
        qDebug() << "Already installing";
        return;
    }

    if (tileCid.isEmpty())
    {
        qDebug() << "Get cid from tile record";
        repoMaster()->getRecordByUri<ATProto::IngDaslMasl::Masl>(tileUri,
            [this, presence=getPresence()](auto record){
                if (!presence)
                    return;

                if (!record->mCid)
                {
                    qWarning() << "No cid found for:" << record->mUri;
                    emit failure("Could not install web tile, cid missing");
                    return;
                }

                installWebTile(record->mUri, *record->mCid);
            },
            [this, presence=getPresence()](const QString& error, const QString& message){
                if (!presence)
                    return;

                setInstalling(false);
                qWarning() << "Failed to install:" << error << " - " << message;
                emit failure(message);
            });

        return;
    }

    auto record = std::make_shared<ATProto::IngDaslMasl::Install>();
    record->mCreatedAt = QDateTime::currentDateTimeUtc();
    record->mSubject = std::make_shared<ATProto::ComATProtoRepo::StrongRef>();
    record->mSubject->mUri = tileUri;
    record->mSubject->mCid = tileCid;

    setInstalling(true);
    repoMaster()->createRecord(mUserDid, *record,
        [this, presence=getPresence(), record](ATProto::ComATProtoRepo::StrongRef::SharedPtr ref){
            if (!presence)
                return;

            setInstalling(false);
            qDebug() << "Installed web tile:" << record->mSubject->mUri << "install:" << ref->mUri;
            auto* cache = InstalledWebTileCache::instance(mUserDid, mBskyClient, this);
            cache->addTile(record->mSubject->mUri, ref->mUri);
            emit webTileInstalled(record->mSubject->mUri);
        },
        [this, presence=getPresence()](const QString& error, const QString& message){
            if (!presence)
                return;

            setInstalling(false);
            qWarning() << "Failed to install:" << error << " - " << message;
            emit failure(message);
        });
}

void WebTileUtils::uninstallWebTile(const QString& tileUri)
{
    qDebug() << "Uninstall web tile:" << tileUri;

    if (mInstalling)
    {
        qDebug() << "Already installing";
        return;
    }


    auto* cache = InstalledWebTileCache::instance(mUserDid, mBskyClient, this);
    const auto& installUri = cache->getInstallUri(tileUri);

    if (installUri.isEmpty())
    {
        qWarning() << "Tile is not installed:" << tileUri;
        return;
    }

    setInstalling(true);
    repoMaster()->deleteRecordByUri(mUserDid, ATProto::IngDaslMasl::Install::TYPE, installUri,
        [this, presence=getPresence(), tileUri]{
            if (!presence)
                return;

            setInstalling(false);
            qDebug() << "Uninstalled tile:" << tileUri;
            auto* cache = InstalledWebTileCache::instance(mUserDid, mBskyClient, this);
            cache->removeTile(tileUri);
            emit webTileUninstalled(tileUri);
        },
        [this, presence=getPresence()](const QString& error, const QString& message){
            if (!presence)
                return;

            setInstalling(false);
            qWarning() << "Failed to uninstall:" << error << " - " << message;
            emit failure(message);
        });
}

void WebTileUtils::refreshInstalledWebTileModels()
{
    qDebug() << "Refresh installed web tile models";

    for (auto& [modelId, model] : mWebTileListModels.items())
    {
        if (model->getType() == WebTileEnums::WEB_TILE_TYPE_INSTALLED)
            getWebTileList(modelId);
    }
}

void WebTileUtils::setInstalling(bool installing)
{
    if (mInstalling != installing)
    {
        mInstalling = installing;
        emit installingChanged();
    }
}

bool WebTileUtils::getInstalledWebTilesLoaded() const
{
    auto* cache = InstalledWebTileCache::instance(mUserDid, mBskyClient, this);
    return cache->isLoaded();
}

}