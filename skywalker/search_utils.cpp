// Copyright (C) 2023 Michel de Boer
// License: GPLv3
#include "search_utils.h"
#include "author_cache.h"
#include "skywalker.h"
#include <atproto/lib/at_regex.h>
#include <sky_tools/string_utils.h>
#include <QCollator>
#include <QTextBoundaryFinder>

namespace Skywalker {

static constexpr int MAX_LAST_SEARCHES = 25;
static constexpr int MAX_LAST_PROFILE_SEARCHES = 10;
static constexpr int MAX_TRENDING_TOPICS = 10;
static constexpr int MAX_SUGGESTIONS = 10;
static constexpr int SYNC_PAGE_SIZE = 100;

std::vector<QString> SearchUtils::combineSingleCharsToWords(const std::vector<QString>& words)
{
    static const int MIN_COMBINE_SIZE = 3;

    std::vector<QString> combinedWords;
    QString combined;

    for (const auto& w : words)
    {
        if (w.size() == 1)
        {
            combined += w;
            continue;
        }

        if (combined.size() >= MIN_COMBINE_SIZE)
            combinedWords.push_back(combined);

        combined.clear();
    }

    if (combined.size() >= MIN_COMBINE_SIZE)
        combinedWords.push_back(combined);

    return combinedWords;
}

QString SearchUtils::normalizeText(const QString& text)
{
    return ATProto::RichTextMaster::normalizeText(text);
}

int SearchUtils::normalizedCompare(const QString& lhs, const QString& rhs)
{
    const QString cleanedLhs = UnicodeFonts::removeEmojis(lhs).trimmed();
    const QString cleanedRhs = UnicodeFonts::removeEmojis(rhs).trimmed();

    const int result = QCollator::defaultCompare(normalizeText(cleanedLhs), normalizeText(cleanedRhs));

    if (result != 0)
        return result;

    return QCollator::defaultCompare(lhs, rhs);
}

std::vector<QString> SearchUtils::getNormalizedWords(const QString& text)
{
    if (text.isEmpty())
        return {};

    const QString normalized = SearchUtils::normalizeText(text);
    std::vector<QString> words = getWords(normalized);
    const std::vector<QString> combinedWords = combineSingleCharsToWords(words);
    words.insert(words.end(), combinedWords.begin(), combinedWords.end());

    return words;
}

std::vector<QString> SearchUtils::getWords(const QString& text)
{
    if (text.isEmpty())
        return {};

    std::vector<QString> words;
    QTextBoundaryFinder boundaryFinder(QTextBoundaryFinder::Word, text);
    int startWordPos = 0;

    while (!(boundaryFinder.boundaryReasons() & QTextBoundaryFinder::StartOfItem) && startWordPos != -1)
        startWordPos = boundaryFinder.toNextBoundary();

    while (startWordPos != -1)
    {
        const int endWordPos = boundaryFinder.toNextBoundary();

        Q_ASSERT(endWordPos != -1);
        if (endWordPos == -1)
            break;

        const QString word = text.sliced(startWordPos, endWordPos - startWordPos);
        words.push_back(word);

        startWordPos = boundaryFinder.toNextBoundary();
        while (!(boundaryFinder.boundaryReasons() & QTextBoundaryFinder::StartOfItem) && startWordPos != -1)
            startWordPos = boundaryFinder.toNextBoundary();
    }

    return words;
}

SearchUtils::SearchUtils(QObject* parent) :
    WrappedSkywalker(parent)
{
    qDebug() << "Create SearchUtils";
}

SearchUtils::~SearchUtils()
{
    removeModels();
}

void SearchUtils::removeModels()
{
    for (const auto& [_, modelId] : mSearchPostFeedModelId)
        mSkywalker->removeSearchPostFeedModel(modelId);

    mSearchPostFeedModelId.clear();

    if (mSearchUsersModelId >= 0) {
        mSkywalker->removeAuthorListModel(mSearchUsersModelId);
        mSearchUsersModelId = -1;
    }

    if (mSearchSuggestedUsersModelId >= 0) {
        mSkywalker->removeAuthorListModel(mSearchSuggestedUsersModelId);
        mSearchSuggestedUsersModelId = -1;
    }

    if (mSearchFeedsModelId >= 0) {
        mSkywalker->removeFeedListModel(mSearchFeedsModelId);
        mSearchFeedsModelId = -1;
    }

    if (mSuggestedFeedsModelId >= 0) {
        mSkywalker->removeFeedListModel(mSuggestedFeedsModelId);
        mSuggestedFeedsModelId = -1;
    }

    if (mSearchStarterPacksModelId >= 0) {
        mSkywalker->removeStarterPackListModel(mSearchStarterPacksModelId);
        mSearchStarterPacksModelId = -1;
    }

    if (mSuggestedStarterPacksModelId >= 0) {
        mSkywalker->removeStarterPackListModel(mSuggestedStarterPacksModelId);
        mSuggestedStarterPacksModelId = -1;
    }
}

void SearchUtils::setAuthorTypeaheadList(const BasicProfileList& list)
{
    mAuthorTypeaheadList = list;
    emit authorTypeaheadListChanged();
}

void SearchUtils::setHashtagTypeaheadList(const QStringList& list)
{
    if (mHashtagTypeaheadList != list)
    {
        mHashtagTypeaheadList = list;
        emit hashtagTypeaheadListChanged();
    }
}

void SearchUtils::setFeedTypeaheadList(const GeneratorView::List list)
{
    mFeedTypeaheadList = list;
    emit feedTypeaheadListChanged();
}

void SearchUtils::setLastSearchedProfiles(const BasicProfileList& list)
{
    mLastSearchedProfiles = list;
    emit lastSearchedProfilesChanged();
}

void SearchUtils::addAuthorTypeaheadList(const ATProto::AppBskyActor::ProfileViewBasic::List& profileViewBasicList, const IProfileMatcher& matcher)
{
    if (profileViewBasicList.empty())
        return;

    std::unordered_set<QString> alreadyFoundDids;

    for (const auto& basicProfile : mAuthorTypeaheadList)
        alreadyFoundDids.insert(basicProfile.getDid());

    for (const auto& profile : profileViewBasicList)
    {
        if (alreadyFoundDids.count(profile->mDid))
            continue;

        BasicProfile basicProfile(profile);

        if (matcher.match(basicProfile))
            mAuthorTypeaheadList.append(basicProfile);
    }

    emit authorTypeaheadListChanged();
}

void SearchUtils::searchAuthorsTypeahead(const QString& typed, int limit, QEnums::AuthorSearchFilter filter)
{
    IProfileMatcher* matcher = &static_cast<IProfileMatcher&>(mAnyProfileMatcher);

    switch (filter)
    {
    case QEnums::AUTHOR_SEARCH_FILTER_CHAT_ONLY:
        matcher = &static_cast<IProfileMatcher&>(mCanChatProfileMatcher);
        break;
    case QEnums::AUTHOR_SEARCH_FILTER_GROUP_CHAT_ONLY:
        matcher = &static_cast<IProfileMatcher&>(mCanGroupChatProfileMatcher);
        break;
    case QEnums::AUTHOR_SEARCH_FILTER_NONE:
        break;
    }

    localSearchAuthorsTypeahead(typed, limit, *matcher);

    if (mAuthorTypeaheadList.size() >= limit)
        return;

    bskyClient()->searchActorsTypeahead(typed, limit - mAuthorTypeaheadList.size(),
        [this, presence=getPresence(), matcher](auto searchOutput){
            if (!presence)
                return;

            addAuthorTypeaheadList(searchOutput->mActors, *matcher);
        },
        [presence=getPresence()](const QString& error, const QString& msg){
            if (!presence)
                return;

            qWarning() << "Type ahead search failed:" << error << " - " << msg;
        });
}

void SearchUtils::publicSearchAuthorsTypeahead(const QString& typed, int limit)
{
    setAuthorTypeaheadList({});
    publicBskyClient()->searchActorsTypeahead(typed, limit,
        [this, presence=getPresence()](auto searchOutput){
            if (!presence)
                return;

            addAuthorTypeaheadList(searchOutput->mActors);
        },
        [presence=getPresence()](const QString& error, const QString& msg){
            if (!presence)
                return;

            qWarning() << "Type ahead search failed:" << error << " - " << msg;
        });
}

void SearchUtils::searchHashtagsTypeahead(const QString& typed, int limit)
{
    const auto& hashtags = mSkywalker->getUserHashtags();
    auto results = hashtags.find(typed, limit);

    if (results.size() < limit)
    {
        const auto& seenHashtags = mSkywalker->getSeenHashtags();
        const auto& seenResults = seenHashtags.find(typed, limit - results.size(), results);
        results.append(seenResults);
    }

    setHashtagTypeaheadList(results);
}

void SearchUtils::searchFeedsTypeahead(const QString& typed, int limit)
{
    bskyClient()->getPopularFeedGenerators(typed, limit, {},
        [this, presence=getPresence()](ATProto::AppBskyUnspecced::GetPopularFeedGeneratorsOutput::SharedPtr output){
            if (!presence)
                return;

            GeneratorView::List feeds;

            for (const auto& feed : output->mFeeds)
                feeds.push_back(GeneratorView(feed));

            setFeedTypeaheadList(feeds);
        },
        [presence=getPresence()](const QString& error, const QString& msg){
            if (!presence)
                return;

            qWarning() << "Type ahead search failed:" << error << " - " << msg;
        });
}

void SearchUtils::localSearchAuthorsTypeahead(const QString&, int, const IProfileMatcher&)
{
    // Local search can be implemented here.
    // Below is an example of a search in all accounts the user follows. As it is too
    // expensive to load all these accounts we have disabled this. Bluesky's search is
    // quite decent now.
    setAuthorTypeaheadList({});
#if 0
    const IndexedProfileStore& following = mSkywalker->getUserFollows();
    const std::unordered_set<const BasicProfile*> profiles = following.findProfiles(typed, limit, matcher);
    BasicProfileList profileList;

    for (const auto* profile : profiles)
        profileList.append(*profile);

    setAuthorTypeaheadList(profileList);
#endif
}

QString SearchUtils::preProcessSearchText(const QString& text) const
{
    static const QString FROM_ME = "from:me";
    static const auto FROM_ME_SIZE = FROM_ME.length();

    if (UnicodeFonts::isCashtag(text))
        return "#" + text;

    const auto index = text.indexOf(FROM_ME);

    if (index == -1)
        return text;

    if (index > 0 && !text.at(index - 1).isSpace())
        return text;

    if (index < text.length() - FROM_ME_SIZE && !text.at(index + FROM_ME_SIZE).isSpace())
        return text;

    const auto user = getSkywalker()->getUser();
    const QString& handle = user.getHandle();
    const QString newText = text.sliced(0, index + 5) + handle + text.sliced(index + FROM_ME_SIZE);
    qDebug() << text << " --> " << newText;
    return newText;
}

QString SearchUtils::quoteText(const QString& text) const
{
    if (text.front() != '"' || text.back() != '"')
        return '"' + text + '"';

    return text;
}

QString SearchUtils::addExcludeWords(const QString& text, const QStringList& excludeWords) const
{
    QString result(text);

    for (const auto& word : excludeWords)
        result.append(" -" + word);

    return result;
}

void SearchUtils::searchPosts(const QString& text, const SearchOptions& searchOptions,
                              int maxPages, int minEntries, const QString& cursor)
{
    qDebug() << "Search posts:" << text <<
        "order:" << searchOptions.getSortOrder() <<
        "following:" << searchOptions.getFollowing() <<
        "authors:" << searchOptions.getAuthors() << "mentions:" << searchOptions.getMentions() <<
        "since:" << searchOptions.getSince() << "setSince:" << searchOptions.getSetSince() <<
        "until:" << searchOptions.getUntil() << "setUntil:" << searchOptions.getSetUntil() <<
        "language:" << searchOptions.getLanguage() <<
        "cursor:" << cursor << "max pages:" << maxPages << "min entries:" << minEntries;

    if (text.isEmpty())
        return;

    auto& model = *getSearchPostFeedModel(searchOptions.getSortOrder());

    if (model.isGetFeedInProgress())
    {
        qDebug() << "Search posts still in progress";
        return;
    }

    auto searchText = preProcessSearchText(text);

    if (searchOptions.getExactPhrase())
        searchText = quoteText(searchText);

    if (!searchOptions.getExcludeWords().empty())
        searchText = addExcludeWords(searchText, searchOptions.getExcludeWords());

    auto searchParams = searchOptions.createSearchParams(mSkywalker->getUserDid());
    model.setGetFeedInProgress(true);

    bskyClient()->searchPostsV2(searchText, mSearchPageSize, StringUtils::makeOptionalString(cursor),
        searchParams,
        [this, presence=getPresence(), searchText, searchOptions, maxPages, minEntries, cursor](auto feed){
            if (!presence)
                return;

            auto& model = *getSearchPostFeedModel(searchOptions.getSortOrder());
            model.setGetFeedInProgress(false);

            if (cursor.isEmpty())
                model.clear();

            model.addFeed(std::move(feed), [this, searchText, searchOptions, maxPages, minEntries](int added){
                // Due to content filtering the feed may go empty
                int entriesToAdd = minEntries - added;

                if (entriesToAdd > 0)
                    getNextPageSearchPosts(searchText, searchOptions, maxPages - 1, entriesToAdd);
            });
        },
        [this, presence=getPresence(), searchOptions](const QString& error, const QString& msg){
            if (!presence)
                return;

            auto& model = *getSearchPostFeedModel(searchOptions.getSortOrder());
            model.setGetFeedInProgress(false);
            model.setFeedError(msg);
            qDebug() << "searchPosts failed:" << error << " - " << msg;
        });
}

void SearchUtils::getNextPageSearchPosts(const QString& text, const SearchOptions& searchOptions,
                                         int maxPages, int minEntries)
{
    qDebug() << "Get next page search posts:" << text
             << "order:" << searchOptions.getSortOrder() << "max pages:" << maxPages
             << "min entries:" << minEntries;

    const auto& model = *getSearchPostFeedModel(searchOptions.getSortOrder());

    if (model.isGetFeedInProgress())
    {
        qDebug() << "Search posts still in progress";
        return;
    }

    if (maxPages <= 0)
    {
        // Protection against infinite loop.
        qWarning() << "Maximum pages reached!";
        return;
    }

    const auto& cursor = model.getCursor();

    if (cursor.isEmpty())
    {
        qDebug() << "End of feed reached.";
        return;
    }

    searchPosts(text, searchOptions, maxPages, minEntries, cursor);
}

void SearchUtils::syncFeed(const SearchFeed& searchFeed, bool sync)
{
    Q_ASSERT(mSkywalker);
    auto* userSettings = mSkywalker->getUserSettings();
    const auto userDid = mSkywalker->getUserDid();

    if (sync)
        userSettings->addSyncSearchFeed(mSkywalker->getUserDid(), searchFeed.getKey());
    else
        userSettings->removeSyncSearchFeed(mSkywalker->getUserDid(), searchFeed.getKey());
}

void SearchUtils::syncSearchPosts(const SearchFeed& searchFeed)
{
    Q_ASSERT(mSkywalker);
    const auto sortOrder = searchFeed.getSearchOptions().getSortOrder();
    Q_ASSERT(sortOrder == ATProto::AppBskyFeed::SearchSortOrder::RECENT);
    const QString text = searchFeed.getSearchQuery();

    if (text.isEmpty())
        return;

    const auto model = getSearchPostFeedModel(sortOrder, searchFeed.getKey(), text);

    if (model->isGetFeedInProgress())
    {
        qDebug() << "Get feed still in progress";
        return;
    }

    const auto* userSettings = mSkywalker->getUserSettings();
    const auto userDid = mSkywalker->getUserDid();
    const int maxPages = userSettings->getMaxRewindPages();

    if (!userSettings->mustSyncSearchFeed(userDid, searchFeed.getKey()))
    {
        searchPosts(text, searchFeed.getSearchOptions(), maxPages);
        return;
    }

    const auto timestamp = userSettings->getSearchFeedSyncTimestamp(userDid, searchFeed.getKey());
    qDebug() << "Sync search posts:" << searchFeed.getKey() << timestamp;

    if (!timestamp.isValid())
    {
        qDebug() << "Do not rewind";
        searchPosts(text, searchFeed.getSearchOptions(), maxPages);
        return;
    }

    const auto cid = userSettings->getSearchFeedSyncCid(userDid, searchFeed.getKey());
    syncSearchPosts(searchFeed, timestamp, cid, maxPages);
}

QStringList SearchUtils::validateHandles(const QStringList& handles) const
{
    return SearchOptions::validateHandles(handles);
}

void SearchUtils::syncSearchPosts(const SearchFeed& searchFeed,
                                  QDateTime tillTimestamp, const QString& cid,
                                  int maxPages, const QString& cursor)
{
    Q_ASSERT(mSkywalker);
    const auto sortOrder = searchFeed.getSearchOptions().getSortOrder();
    Q_ASSERT(sortOrder == ATProto::AppBskyFeed::SearchSortOrder::RECENT);
    const QString text = searchFeed.getSearchQuery();

    qDebug() << "Sync search posts:" << text
             << "till:" << tillTimestamp << "cid:" << cid
             << "maxPages:" << maxPages << "cursor:" << cursor;
    const auto model = getSearchPostFeedModel(sortOrder, searchFeed.getKey(), text);

    if (model->isGetFeedInProgress())
    {
        qDebug() << "Get feed still in progress";
        return;
    }

    model->setGetFeedInProgress(true);

    if (cursor.isEmpty())
        emit feedSyncStart(maxPages, tillTimestamp);

    const auto& searchOptions = searchFeed.getSearchOptions();
    auto searchText = preProcessSearchText(text);

    if (searchOptions.getExactPhrase())
        searchText = quoteText(searchText);

    if (!searchOptions.getExcludeWords().empty())
        searchText = addExcludeWords(searchText, searchOptions.getExcludeWords());

    auto searchParams = searchOptions.createSearchParams(mSkywalker->getUserDid());

    bskyClient()->searchPostsV2(text, SYNC_PAGE_SIZE, StringUtils::makeOptionalString(cursor),
        searchParams,
        [this, presence=getPresence(), searchFeed, tillTimestamp, cid, maxPages, cursor](auto feed){
            if (!presence)
                return;

            const QString text = searchFeed.getSearchQuery();
            const auto& searchOptions = searchFeed.getSearchOptions();
            auto model = getSearchPostFeedModel(searchOptions.getSortOrder(), searchFeed.getKey(), text);
            model->setGetFeedInProgress(false);

            processSyncPage(feed, *model, searchFeed.getKey(), tillTimestamp, cid, maxPages, cursor,
                [this, presence=getPresence(), searchFeed, tillTimestamp, cid, maxPages, cursor](const QString& newCursor){
                    if (!presence)
                        return;

                    const QString text = searchFeed.getSearchQuery();
                    const auto& searchOptions = searchFeed.getSearchOptions();
                    auto model = getSearchPostFeedModel(searchOptions.getSortOrder(), searchFeed.getKey(), text);

                    if (!model->isChronological())
                    {
                        qWarning() << "Cannot sync:" << text;
                        auto* userSettings = mSkywalker->getUserSettings();
                        const auto userDid = mSkywalker->getUserDid();

                        // Disable sync'ing. Non-chronological feeds cannot be rewound reliably.
                        userSettings->removeSyncSearchFeed(userDid, searchFeed.getKey());

                        emit feedSyncFailed();

                        mSkywalker->showStatusMessage(
                            tr("Failed to rewind feed ''%1'. Feed is not chronological.").arg(text),
                            QEnums::STATUS_LEVEL_ERROR);

                        return;
                    }

                    if (!newCursor.isEmpty())
                        syncSearchPosts(searchFeed, tillTimestamp, cid, maxPages - 1, newCursor);
                });
        },
        [this, presence=getPresence(), text, searchFeed](const QString& error, const QString& msg){
            if (!presence)
                return;

            qWarning() << "Sync feed FAILED:" << error << " - " << msg;
            const auto sortOrder = searchFeed.getSearchOptions().getSortOrder();
            auto model = getSearchPostFeedModel(sortOrder, searchFeed.getKey(), text);
            model->setGetFeedInProgress(false);
            emit feedSyncFailed();
        });
}

bool SearchUtils::syncPageHasNewPosts(const ATProto::AppBskyFeed::SearchPostsV2Output::SharedPtr& feed, const SearchPostFeedModel& model) const
{
    if (!model.empty() && !feed->mPosts.empty())
    {
        const auto& firstPost = model.firstPost();

        if (firstPost.getCid() == feed->mPosts.front()->mCid)
        {
            // If the first posts are identical then no new search results are available.
            // It could be that the first post got filtered out from the model. In that case
            // the feed will still be process. No harm done.
            qDebug() << "Identical first posts:" << model.getFeedName() << "cid:" << firstPost.getCid();
            return false;
        }
    }

    return true;
}

void SearchUtils::processSyncPage(ATProto::AppBskyFeed::SearchPostsV2Output::SharedPtr feed,
                                  SearchPostFeedModel& model, const QString& searchKey,
                                  QDateTime tillTimestamp, const QString& cid, int maxPages,
                                  const QString& cursor, const SyncPageProcessedCb& syncPageProcessedCb)
{
    if (cursor.isEmpty())
    {
        if (syncPageHasNewPosts(feed, model))
        {
            model.setFeed(std::move(feed),
                [this, &model, searchKey, tillTimestamp, cid, maxPages, cursor, syncPageProcessedCb](int){
                    processSyncPageContinue(model, searchKey, tillTimestamp, cid, maxPages, cursor,
                                            syncPageProcessedCb);
                });
        }
        else
        {
            processSyncPageContinue(model, searchKey, tillTimestamp, cid, maxPages, cursor,
                                    syncPageProcessedCb);
        }
    }
    else
    {
        model.addFeed(std::move(feed),
            [this, &model, searchKey, tillTimestamp, cid, maxPages, cursor, syncPageProcessedCb](int){
                processSyncPageContinue(model, searchKey, tillTimestamp, cid, maxPages, cursor,
                                        syncPageProcessedCb);
            });
    }
}
void SearchUtils::processSyncPageContinue(SearchPostFeedModel& model, const QString& searchKey,
                                          QDateTime tillTimestamp, const QString& cid, int maxPages,
                                          const QString& cursor, const SyncPageProcessedCb& syncPageProcessedCb)
{
    if (!model.isChronological())
    {
        qWarning() << "Feed is not chronological";
        emit feedSyncFailed();

        if (syncPageProcessedCb)
            syncPageProcessedCb({});

        return;
    }

    const auto* userSettings = mSkywalker->getUserSettings();
    const auto userDid = mSkywalker->getUserDid();
    const auto contentMode = userSettings->getSearchFeedViewMode(userDid, searchKey);
    AbstractPostFeedModel& viewModel = model.getViewModel(contentMode);

    const auto lastTimestamp = viewModel.lastTimestamp();

    if (lastTimestamp.isNull())
    {
        qWarning() << "Feed is empty";
        emit feedSyncFailed();

        if (syncPageProcessedCb)
            syncPageProcessedCb({});

        return;
    }

    if (lastTimestamp < tillTimestamp)
    {
        const auto index = viewModel.findTimestamp(tillTimestamp, cid);
        qDebug() << "Feed synced, last timestamp:" << lastTimestamp << "index:"
                 << index << "feed size:" << viewModel.rowCount()
                 << "pages left:" << maxPages;

        Q_ASSERT(index >= 0);
        const auto& post = viewModel.getPost(index);
        qDebug() << post.getTimelineTimestamp() << post.getText();

        const int offsetY = userSettings->getSearchFeedSyncOffsetY(userDid, searchKey);
        emit feedSyncOk(index, offsetY);

        if (syncPageProcessedCb)
            syncPageProcessedCb({});

        return;
    }

    if (maxPages == 1)
    {
        qDebug() << "Max pages loaded, failed to sync till:" << tillTimestamp << "last:" << lastTimestamp;
        emit feedSyncOk(viewModel.lastRowIndex(), 0);

        model.setFeedSyncWarning(
            tr("Maximum rewind size reached.<br>Cannot rewind '%1' till: %2").arg(
                viewModel.getFeedName(), tillTimestamp.toLocalTime().toString()));

        if (syncPageProcessedCb)
            syncPageProcessedCb({});

        return;
    }

    const QString& newCursor = model.getCursor();

    if (newCursor.isEmpty())
    {
        qDebug() << "Last page reached, no more cursor";
        emit feedSyncOk(viewModel.lastRowIndex(), 0);

        if (syncPageProcessedCb)
            syncPageProcessedCb({});

        return;
    }

    if (newCursor == cursor)
    {
        qWarning() << "New cursor:" << newCursor << "is same as previous:" << cursor;
        qDebug() << "Failed to sync till:" << tillTimestamp << "last:" << lastTimestamp;
        emit feedSyncOk(viewModel.lastRowIndex(), 0);

        if (syncPageProcessedCb)
            syncPageProcessedCb({});

        return;
    }

    qDebug() << "Last timestamp:" << lastTimestamp;
    emit feedSyncProgress(maxPages - 1, lastTimestamp);

    if (syncPageProcessedCb)
        syncPageProcessedCb(newCursor);
}

void SearchUtils::searchActors(const QString& text, const QString& cursor)
{
    qDebug() << "Search actors:" << text << "cursor:" << cursor;

    if (text.isEmpty())
        return;

    auto* model = getSearchUsersModel();

    if (model->isGetFeedInProgress())
    {
        qDebug() << "Search actors still in progress";
        return;
    }

    const auto searchText = preProcessSearchText(text);

    model->setGetFeedInProgress(true);
    bskyClient()->searchActors(searchText, {}, StringUtils::makeOptionalString(cursor),
        [this, presence=getPresence(), searchText, cursor](auto output){
            if (!presence)
                return;

            auto* model = getSearchUsersModel();
            model->setGetFeedInProgress(false);

            if (cursor.isEmpty())
                model->clear();

            model->addAuthors(std::move(output->mActors), output->mCursor.value_or(""));
        },
        [this, presence=getPresence()](const QString& error, const QString& msg){
            if (!presence)
                return;

            auto* model = getSearchUsersModel();
            model->setGetFeedInProgress(false);

            qDebug() << "searchActors failed:" << error << " - " << msg;
            mSkywalker->showStatusMessage(msg, QEnums::STATUS_LEVEL_ERROR);
        });
}

void SearchUtils::getNextPageSearchActors(const QString& text)
{
    qDebug() << "Get next page search actors";
    auto* model = getSearchUsersModel();

    if (model->isGetFeedInProgress())
    {
        qDebug() << "Search actors still in progress";
        return;
    }

    const auto& cursor = model->getCursor();

    if (cursor.isEmpty())
    {
        qDebug() << "End of feed reached.";
        return;
    }

    searchActors(text, cursor);
}

void SearchUtils::getSuggestedActors(const QString& cursor)
{
    Q_ASSERT(mSkywalker);
    qDebug() << "Get suggested actors, cursor:" << cursor;
    auto* model = getSearchSuggestedUsersModel();

    if (model->isGetFeedInProgress())
    {
        qDebug() << "Search suggested actors still in progress";
        return;
    }

    const QString& did = mSkywalker->getUserDid();
    const QStringList langs = mSkywalker->getUserSettings()->getContentLanguages(did);

    model->setGetFeedInProgress(true);
    bskyClient()->getSuggestions(MAX_SUGGESTIONS, StringUtils::makeOptionalString(cursor), langs,
        [this, presence=getPresence(), cursor](auto output){
            if (!presence)
                return;

            auto* model = getSearchSuggestedUsersModel();
            model->setGetFeedInProgress(false);

            if (cursor.isEmpty())
                model->clear();

            model->addAuthors(std::move(output->mActors), output->mCursor.value_or(""));
        },
        [this, presence=getPresence()](const QString& error, const QString& msg){
            if (!presence)
                return;

            auto* model = getSearchSuggestedUsersModel();
            model->setGetFeedInProgress(false);

            qWarning() << "getSuggestedActors failed:" << error << " - " << msg;

            // HACK: bsky gives a weird error: relativeToDid must be provided
            // This field does not exist however. For now suppress the error
            // mSkywalker->showStatusMessage(msg, QEnums::STATUS_LEVEL_ERROR);
        });
}

void SearchUtils::getNextPageSuggestedActors()
{
    qDebug() << "Get next page suggested actors";
    auto* model = getSearchSuggestedUsersModel();

    if (model->isGetFeedInProgress())
    {
        qDebug() << "Search suggested actors still in progress";
        return;
    }

    const auto& cursor = model->getCursor();

    if (cursor.isEmpty())
    {
        qDebug() << "End of feed reached.";
        return;
    }

    getSuggestedActors(cursor);
}

void SearchUtils::getSuggestedFollows(const QString& user)
{
    Q_ASSERT(mSkywalker);
    qDebug() << "Get suggested follows:" << user;
    auto* model = getSearchSuggestedUsersModel();

    if (model->isGetFeedInProgress())
    {
        qDebug() << "Search suggested follows still in progress";
        return;
    }

    const QString& did = mSkywalker->getUserDid();
    const QStringList langs = mSkywalker->getUserSettings()->getContentLanguages(did);

    model->setGetFeedInProgress(true);
    bskyClient()->getSuggestedFollows(user, langs,
        [this, presence=getPresence()](auto output){
            if (!presence)
                return;

            auto* model = getSearchSuggestedUsersModel();
            model->setGetFeedInProgress(false);
            model->clear();

            if (output->mSuggestions.size() > MAX_SUGGESTIONS)
                output->mSuggestions.resize(MAX_SUGGESTIONS);

            model->addAuthors(std::move(output->mSuggestions), "");
        },
        [this, presence=getPresence()](const QString& error, const QString& msg){
            if (!presence)
                return;

            auto* model = getSearchSuggestedUsersModel();
            model->setGetFeedInProgress(false);

            qDebug() << "getSuggestedFollows failed:" << error << " - " << msg;
            mSkywalker->showStatusMessage(msg, QEnums::STATUS_LEVEL_ERROR);
        });
}

void SearchUtils::searchFeeds(const QString& text, const QString& cursor)
{
    qDebug() << "Search feeds:" << text << "cursor:" << cursor;
    auto& model = *getSearchFeedsModel();

    if (model.isGetFeedInProgress())
    {
        qDebug() << "Search feeds still in progress";
        return;
    }

    model.setGetFeedInProgress(true);
    bskyClient()->getPopularFeedGenerators(text, 20, StringUtils::makeOptionalString(cursor),
        [this, presence=getPresence(), cursor](auto output){
            if (!presence)
                return;

            auto& model = *getSearchFeedsModel();
            model.setGetFeedInProgress(false);

            if (cursor.isEmpty())
                model.clear();

            model.addFeeds(std::move(output->mFeeds), output->mCursor.value_or(""));
        },
        [this, presence=getPresence()](const QString& error, const QString& msg){
            if (!presence)
                return;

            auto& model = *getSearchFeedsModel();
            model.setGetFeedInProgress(false);

            qDebug() << "searchFeeds failed:" << error << " - " << msg;
            mSkywalker->showStatusMessage(msg, QEnums::STATUS_LEVEL_ERROR);
        });
}

Q_INVOKABLE void SearchUtils::getNextPageSearchFeeds(const QString& text)
{
    qDebug() << "Get next page search feeds:" << text;
    auto& model = *getSearchFeedsModel();

    if (model.isGetFeedInProgress())
    {
        qDebug() << "Search feeds still in progress";
        return;
    }

    const auto& cursor = model.getCursor();

    if (cursor.isEmpty())
    {
        qDebug() << "End of feed reached.";
        return;
    }

    searchFeeds(text, cursor);
}

void SearchUtils::searchStarterPacks(const QString& text, const QString& cursor)
{
    qDebug() << "Search starter packs:" << text << "cursor:" << cursor;
    auto& model = *getSearchStarterPacksModel();

    if (model.isGetFeedInProgress())
    {
        qDebug() << "Search starter packs still in progress";
        return;
    }

    model.setGetFeedInProgress(true);
    bskyClient()->searchStarterPacksV2(text, 20, StringUtils::makeOptionalString(cursor),
        [this, presence=getPresence(), cursor](auto output){
            if (!presence)
                return;

            auto& model = *getSearchStarterPacksModel();
            model.setGetFeedInProgress(false);

            if (cursor.isEmpty())
                model.clear();

            model.addStarterPacks(std::move(output->mStarterPacks), output->mCursor.value_or(""));
        },
        [this, presence=getPresence()](const QString& error, const QString& msg){
            if (!presence)
                return;

            auto& model = *getSearchStarterPacksModel();
            model.setGetFeedInProgress(false);

            qDebug() << "searchStarterOacks failed:" << error << " - " << msg;
            mSkywalker->showStatusMessage(msg, QEnums::STATUS_LEVEL_ERROR);
        });
}

void SearchUtils::getNextPageSearchStarterPacks(const QString& text)
{
    qDebug() << "Get next page search starter packs:" << text;
    auto& model = *getSearchStarterPacksModel();

    if (model.isGetFeedInProgress())
    {
        qDebug() << "Search starter packs still in progress";
        return;
    }

    const auto& cursor = model.getCursor();

    if (cursor.isEmpty())
    {
        qDebug() << "End of feed reached.";
        return;
    }

    searchStarterPacks(text, cursor);
}

void SearchUtils::getSuggestedFeeds()
{
    qDebug() << "Get suggested feeds";
    auto& model = *getSuggestedFeedsModel();

    if (model.isGetFeedInProgress())
    {
        qDebug() << "Search feeds still in progress";
        return;
    }

    model.setGetFeedInProgress(true);
    bskyClient()->getSuggestedFeeds(MAX_SUGGESTIONS, {},
        [this, presence=getPresence()](auto output){
            if (!presence)
                return;

            auto& model = *getSuggestedFeedsModel();
            model.setGetFeedInProgress(false);
            model.clear();
            model.addFeeds(std::move(output->mFeeds), "");
        },
        [this, presence=getPresence()](const QString& error, const QString& msg){
            if (!presence)
                return;

            auto& model = *getSuggestedFeedsModel();
            model.setGetFeedInProgress(false);

            qDebug() << "getSuggestedFeeds failed:" << error << " - " << msg;
            mSkywalker->showStatusMessage(msg, QEnums::STATUS_LEVEL_ERROR);
        });
}

void SearchUtils::getSuggestedStarterPacks()
{
    qDebug() << "Get suggested starter packs";
    auto& model = *getSuggestedStarterPacksModel();

    if (model.isGetFeedInProgress())
    {
        qDebug() << "Search feeds still in progress";
        return;
    }

    model.setGetFeedInProgress(true);
    bskyClient()->getSuggestedStarterPacks(MAX_SUGGESTIONS,
        [this, presence=getPresence()](auto output){
            if (!presence)
                return;

            auto& model = *getSuggestedStarterPacksModel();
            model.setGetFeedInProgress(false);
            model.clear();
            model.addStarterPacks(std::move(output->mStarterPacks), "");
        },
        [this, presence=getPresence()](const QString& error, const QString& msg){
            if (!presence)
                return;

            auto& model = *getSuggestedStarterPacksModel();
            model.setGetFeedInProgress(false);

            qDebug() << "getSuggestedStarterPacks failed:" << error << " - " << msg;
            mSkywalker->showStatusMessage(msg, QEnums::STATUS_LEVEL_ERROR);
        });
}

SearchPostFeedModel* SearchUtils::getSearchPostFeedModel(const QString& sortOrder, const QString& searchKey, const QString& feedName, bool ignoreReverseSetting)
{
    Q_ASSERT(mSkywalker);

    if (!mSearchPostFeedModelId.contains(sortOrder))
        mSearchPostFeedModelId[sortOrder] = mSkywalker->createSearchPostFeedModel(searchKey, feedName, ignoreReverseSetting);

    auto* model = mSkywalker->getSearchPostFeedModel(mSearchPostFeedModelId[sortOrder]);

    if (mOVerrideAdultVisibility != QEnums::CONTENT_VISIBILITY_SHOW)
        model->setOverrideAdultVisibility(mOVerrideAdultVisibility);
    else
        model->clearOverrideAdultVisibility();

    return model;
}

AuthorListModel* SearchUtils::getSearchUsersModel()
{
    Q_ASSERT(mSkywalker);

    if (mSearchUsersModelId < 0)
    {
        mSearchUsersModelId = mSkywalker->createAuthorListModel(
            AuthorListModel::Type::AUTHOR_LIST_SEARCH_RESULTS, "");
    }

    return mSkywalker->getAuthorListModel(mSearchUsersModelId);
}

AuthorListModel* SearchUtils::getSearchSuggestedUsersModel()
{
    Q_ASSERT(mSkywalker);

    if (mSearchSuggestedUsersModelId < 0)
    {
        mSearchSuggestedUsersModelId = mSkywalker->createAuthorListModel(
            AuthorListModel::Type::AUTHOR_LIST_SUGGESTIONS, "");
    }

    return mSkywalker->getAuthorListModel(mSearchSuggestedUsersModelId);
}

FeedListModel* SearchUtils::getSearchFeedsModel()
{
    Q_ASSERT(mSkywalker);

    if (mSearchFeedsModelId < 0)
        mSearchFeedsModelId = mSkywalker->createFeedListModel();

    return mSkywalker->getFeedListModel(mSearchFeedsModelId);
}

FeedListModel* SearchUtils::getSuggestedFeedsModel()
{
    Q_ASSERT(mSkywalker);

    if (mSuggestedFeedsModelId < 0)
        mSuggestedFeedsModelId = mSkywalker->createFeedListModel();

    return mSkywalker->getFeedListModel(mSuggestedFeedsModelId);
}

StarterPackListModel* SearchUtils::getSearchStarterPacksModel()
{
    Q_ASSERT(mSkywalker);

    if (mSearchStarterPacksModelId < 0)
        mSearchStarterPacksModelId = mSkywalker->createStarterPackListModel(QEnums::STARTER_PACK_TYPE_SEARCH, {});

    return mSkywalker->getStarterPackListModel(mSearchStarterPacksModelId);
}

StarterPackListModel* SearchUtils::getSuggestedStarterPacksModel()
{
    Q_ASSERT(mSkywalker);

    if (mSuggestedStarterPacksModelId < 0)
        mSuggestedStarterPacksModelId = mSkywalker->createStarterPackListModel(QEnums::STARTER_PACK_TYPE_SEARCH, {});

    return mSkywalker->getStarterPackListModel(mSuggestedStarterPacksModelId);
}

void SearchUtils::clearAllSearchResults()
{
    Q_ASSERT(mSkywalker);
    mAuthorTypeaheadList.clear();

    for (const auto& [_, modelId] : mSearchPostFeedModelId)
    {
        auto* model = mSkywalker->getSearchPostFeedModel(modelId);
        model->clear();
    }

    if (mSearchUsersModelId >= 0)
    {
        auto* model = mSkywalker->getAuthorListModel(mSearchUsersModelId);
        model->clear();
    }

    if (mSearchSuggestedUsersModelId >= 0)
    {
        auto* model = mSkywalker->getAuthorListModel(mSearchSuggestedUsersModelId);
        model->clear();
    }

    if (mSearchFeedsModelId >= 0)
    {
        auto* model = mSkywalker->getFeedListModel(mSearchFeedsModelId);
        model->clear();
    }

    if (mSuggestedFeedsModelId >= 0)
    {
        auto* model = mSkywalker->getFeedListModel(mSuggestedFeedsModelId);
        model->clear();
    }

    if (mSearchStarterPacksModelId >= 0)
    {
        auto* model = mSkywalker->getStarterPackListModel(mSearchStarterPacksModelId);
        model->clear();
    }

    if (mSuggestedStarterPacksModelId >= 0)
    {
        auto* model = mSkywalker->getStarterPackListModel(mSuggestedStarterPacksModelId);
        model->clear();
    }
}

QStringList SearchUtils::getLastSearches() const
{
    Q_ASSERT(mSkywalker);
    const QString& did = mSkywalker->getUserDid();
    return mSkywalker->getUserSettings()->getLastSearches(did);
}

static void updateLastSearches(QStringList& lastSearches, const QString& search, int maxSearches)
{
    for (auto it = lastSearches.cbegin(); it != lastSearches.cend(); ++it)
    {
        if (*it == search)
        {
            lastSearches.erase(it);
            break;
        }
    }

    while (lastSearches.size() >= maxSearches)
        lastSearches.pop_back();

    lastSearches.push_front(search);
}

void SearchUtils::addLastSearch(const QString& search)
{
    Q_ASSERT(mSkywalker);
    const QString& did = mSkywalker->getUserDid();
    auto* settings = mSkywalker->getUserSettings();
    QStringList lastSearches = settings->getLastSearches(did);
    updateLastSearches(lastSearches, search, MAX_LAST_SEARCHES);
    settings->setLastSearches(did, lastSearches);
}

void SearchUtils::removeLastSearch(const QString& search)
{
    Q_ASSERT(mSkywalker);
    const QString& did = mSkywalker->getUserDid();
    auto* settings = mSkywalker->getUserSettings();
    QStringList lastSearches = settings->getLastSearches(did);
    lastSearches.removeOne(search);
    settings->setLastSearches(did, lastSearches);
}

QStringList SearchUtils::getLastProfileSearches() const
{
    Q_ASSERT(mSkywalker);
    const QString& did = mSkywalker->getUserDid();
    return mSkywalker->getUserSettings()->getLastProfileSearches(did);
}

void SearchUtils::addLastSearchedProfile(const BasicProfile& profile)
{
    Q_ASSERT(mSkywalker);
    const QString& did = mSkywalker->getUserDid();
    auto* settings = mSkywalker->getUserSettings();
    QStringList lastSearches = settings->getLastProfileSearches(did);
    updateLastSearches(lastSearches, profile.getDid(), MAX_LAST_PROFILE_SEARCHES);
    settings->setLastProfileSearches(did, lastSearches);
    AuthorCache::instance().put(profile);
    initLastSearchedProfiles();
}

void SearchUtils::removeLastSearchedProfile(const QString& profileDid)
{
    Q_ASSERT(mSkywalker);
    const QString& did = mSkywalker->getUserDid();
    auto* settings = mSkywalker->getUserSettings();
    QStringList lastSearches = settings->getLastProfileSearches(did);
    lastSearches.removeOne(profileDid);
    settings->setLastProfileSearches(did, lastSearches);
    initLastSearchedProfiles();
}

void SearchUtils::clearLastSearches()
{
    Q_ASSERT(mSkywalker);
    const QString& did = mSkywalker->getUserDid();
    auto* settings = mSkywalker->getUserSettings();
    settings->setLastSearches(did, {});
    settings->setLastProfileSearches(did, {});
    setLastSearchedProfiles({});
}

void SearchUtils::initLastSearchedProfiles(bool resolveDids)
{
    qDebug() << "Init last searched profiles";

    const QStringList lastDids = getLastProfileSearches();

    if (lastDids.empty())
    {
        qDebug() << "No profiles";
        setLastSearchedProfiles({});
        return;
    }

    std::vector<QString> unresolvedDids;
    BasicProfileList profiles;

    for (const auto& did : lastDids)
    {
        auto* profile = AuthorCache::instance().get(did);

        if (profile)
        {
            qDebug() << "Add profile:" << profile->getHandle();
            profiles.push_back(*profile);
        }
        else
        {
            qDebug() << "Unresolved did:" << did;
            unresolvedDids.push_back(did);
        }
    }

    setLastSearchedProfiles(profiles);

    if (unresolvedDids.empty() || !resolveDids)
        return;

    bskyClient()->getProfiles(unresolvedDids,
        [this, presence=getPresence()](auto output){
            if (!presence)
                return;

            for (const auto& profileViewDetailed : output->mProfiles)
            {
                BasicProfile profile(profileViewDetailed);
                AuthorCache::instance().put(profile);
            }

            // There could still be unresolved DIDs when an account gets de-activated.
            initLastSearchedProfiles(false);
        },
        [](const QString& error, const QString& msg){
            qDebug() << "initLastSearchedProfiles failed:" << error << " - " << msg;
        });
}

TrendingTopicListModel& SearchUtils::createTrendingTopicsListModel()
{
    if (!mTrendingTopicsListModel)
    {
        Q_ASSERT(mSkywalker);
        mTrendingTopicsListModel = std::make_unique<TrendingTopicListModel>(*mSkywalker->getMutedWords(), this);
        emit trendingTopicsListModelChanged();
    }

    return *mTrendingTopicsListModel;
}

void SearchUtils::getTrendingTopics()
{
    qDebug() << "Get trending topics";
    Q_ASSERT(mSkywalker);
    const int limit = std::max(MAX_TRENDING_TOPICS, ATProto::Client::MAX_TRENDS);

    bskyClient()->getTrends(limit,
        [this, presence=getPresence()](auto output){
            if (!presence)
                return;

            auto& model = createTrendingTopicsListModel();
            model.clear();
            model.addTopics(output->mTrends, MAX_TRENDING_TOPICS);
        },
        [](const QString& error, const QString& msg){
            qDebug() << "getTrendingTopics failed:" << error << " - " << msg;
        });
}

void SearchUtils::setOverrideAdultVisibility(QEnums::ContentVisibility visibility)
{
    if (visibility != mOVerrideAdultVisibility)
    {
        mOVerrideAdultVisibility = visibility;
        emit overrideAdultVisibilityChanged();
    }
}

void SearchUtils::setSearchPageSize(int pageSize)
{
    Q_ASSERT(pageSize >= 0);

    if (pageSize < 0)
    {
        qWarning() << "Invalid page size:" << pageSize;
        return;
    }

    if (pageSize == mSearchPageSize.value_or(0))
        return;

    if (pageSize == 0)
        mSearchPageSize.reset();
    else
        mSearchPageSize = pageSize;

    emit searchPageSizeChanged();
}

SearchFeed SearchUtils::createSearchFeed(const QString& searchQuery, const SearchOptions& searchOptions) const
{
    const auto feed = SearchFeed(searchQuery, searchOptions);
    qDebug() << "Search feed:" << feed.getSearchQuery();
    return feed;
}

ATProto::Client* SearchUtils::publicBskyClient()
{
    if (!mPublicBsky)
        mPublicBsky = ATProto::Client::createPublicApiClient(this);

    return mPublicBsky.get();
}

}
