// Copyright (C) 2026 Michel de Boer
// License: GPLv3
#pragma once
#include "web_tile_client.h"
#include "web_tile_enums.h"
#include "web_tile_view.h"
#include <atproto/lib/repo_master.h>
#include <atproto/lib/lexicon/ing_dasl_masl.h>
#include <sky_tools/base_list_model.h>

namespace Skywalker {

class WebTileListModel : public BaseListModel<WebTileManifest>
{
    Q_OBJECT

public:
    enum class Role {
        WebTileRoot = Qt::UserRole + 1,
        EndOfList
    };

    using Type = WebTileEnums::WebTileType;
    using Ptr = std::unique_ptr<WebTileListModel>;

    WebTileListModel(Type type, const QString& atId, const QString& userDid, QObject* parent = nullptr);

    QVariant data(const QModelIndex& index, int role = Qt::DisplayRole) const override;
    Q_INVOKABLE void clear() override;
    Q_INVOKABLE void reset(Type type, const QString& atId);

    using TileRecord = ATProto::RepoMaster::Record<ATProto::IngDaslMasl::Masl>;
    int addWebTiles(TileRecord::List tileRecords, const QString& cursor);
    int addWebTiles(WebTileClient::TileDetails::List tileList, const QString& cursor);
    void removeWebTile(const QString& tileUri);

    void setCursor(const QString& cursor) override;
    void setEndOfList();

    Q_INVOKABLE Type getType() const { return mType; }
    Q_INVOKABLE const QString& getAtId() const { return mAtId; }

protected:
    QHash<int, QByteArray> roleNames() const override;

private:
    Type mType;
    QString mAtId;
};

}