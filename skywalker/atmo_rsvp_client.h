// Copyright (C) 2026 Michel de Boer
// License: GPLv3
#pragma once
#include "web_service_base.h"
#include "lexicon/rsvp_atmo.h"

namespace Skywalker {

class AtmoRsvpClient : public WebServiceBase
{
public:
    using EventRecordSuccessCb = std::function<void(ATProto::RsvpAtmo::GetRecordOutput::SharedPtr)>;
    using ErrorCb = std::function<void(const QString& error, const QString& message)>;

    explicit AtmoRsvpClient();
    explicit AtmoRsvpClient(QNetworkAccessManager* network);

    void getEventRecord(const QString& uri, std::optional<int> hydrateRsvps,
                        const EventRecordSuccessCb& successCb, const ErrorCb& errorCb);

private:
    void continueGetEventRecord(QNetworkReply* reply, const EventRecordSuccessCb& successCb, const ErrorCb& errorCb);
};

}
