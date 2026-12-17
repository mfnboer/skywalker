// Copyright (C) 2026 Michel de Boer
// License: GPLv3
#include "web_tile_client.h"
#include <sky_tools/app_definitions.h>
#include <atproto/lib/xjson.h>

namespace Skywalker {

// See https://tangled.org/robin.berjon.com/appmosphe.re
static constexpr char const* WEB_TILE_BASE_URL = "https://appmosphe.re/api/";

WebTileClient::WebTileClient(QNetworkAccessManager* network) :
    WebServiceBase(WEB_TILE_BASE_URL, network)
{
    Q_ASSERT(network);
    setUserAgent(AppDefinitions::getUserAgentString());
}

void WebTileClient::getTiles(const std::optional<QString>& category, std::optional<int> page,
                             const TilesCb& successCb, const ErrorCb& errorCb)
{
    qDebug() << "Get tiles:" << category << "page:" << page;

    Params params;
    addOptionalStringParam(params, "category", category);
    addOptionalIntParam(params, "page", page);
    sendTileRequest("tiles", params, successCb, errorCb);
}

void WebTileClient::searchTiles(const QString& q, std::optional<int> page,
                                const TilesCb& successCb, const ErrorCb& errorCb)
{
    qDebug() << "Search tiles:" << q << "page:" << page;

    Params params{{"q", q}};
    addOptionalIntParam(params, "page", page);
    sendTileRequest("search", params, successCb, errorCb);
}

void WebTileClient::sendTileRequest(const QString& endpoint, const Params& params,
                                    const TilesCb& successCb, const ErrorCb& errorCb)
{
    sendRequest(endpoint, params,
        [successCb, errorCb](QNetworkReply * reply){
            qDebug() << "Request tiles reply:" << reply->request().url() << reply->error();
            const auto data = reply->readAll();

            if (reply->error() != QNetworkReply::NoError)
            {
                QString msg(data);
                qWarning() << "Request tiles failed:" << reply->request().url() << "error:" << reply->error() << reply->errorString() << "msg:" << msg;

                if (errorCb)
                    errorCb("Error", reply->errorString());

                return;
            }

            const QJsonDocument json(QJsonDocument::fromJson(data));
            TilesOutput::SharedPtr output;

            try {
                output = TilesOutput::fromJson(json.object());
            } catch (ATProto::InvalidJsonException& e) {
                qWarning() << e.msg();

                if (errorCb)
                    errorCb("InvalidJson", e.msg());

                return;
            }

            if (successCb)
                successCb(std::move(output));
        });
}

WebTileClient::TileAuthor::SharedPtr WebTileClient::TileAuthor::fromJson(const QJsonObject& json)
{
    ATProto::XJsonObject xjson(json);
    auto author = std::make_shared<TileAuthor>();
    author->mDid = xjson.getRequiredString("did");
    author->mHandle = xjson.getRequiredString("handle");
    author->mDisplayName = xjson.getOptionalString("displayName");
    author->mAvatar = xjson.getOptionalString("avatar");
    return author;
}

WebTileClient::TileDetails::SharedPtr WebTileClient::TileDetails::fromJson(const QJsonObject& json)
{
    ATProto::XJsonObject xjson(json);
    auto tile = std::make_shared<TileDetails>();
    tile->mUri = xjson.getRequiredString("uri");
    tile->mAuthor = xjson.getOptionalObject<TileAuthor>("author");
    tile->mIconUrl = xjson.getOptionalString("icon");

    const auto screenShotsArray = xjson.getOptionalArray("screenshots");

    if (screenShotsArray && !screenShotsArray->empty())
    {
        const auto screenShotJson = screenShotsArray->first();
        ATProto::XJsonObject screenShotXJson(screenShotJson.toObject());
        tile->mScreenShotUrl = screenShotXJson.getOptionalString("url");
    }

    tile->mMasl = std::make_shared<ATProto::IngDaslMasl::Masl>();
    tile->mMasl->mCid = xjson.getRequiredString("recordCid");
    tile->mMasl->mCreatedAt = xjson.getRequiredDateTime("createdAt");

    tile->mMasl->mTile = std::make_shared<ATProto::IngDaslMasl::Tile>();
    tile->mMasl->mTile->mName = xjson.getRequiredString("name");
    tile->mMasl->mTile->mDescription = xjson.getOptionalString("description");
    tile->mMasl->mTile->mCategories = xjson.getOptionalStringList("categories");
    tile->mMasl->mTile->mBackgroundColor = xjson.getOptionalString("backgroundColor");
    tile->mMasl->mTile->mThemeColor = xjson.getOptionalString("themeColor");
    return tile;
}

WebTileClient::TilesOutput::SharedPtr WebTileClient::TilesOutput::fromJson(const QJsonObject& json)
{
    ATProto::XJsonObject xjson(json);
    auto output = std::make_shared<TilesOutput>();
    output->mPage = xjson.getOptionalInt("page", 1);
    output->mPages = xjson.getOptionalInt("pages", 1);
    output->mTiles = xjson.getOptionalVector<TileDetails>("tiles");
    return output;
}

}