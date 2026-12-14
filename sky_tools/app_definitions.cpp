// Copyright (C) 2026 Michel de Boer
// License: GPLv3
#include "app_definitions.h"

namespace Skywalker {

QString AppDefinitions::getUserAgentString(const QString& comment)
{
    // NOTE: The "(%3)" part is needed for LinkCardReader
    return QString("%1/%2 (%3)").arg(APP_NAME, VERSION, comment);
}

}