// Copyright (C) 2026 Michel de Boer
// License: GPLv3
#pragma once
#include <QString>

namespace Skywalker {

class AppDefinitions
{
public:
    static constexpr const char* APP_NAME = "Skywalker";
    static constexpr const char* VERSION = APP_VERSION;

    static QString getUserAgentString(const QString& comment = "android");
};

}