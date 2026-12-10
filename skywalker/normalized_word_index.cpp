// Copyright (C) 2023 Michel de Boer
// License: GPLv3
#include "normalized_word_index.h"
#include "link_utils.h"
#include "search_utils.h"

namespace Skywalker {

const std::unordered_set<QString>& NormalizedWordIndex::getUniqueHashtags() const
{
    if (mHashtags.empty())
    {
        const auto& hashtagList = getHashtags();

        for (const auto& tag : hashtagList)
        {
            const auto normalizedTag = SearchUtils::normalizeText(tag);
            const_cast<NormalizedWordIndex*>(this)->mHashtags.insert(normalizedTag);
        }
    }

    return mHashtags;
}

const std::unordered_set<QString>& NormalizedWordIndex::getUniqueCashtags() const
{
    if (mCashtags.empty())
    {
        const auto& cashtagList = getCashtags();

        for (const auto& tag : cashtagList)
        {
            const auto normalizedTag = SearchUtils::normalizeText(tag);
            const_cast<NormalizedWordIndex*>(this)->mCashtags.insert(normalizedTag);
        }
    }

    return mCashtags;
}

const std::vector<QString>& NormalizedWordIndex::getUniqueDomains() const
{
    if (mDomains.empty())
    {
        std::unordered_set<QString> uniqueDomains;
        const auto linkList = getWebLinks();

        for (const auto& link : linkList)
        {
            const QUrl url(link);

            if (url.isValid())
                uniqueDomains.insert(url.host());
        }

        const_cast<NormalizedWordIndex*>(this)->mDomains.assign(uniqueDomains.begin(), uniqueDomains.end());
    }

    return mDomains;
}

const std::vector<QString>& NormalizedWordIndex::getNormalizedWords() const
{
    if (mNormalizedWords.empty())
    {
        auto& normalizeWords = const_cast<NormalizedWordIndex*>(this)->mNormalizedWords;
        normalizeWords = SearchUtils::getNormalizedWords(getText());

        const auto& imageViews = getImages();

        for (const auto& imageView : imageViews)
        {
            const auto normalizedAlt = SearchUtils::getNormalizedWords(imageView.getAlt());
            normalizeWords.insert(normalizeWords.end(), normalizedAlt.begin(), normalizedAlt.end());
        }

        const auto& videoView = getVideoView();

        if (videoView)
        {
            const auto normalizedAlt = SearchUtils::getNormalizedWords(videoView->getAlt());
            normalizeWords.insert(normalizeWords.end(), normalizedAlt.begin(), normalizedAlt.end());
        }

        const auto& externalView = getExternalView();

        if (externalView)
        {
            const auto normalizedTitle = SearchUtils::getNormalizedWords(externalView->getTitle());
            normalizeWords.insert(normalizeWords.end(), normalizedTitle.begin(), normalizedTitle.end());
            const auto normalizedDescription = SearchUtils::getNormalizedWords(externalView->getDescription());
            normalizeWords.insert(normalizeWords.end(), normalizedDescription.begin(), normalizedDescription.end());
        }
    }

    return mNormalizedWords;
}

const std::unordered_map<QString, std::vector<int>>& NormalizedWordIndex::getUniqueNormalizedWords() const
{
    if (mUniqueNormalizedWords.empty())
    {
        const auto& normalizedWords = getNormalizedWords();

        for (int i = 0; i < (int)normalizedWords.size(); ++i)
        {
            const QString& word = normalizedWords[i];
            const_cast<NormalizedWordIndex*>(this)->mUniqueNormalizedWords[word].push_back(i);
        }
    }

    return mUniqueNormalizedWords;
}

bool NormalizedWordIndex::mustShowBridgyOriginalText(const ATProto::AppBskyFeed::Record::Post& post) const
{
    if (!post.mBridgyOriginalText || post.mBridgyOriginalText->isEmpty())
        return false;

    if (!post.mBridgyOriginalUrl)
        return true;

    const auto externalView = getExternalView();

    if (!externalView)
        return true;

    // A cut off Mastodon post has as external a link to the Mastodon post where the description
    // of the external is empty and its URI the original bridgy URL.
    // However some have an article as URL and a true Bluesky post to accompany the article,
    // e.g. @leicestergazette.leicester.news
    return externalView->getDescription().isEmpty() &&
        LinkUtils::equalLinks(externalView->getUri(), *post.mBridgyOriginalUrl);
}

ATProto::AppBskyEmbed::External::SharedPtr NormalizedWordIndex::getPostExternal(const ATProto::AppBskyFeed::Record::Post& post)
{
    if (!post.mEmbed)
        return nullptr;

    if (ATProto::holdsNonNull<ATProto::AppBskyEmbed::External::SharedPtr>(*post.mEmbed))
    {
        return std::get<ATProto::AppBskyEmbed::External::SharedPtr>(*post.mEmbed);
    }
    else if (ATProto::holdsNonNull<ATProto::AppBskyEmbed::RecordWithMedia::SharedPtr>(*post.mEmbed))
    {
        const auto& recordWithMedia = std::get<ATProto::AppBskyEmbed::RecordWithMedia::SharedPtr>(*post.mEmbed);

        if (ATProto::holdsNonNull<ATProto::AppBskyEmbed::External::SharedPtr>(recordWithMedia->mMedia))
            return std::get<ATProto::AppBskyEmbed::External::SharedPtr>(recordWithMedia->mMedia);
    }

    return nullptr;
}

}
