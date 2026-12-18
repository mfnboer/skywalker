// Copyright (C) 2026 Michel de Boer
// License: GPLv3
#include "web_tile_list_model.h"

namespace Skywalker {

WebTileListModel::WebTileListModel(Type type, const QString& atId, const QString& userDid, QObject* parent) :
    BaseType(userDid, parent),
    mType(type),
    mAtId(atId)
{
}

QVariant WebTileListModel::data(const QModelIndex& index, int role) const
{
    if (index.row() < 0 || index.row() >= (int)mList.size())
        return {};

    const auto& tileRoot = mList[index.row()];

    switch (Role(role))
    {
    case Role::WebTileRoot:
        return QVariant::fromValue(tileRoot);
    case Role::EndOfList:
        return isEndOfList() && index.row() == (int)mList.size() - 1;
    }

    qWarning() << "Uknown role requested:" << role;
    return {};
}

void WebTileListModel::clear()
{
    qDebug() << "Clear web tiles";
    BaseType::clear();
}

void WebTileListModel::reset(Type type, const QString& atId)
{
    clear();
    mType = type;
    mAtId = atId;
}

int WebTileListModel::addWebTiles(TileRecord::List tileRecords, const QString& cursor)
{
    qDebug() << "Add web tiles:" << tileRecords.size() << "cursor:" << cursor;
    const size_t newRowCount = mList.size() + tileRecords.size();

    beginInsertRows({}, mList.size(), newRowCount - 1);

    for (const auto& record : tileRecords)
        mList.push_back(WebTileManifest{record->mUri, record->mEntity});

    endInsertRows();

    qDebug() << "New web tiles size:" << mList.size();
    setCursor(cursor);
    return tileRecords.size();
}

int WebTileListModel::addWebTiles(WebTileClient::TileDetails::List tileList, const QString& cursor)
{
    qDebug() << "Add web tiles:" << tileList.size() << "cursor:" << cursor;
    const size_t newRowCount = mList.size() + tileList.size();

    beginInsertRows({}, mList.size(), newRowCount - 1);

    for (const auto& tile : tileList)
        mList.push_back(WebTileManifest{tile});

    endInsertRows();

    qDebug() << "New web tiles size:" << mList.size();
    setCursor(cursor);
    return tileList.size();
}

void WebTileListModel::removeWebTile(const QString& tileUri)
{
    qDebug() << "Remove web tile:" << tileUri;

    for (int i = 0; i < (int)mList.size(); ++i)
    {
        const auto& manifest = mList[i];

        if (manifest.getUri() == tileUri)
        {
            qDebug() << "Tile found:" << tileUri << "index:" << i;
            beginRemoveRows({}, i, i);
            mList.erase(mList.begin() + i);
            endRemoveRows();
            return;
        }
    }

    qDebug() << "Tile not found:" << tileUri;
}

void WebTileListModel::setCursor(const QString& cursor)
{
    BaseType::setCursor(cursor);
    setEndOfList();
}

void WebTileListModel::setEndOfList()
{
    if (isEndOfList() && !mList.empty())
    {
        const auto index = createIndex(mList.size() - 1, 0);
        emit dataChanged(index, index, { int(Role::EndOfList) });
    }
}

QHash<int, QByteArray> WebTileListModel::roleNames() const
{
    static const QHash<int, QByteArray> roles{
        { int(Role::WebTileRoot), "webTileManifest" },
        { int(Role::EndOfList), "endOfList" }
    };

    return roles;
}

}