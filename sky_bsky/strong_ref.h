// Copyright (C) 2026 Michel de Boer
// License: GPLv3
#pragma once
#include <atproto/lib/lexicon/com_atproto_repo.h>
#include <QtQmlIntegration>

namespace Skywalker {

class StrongRef
{
    Q_GADGET
    Q_PROPERTY(QString uri READ getUri FINAL)
    Q_PROPERTY(QString cid READ getCid FINAL)
    QML_VALUE_TYPE(strongref)

public:
    using List = QList<StrongRef>;

    static List makeList(const ATProto::ComATProtoRepo::StrongRef::List& refs);
    static ATProto::ComATProtoRepo::StrongRef::List toATProtoList(const List& strongRefs);
    Q_INVOKABLE static StrongRef makeStrongRef(const QString& uri, const QString& cid);

    StrongRef() = default;
    explicit StrongRef(const ATProto::ComATProtoRepo::StrongRef::SharedPtr& ref);
    StrongRef(const QString& uri, const QString& cid);

    Q_INVOKABLE bool isNull() const { return mRef == nullptr && mUri.isEmpty() && mCid.isEmpty(); }
    QString getUri() const;
    QString getCid() const;
    ATProto::ComATProtoRepo::StrongRef::SharedPtr getRef() const;
    Q_INVOKABLE QString getAuthority() const;

private:
    ATProto::ComATProtoRepo::StrongRef::SharedPtr mRef;
    QString mUri;
    QString mCid;
};

}
