// Copyright (C) 2026 Michel de Boer
// License: GPLv3
#pragma once
#include "abstract_post_feed_model.h"
#include <sky_tools/string_utils.h>

namespace Skywalker {

class PostEditHistory : public QObject
{
    Q_OBJECT

public:
    using DiffType = std::pair<QString, QString>; // <origDiffText, editedDiffText>

    explicit PostEditHistory(AbstractPostFeedModel& postFeedModel, QObject* parent = nullptr);
    ~PostEditHistory();

    void markEditedElements();
    bool calcDiffPostText(const QString& removedColor, const QString& insertedColor);
    bool calcDiffImageAlt(int imgIndex, const QString& removedColor, const QString& insertedColor);
    bool calcDiffVideoAlt(const QString& removedColor, const QString& insertedColor);

signals:
    void diffPostText(QString orig, QString edited);
    void diffImageAlt(int imgIndex, QString orig, QString edited);
    void diffVideoAlt(QString orig, QString edited);

private:
    void markEditedAltText(Post& editedPost, const Post& origPost);
    void markChangedLanguage(Post& editedPost, const Post& origPost);
    void processDiffPostText(const QString& removedColor, const QString& insertedColor,
                             const QString& origText, const QString& editedText,
                             StringUtils::LcsIndexType lcs);
    void processDiffImageAlt(int imgIndex, const QString& removedColor, const QString& insertedColor,
                             const QString& origText, const QString& editedText,
                             StringUtils::LcsIndexType lcs);
    void processDiffVideoAlt(const QString& removedColor, const QString& insertedColor,
                             const QString& origText, const QString& editedText,
                             StringUtils::LcsIndexType lcs);
    DiffType processDiffText(const QString& removedColor, const QString& insertedColor,
                             const QString& origText, const QString& editedText,
                             StringUtils::LcsIndexType lcs);

    AbstractPostFeedModel& mPostFeedModel;
    std::unique_ptr<QFutureWatcher<StringUtils::LcsIndexType>> mDiffWatcher;
};

}