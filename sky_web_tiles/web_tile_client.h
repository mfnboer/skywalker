// Copyright (C) 2026 Michel de Boer
// License: GPLv3
#pragma once
#include <sky_tools/web_service_base.h>
#include <atproto/lib/lexicon/ing_dasl_masl.h>
#include <QJsonObject>

namespace Skywalker {

class WebTileClient : public WebServiceBase
{
public:
    struct TileAuthor
    {
        QString mDid;
        QString mHandle;
        std::optional<QString> mDisplayName;
        std::optional<QString> mAvatar;

        using SharedPtr = std::shared_ptr<TileAuthor>;
        static SharedPtr fromJson(const QJsonObject& json);
    };

    struct TileDetails
    {
        QString mUri;

        // NOTE: tile will not have a resource map
        ATProto::IngDaslMasl::Masl::SharedPtr mMasl;

        TileAuthor::SharedPtr mAuthor; // optional
        std::optional<QString> mIconUrl;
        std::optional<QString> mScreenShotUrl;

        using SharedPtr = std::shared_ptr<TileDetails>;
        using List = std::vector<SharedPtr>;
        static SharedPtr fromJson(const QJsonObject& json);
    };

    struct TilesOutput
    {
        int mPage = 1;
        int mPages = 1;
        TileDetails::List mTiles;

        using SharedPtr = std::shared_ptr<TilesOutput>;
        static SharedPtr fromJson(const QJsonObject& json);
    };

    using TilesCb = std::function<void(TilesOutput::SharedPtr)>;
    using ErrorCb = std::function<void(const QString& error, const QString& message)>;

    explicit WebTileClient(QNetworkAccessManager* network);

    void getTiles(const std::optional<QString>& category, std::optional<int> page,
                  const TilesCb& successCb, const ErrorCb& errorCb);
    void searchTiles(const QString& q, std::optional<int> page,
                     const TilesCb& successCb, const ErrorCb& errorCb);

private:
    void sendTileRequest(const QString& endpoint, const Params& params,
                         const TilesCb& successCb, const ErrorCb& errorCb);
};

}