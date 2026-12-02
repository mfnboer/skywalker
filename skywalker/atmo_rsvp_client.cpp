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
            processReply<ATProto::RsvpAtmo::EventGetRecordOutput>(reply, successCb, errorCb);
        });
}

void AtmoRsvpClient::listRsvpRecords(const std::optional<QString>& actor,
                                     const std::optional<QString>& subjectUri,
                                     const std::optional<QString> status,
                                     std::optional<int> limit,
                                     const std::optional<QString>& cursor,
                                     const ListRsvpRecordsSuccessCb& successCb,
                                     const ErrorCb& errorCb)
{
    qDebug() << "List rsvp records, actor:" << actor << "subject:" << subjectUri;
    Params params;
    addOptionalStringParam(params, "actor", actor);
    addOptionalStringParam(params, "subjectUri", subjectUri);
    addOptionalStringParam(params, "status", status);
    addOptionalIntParam(params, "limit", limit);
    addOptionalStringParam(params, "cursor", cursor);

    sendRequest("rsvp.atmo.rsvp.listRecords", params,
        [this, successCb, errorCb](QNetworkReply* reply){
            processReply<ATProto::RsvpAtmo::RsvpListRecordsOutput>(reply, successCb, errorCb);
        });
}

template<class OutputType>
void AtmoRsvpClient::processReply(QNetworkReply* reply,
                                  const std::function<void(typename OutputType::SharedPtr)>& successCb,
                                  const ErrorCb& errorCb)
{
    qDebug() << "Process reply:" << reply->request().url() << reply->error();
    const auto data = reply->readAll();

    if (reply->error() != QNetworkReply::NoError)
    {
        QString msg(data);
        qWarning() << "Request failed:" << reply->request().url() << "error:" << reply->error() << reply->errorString() << "msg:" << msg;

        if (errorCb)
            errorCb("Error", !msg.isEmpty() ? msg : reply->errorString());

        return;
    }

    const QJsonDocument json(QJsonDocument::fromJson(data));
    typename OutputType::SharedPtr output;

    try {
        output = OutputType::fromJson(json.object());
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