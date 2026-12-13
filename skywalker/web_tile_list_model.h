// Copyright (C) 2026 Michel de Boer
// License: GPLv3
#pragma once
#include "base_list_model.h"
#include "enums.h"
#include <atproto/lib/repo_master.h>
#include <atproto/lib/lexicon/ing_dasl_masl.h>
#include <sky_web_tiles/web_tile_view.h>

namespace Skywalker {

class WebTileListModel : public BaseListModel<WebTileRootView>
{
    Q_OBJECT

public:
    enum class Role {
        WebTileRoot = Qt::UserRole + 1,
        EndOfList
    };

    using Type = QEnums::WebTileType;
    using Ptr = std::unique_ptr<WebTileListModel>;

    WebTileListModel(Type type, const QString& atId, const QString& userDid, QObject* parent = nullptr);

    QVariant data(const QModelIndex& index, int role = Qt::DisplayRole) const override;
    Q_INVOKABLE void clear() override;

    using TileRecord = ATProto::RepoMaster::Record<ATProto::IngDaslMasl::Masl>;
    int addWebTiles(TileRecord::List tileRecords, const QString& cursor);

    void setCursor(const QString& cursor) override;
    void setEndOfList();

    Type getType() const { return mType; }
    const QString& getAtId() const { return mAtId; }

protected:
    QHash<int, QByteArray> roleNames() const override;

private:
    Type mType;
    QString mAtId;
};

}