// Copyright (C) 2026 Michel de Boer
// License: GPLv3
#include "atmo_rsvp_client.h"
#include <atproto/lib/xjson.h>

namespace Skywalker {

static constexpr char const* ATMO_RSVP_BASE_URL = "https://atmo.rsvp/xrpc/";

AtmoRsvpClient::AtmoRsvpClient() :
    WebServiceBase(ATMO_RSVP_BASE_URL, nullptr)
{
}

AtmoRsvpClient::AtmoRsvpClient(QNetworkAccessManager* network) :
    WebServiceBase(ATMO_RSVP_BASE_URL, network)
{
    Q_ASSERT(mNetwork);
}

void AtmoRsvpClient::getEventRecord(const QString& uri, std::optional<int> hydrateRsvps,
                                    const EventRecordSuccessCb& successCb, const ErrorCb& errorCb)
{
    qDebug() << "Get event record:" << uri << "hydrateRsvps:" << hydrateRsvps;
    Params params{{"uri", uri}};
    addOptionalIntParam(params, "hydrateRsvps", hydrateRsvps);

    sendRequest("rsvp.atmo.event.getRecord", params,
        [this, successCb, errorCb](QNetworkReply* reply){
            continueGetEventRecord(reply, successCb, errorCb);
        });
}

void AtmoRsvpClient::continueGetEventRecord(QNetworkReply* reply, const EventRecordSuccessCb& successCb, const ErrorCb& errorCb)
{
    qDebug() << "Event record reply:" << reply->request().url() << reply->error();
    const auto data = reply->readAll();

    if (reply->error() != QNetworkReply::NoError)
    {
        QString msg(data);
        qWarning() << "Get event record failed:" << reply->request().url() << "error:" << reply->error() << reply->errorString() << "msg:" << msg;

        if (errorCb)
            errorCb("Error", !msg.isEmpty() ? msg : reply->errorString());

        return;
    }

    const QJsonDocument json(QJsonDocument::fromJson(data));
    ATProto::RsvpAtmo::GetRecordOutput::SharedPtr output;

    try {
        output = ATProto::RsvpAtmo::GetRecordOutput::fromJson(json.object());
    } catch (ATProto::InvalidJsonException& e) {
        qWarning() << e.msg();

        if (errorCb)
            errorCb("InvalidJson", e.msg());

        return;
    }

    if (successCb)
        successCb(output);
}

}