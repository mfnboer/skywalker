// Copyright (C) 2026 Michel de Boer
// License: GPLv3
#pragma once
#include <sky_tools/web_service_base.h>
#include <atproto/lib/lexicon/rsvp_atmo.h>

namespace Skywalker {

class AtmoRsvpClient : public WebServiceBase
{
public:
    using EventRecordSuccessCb = std::function<void(ATProto::RsvpAtmo::EventGetRecordOutput::SharedPtr)>;
    using ListRsvpRecordsSuccessCb = std::function<void(ATProto::RsvpAtmo::RsvpListRecordsOutput::SharedPtr)>;
    using ErrorCb = std::function<void(const QString& error, const QString& message)>;

    explicit AtmoRsvpClient();
    explicit AtmoRsvpClient(QNetworkAccessManager* network);

    /**
     * @brief getEventRecord
     * @param uri at-uri of event
     * @param hydrateRsvps number of DIDs to populate in going/interested/not-going lists
     * @param successCb
     * @param errorCb
     */
    void getEventRecord(const QString& uri, std::optional<int> hydrateRsvps,
                        const EventRecordSuccessCb& successCb, const ErrorCb& errorCb);

    /**
     * @brief listRsvpRecords
     * @param actor handle or did, get rsvps from this actor
     * @param subjectUri for this event
     * @param limit min=1 max=200 default=50
     * @param cursor
     */
    void listRsvpRecords(const std::optional<QString>& actor,
                         const std::optional<QString>& subjectUri,
                         const std::optional<QString> status,
                         std::optional<int> limit,
                         const std::optional<QString>& cursor,
                         const ListRsvpRecordsSuccessCb& successCb,
                         const ErrorCb& errorCb);

private:
    template<class OutputType>
    void processReply(QNetworkReply* reply,
                      const std::function<void(typename OutputType::SharedPtr)>& successCb,
                      const ErrorCb& errorCb);
};

}
