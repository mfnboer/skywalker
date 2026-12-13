// Copyright (C) 2026 Michel de Boer
// License: GPLv3
#pragma once
#include <atproto/lib/client.h>

namespace Skywalker {

class BskyClientHolder
{
    Q_GADGET
    QML_ELEMENT

public:
    BskyClientHolder() = default;
    BskyClientHolder(const std::shared_ptr<ATProto::Client>& client) : mClient{client} {};

    ATProto::Client* operator()() { return mClient.get(); };

private:
    std::shared_ptr<ATProto::Client> mClient;
};

}