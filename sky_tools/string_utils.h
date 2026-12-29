// Copyright (C) 2026 Michel de Boer
// License: GPLv3
#pragma once
#include <QString>
#include <QPromise>

namespace Skywalker {

class StringUtils
{
public:
    static std::optional<QString> makeOptionalString(const QString& str);

    using LcsIndexType = std::vector<std::pair<int, int>>; // common chars [(s1-idx, s2-idx)]
    static void longestCommonSequence(QPromise<LcsIndexType>& promise, QString s1, QString s2);
    static void eliminateIsolatedCommons(LcsIndexType& lcs, const QString& s1, const QString& s2, int isolatedCutSize = 1);

private:
    static void eliminateIsolatedCommons(LcsIndexType& lcs, const std::pair<QString, QString>& strings, int isolatedCutSize, bool first);
};

}