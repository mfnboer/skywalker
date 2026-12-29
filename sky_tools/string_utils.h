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
    static void longestCommonSequence(QPromise<LcsIndexType>& promise, const QString& s1, const QString& s2);
};

}