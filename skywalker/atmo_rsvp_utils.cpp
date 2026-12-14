// Copyright (C) 2026 Michel de Boer
// License: GPLv3
#include "atmo_rsvp_utils.h"
#include "skywalker.h"
#include <atproto/lib/at_regex.h>
#include <sky_community/atmo_rsvp_cache.h>
#include <sky_tools/network_holder.h>
#include <sky_tools/string_utils.h>
#include <QRegularExpression>

namespace Skywalker {

static constexpr int RSVP_AUTHORS_PAGE_SIZE = 25;

AtmoRsvpUtils::AtmoRsvpUtils(QObject* parent) :
    WrappedSkywalker(parent)
{
    auto& cache = AtmoRsvpCache::instance();
    connect(&cache, &AtmoRsvpCache::rsvpInserted, this, &AtmoRsvpUtils::updatedRsvpForEventUri);
}

ATProto::ATUri AtmoRsvpUtils::fromAtmoRsvpHttpsUrl(const QString& url)
{
    static const QRegularExpression atmoEventHandleUrlRE(
        QString(R"(^https:\/\/atmo\.rsvp\/p\/(?<handle>%1)\/e\/(?<rkey>%2)$)").arg(
            ATProto::ATRegex::HANDLE.pattern(),
            ATProto::ATRegex::RKEY.pattern()));

    static const QRegularExpression atmoEventDidUrlRE(
        QString(R"(^https:\/\/atmo\.rsvp\/p\/(?<did>%1)\/e\/(?<rkey>%2)$)").arg(
            ATProto::ATRegex::DID.pattern(),
            ATProto::ATRegex::RKEY.pattern()));

    ATProto::ATUri atUri;
    auto match = atmoEventHandleUrlRE.match(url);

    if (match.hasMatch())
    {
        atUri.setAuthority(match.captured("handle"));
        atUri.setAuthorityIsHandle(true);
    }
    else
    {
        match = atmoEventDidUrlRE.match(url);

        if (!match.hasMatch())
            return {};

        atUri.setAuthority(match.captured("did"));
    }

    atUri.setCollection(ATProto::CommunityLexiconCalendar::Event::TYPE);
    atUri.setRKey(match.captured("rkey"));
    return atUri;
}

bool AtmoRsvpUtils::isAtmoRsvpUrl(const QString& url)
{
    const auto atUri = fromAtmoRsvpHttpsUrl(url);
    return atUri.isValid();
}

void AtmoRsvpUtils::getRsvp(const QString& eventUri)
{
    qDebug() << "Get rsvp:" << eventUri;
    const auto* rsvp = AtmoRsvpCache::instance().object(mSkywalker->getUserDid(), eventUri);

    if (rsvp)
    {
        qDebug() << "Cached rsvp:" << rsvp->getUri();
        emit rsvpOk(*rsvp);
        return;
    }

    atmoRsvpClient()->listRsvpRecords(mSkywalker->getUserDid(), eventUri, {}, 1, {},
        [this, presence=getPresence()](ATProto::RsvpAtmo::RsvpListRecordsOutput::SharedPtr output){
            if (!presence)
                return;

            if (output->mRecords.empty())
            {
                qDebug() << "No rsvp";
                emit rsvpOk(AtmoRsvpRsvp{});
                return;
            }

            // If there are multiple rsvp records then the first is the latest.
            AtmoRsvpRsvp rsvp{output->mRecords.front()};
            qDebug() << "Got rspvp:" << rsvp.getUri();
            emit rsvpOk(rsvp);
        },
        [this, presence=getPresence()](const QString& error, const QString& message){
            if (!presence)
                return;

            qWarning() << "Failed to get rsvp:" << error << " - " << message;
            emit rsvpFailed(message);
        });
}

void AtmoRsvpUtils::getRsvpAuthorList(const QString& eventUri, CommunityEnums::RsvpStatus status,
                                      const QString& cursor, int modelId)
{
    qDebug() << "Get rsvp author list:" << eventUri << "status:" << status << "cursor:" << cursor << "modelId:" << modelId;
    ATProto::CommunityLexiconCalendar::RsvpStatus rsvpStatus = (ATProto::CommunityLexiconCalendar::RsvpStatusEnum)status;

    auto* model = mSkywalker->getAuthorListModel(modelId);

    if (model)
        model->setGetFeedInProgress(true);

    atmoRsvpClient()->listRsvpRecords({}, eventUri, rsvpStatus.toString(), RSVP_AUTHORS_PAGE_SIZE, StringUtils::makeOptionalString(cursor),
        [this, presence=getPresence(), modelId](ATProto::RsvpAtmo::RsvpListRecordsOutput::SharedPtr output){
            if (!presence)
                return;

            std::vector<QString> dids;

            for (const auto& record : output->mRecords)
                dids.push_back(record->mDid);

            getProfiles(dids, output->mCursor.value_or(""), modelId);
        },
        [this, presence=getPresence(), modelId](const QString& error, const QString& message){
            if (!presence)
                return;

            qWarning() << "getRsvpProfiles failed:" << error << " - " << message;
            auto* model = mSkywalker->getAuthorListModel(modelId);

            if (model)
                model->setGetFeedInProgress(false);

            mSkywalker->showStatusMessage(message, QEnums::STATUS_LEVEL_ERROR);
        });
}

void AtmoRsvpUtils::createRsvpStatus(const QString& eventUri, const QString& eventCid,
                                     CommunityEnums::RsvpStatus status)
{
    qDebug() << "Create rsvp status:" << eventUri << eventCid << "status:" << status;

    if (mStatusUpateInProgress)
        return;

    // It seems cid is always populated. If not, then we need to fetch the record first
    // to gets its cid.
    if (eventCid.isEmpty())
    {
        qWarning() << "Missing cid";
        emit rsvpStatusFailed("Missing event-cid");
        return;
    }

    auto rsvp = std::make_shared<ATProto::CommunityLexiconCalendar::Rsvp>();
    rsvp->mStatus = ATProto::CommunityLexiconCalendar::RsvpStatusEnum(status);
    rsvp->mSubject = std::make_shared<ATProto::ComATProtoRepo::StrongRef>();
    rsvp->mSubject->mUri = eventUri;
    rsvp->mSubject->mCid = eventCid;

    setStatusIpdateInProgrss(true);
    repoMaster()->createRecord(mSkywalker->getUserDid(), *rsvp,
        [this, presence=getPresence(), rsvp](ATProto::ComATProtoRepo::StrongRef::SharedPtr ref){
            if (!presence)
                return;

            setStatusIpdateInProgrss(false);
            qDebug() << "Created rsvp:" << ref->mUri;
            auto rsvpRecord = createRsvpRecord(ref, rsvp);
            auto* atmoRsvpRsvp = new AtmoRsvpRsvp{std::move(rsvpRecord)};
            emit rsvpStatusOk(*atmoRsvpRsvp);
            AtmoRsvpCache::instance().insert(mSkywalker->getUserDid(), rsvp->mSubject->mUri, atmoRsvpRsvp);
        },
        [this, presence=getPresence()](const QString& error, const QString& message){
            if (!presence)
                return;

            setStatusIpdateInProgrss(false);
            qWarning() << "Failed to create rsvp:" << error << " - " << message;
            emit rsvpStatusFailed(message);
        });
}

void AtmoRsvpUtils::updateRsvpStatus(CommunityEnums::RsvpStatus status, const AtmoRsvpRsvp& currentRsvp)
{
    qDebug() << "Update rsvp status:" << status << "current:" << currentRsvp.getUri();

    if (mStatusUpateInProgress)
        return;

    auto rsvp = std::make_shared<ATProto::CommunityLexiconCalendar::Rsvp>();
    rsvp->mStatus = ATProto::CommunityLexiconCalendar::RsvpStatusEnum(status);
    rsvp->mSubject = currentRsvp.getRsvp().getSubject().getRef();

    setStatusIpdateInProgrss(true);
    repoMaster()->updateRecordByUri(mSkywalker->getUserDid(), currentRsvp.getUri(), *rsvp,
        [this, presence=getPresence(), rsvp](ATProto::ComATProtoRepo::StrongRef::SharedPtr ref){
            if (!presence)
                return;

            setStatusIpdateInProgrss(false);
            qDebug() << "Updated rsvp:" << ref->mUri;
            auto rsvpRecord = createRsvpRecord(ref, rsvp);
            auto* atmoRsvpRsvp = new AtmoRsvpRsvp{std::move(rsvpRecord)};
            emit rsvpStatusOk(AtmoRsvpRsvp{*atmoRsvpRsvp});
            AtmoRsvpCache::instance().insert(mSkywalker->getUserDid(), rsvp->mSubject->mUri, atmoRsvpRsvp);
        },
        [this, presence=getPresence()](const QString& error, const QString& message){
            if (!presence)
                return;

            setStatusIpdateInProgrss(false);
            qWarning() << "Failed to update rsvp:" << error << " - " << message;
            emit rsvpStatusFailed(message);
        });
}

void AtmoRsvpUtils::deleteRsvpStatus(const AtmoRsvpRsvp& currentRsvp)
{
    qDebug() << "Delete rsvp status:" << currentRsvp.getUri();

    if (mStatusUpateInProgress)
        return;

    setStatusIpdateInProgrss(true);
    repoMaster()->deleteRecordByUri(
        mSkywalker->getUserDid(),
        ATProto::CommunityLexiconCalendar::Rsvp::TYPE, currentRsvp.getUri(),
        [this, presence=getPresence(), currentRsvp]{
            if (!presence)
                return;

            setStatusIpdateInProgrss(false);
            qDebug() << "Deleted rsvp";
            emit rsvpStatusOk(AtmoRsvpRsvp{});
            const QString eventUri = currentRsvp.getRsvp().getSubject().getUri();
            AtmoRsvpCache::instance().insert(mSkywalker->getUserDid(), eventUri, new AtmoRsvpRsvp);
        },
        [this, presence=getPresence()](const QString& error, const QString& message){
            if (!presence)
                return;

            setStatusIpdateInProgrss(false);
            qWarning() << "Failed to delete rsvp:" << error << " - " << message;
            emit rsvpStatusFailed(message);
        });
}

ATProto::RsvpAtmo::RsvpListRecordsRecord::SharedPtr AtmoRsvpUtils::createRsvpRecord(
    const ATProto::ComATProtoRepo::StrongRef::SharedPtr& ref,
    ATProto::CommunityLexiconCalendar::Rsvp::SharedPtr rsvp) const
{
    auto rsvpRecord = std::make_shared<ATProto::RsvpAtmo::RsvpListRecordsRecord>();
    rsvpRecord->mDid = mSkywalker->getUserDid();
    rsvpRecord->mUri = ref->mUri;
    rsvpRecord->mCid = ref->mCid;
    rsvpRecord->mRkey = ATProto::ATUri(ref->mUri).getRkey();
    rsvpRecord->mValue = rsvp;
    return rsvpRecord;
}

void AtmoRsvpUtils::setStatusIpdateInProgrss(bool inProgress)
{
    if (mStatusUpateInProgress != inProgress)
    {
        mStatusUpateInProgress = inProgress;
        emit statusUpdateInProgressChanged();
    }
}

AtmoRsvpClient* AtmoRsvpUtils::atmoRsvpClient()
{
    if (!mAtmoRsvpClient)
        mAtmoRsvpClient = std::make_unique<AtmoRsvpClient>(NetworkHolder::network());

    return mAtmoRsvpClient.get();
}

ATProto::RepoMaster* AtmoRsvpUtils::repoMaster()
{
    if (!mRepoMaster)
        mRepoMaster = std::make_unique<ATProto::RepoMaster>(*bskyClient());

    return mRepoMaster.get();
}

}