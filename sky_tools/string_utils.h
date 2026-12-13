// Copyright (C) 2026 Michel de Boer
// License: GPLv3
#pragma once
#include <QString>

namespace Skywalker {

class StringUtils
{
public:
    static std::optional<QString> makeOptionalString(const QString& str);
};

}