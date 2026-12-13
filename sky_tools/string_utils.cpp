// Copyright (C) 2026 Michel de Boer
// License: GPLv3
#include "string_utils.h"

namespace Skywalker {

std::optional<QString> StringUtils::makeOptionalString(const QString& str)
{
    std::optional<QString> optionalString;

    if (!str.isEmpty())
        optionalString = str;

    return optionalString;
}

}