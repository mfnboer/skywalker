// Copyright (C) 2026 Michel de Boer
// License: GPLv3
#include "string_utils.h"
#include <QDebug>

namespace Skywalker {

std::optional<QString> StringUtils::makeOptionalString(const QString& str)
{
    std::optional<QString> optionalString;

    if (!str.isEmpty())
        optionalString = str;

    return optionalString;
}

void StringUtils::longestCommonSequence(QPromise<LcsIndexType>& promise, QString s1, QString s2)
{
    const int n = s1.size();
    const int m = s2.size();
    std::vector<std::vector<int16_t>> dp(n + 1, std::vector<int16_t>(m + 1, 0));
    qDebug() << "LCS n:" << n << "m:" << m;

    // Calculate length of LCS
    for (int i = 1; i <= n; ++i)
    {
        promise.suspendIfRequested();
        if (promise.isCanceled())
            return;

        for (int j = 1; j <= m; ++j)
        {
            if (s1[i - 1] == s2[j - 1])
                dp[i][j] = dp[i - 1][j - 1] + 1;
            else {
                dp[i][j] = std::max(dp[i - 1][j], dp[i][j - 1]);
            }
        }
    }

    promise.suspendIfRequested();

    if (promise.isCanceled())
        return;


    LcsIndexType lcs;
    lcs.reserve(std::min(n, m));

    int i = n;
    int j = m;

    // Find LCS
    while (i > 0 && j > 0)
    {
        // The lengths tests on the dp-matrix are to be greedy, to prefer larger chunks in
        // the LCS
        if (s1[i - 1] == s2[j - 1] && dp[i][j] > dp[i - 1][j] && dp[i][j] > dp[i][j - 1])
        {
            lcs.push_back({i - 1, j - 1});
            --i;
            --j;
        }
        else if (dp[i - 1][j] >= dp[i][j - 1])
        {
            --i;
        }
        else
        {
            --j;
        }
    }

    std::reverse(lcs.begin(), lcs.end());
    qDebug() << "LCS length:" << lcs.size();
    promise.addResult(lcs);
}

void StringUtils::eliminateIsolatedCommons(LcsIndexType& lcs, const QString& s1, const QString& s2, int isolatedCutSize)
{
    qDebug() << "Eliminate isolated commons, lcs:" << lcs.size() << "cut:" << isolatedCutSize;
    // Note: after the second pass there could be small isolated commons again
    eliminateIsolatedCommons(lcs, {s1, s2}, isolatedCutSize, true);
    eliminateIsolatedCommons(lcs, {s1, s2}, isolatedCutSize, false);
}

void StringUtils::eliminateIsolatedCommons(LcsIndexType& lcs, const std::pair<QString, QString>& strings, int isolatedCutSize, bool first)
{
    if (lcs.empty())
        return;

    int isolatedStartStringIdx = first ? lcs[0].first : lcs[0].second;
    int isolatedEndStringIdx = isolatedStartStringIdx;
    int isolatedStartIdx = 0;
    int isolatedEndIdx = 0;

    for (int i = 1; i < (int)lcs.size(); ++i)
    {
        const auto& common = lcs[i];
        int commonStringIdx = first ? common.first : common.second;

        if (commonStringIdx == isolatedEndStringIdx + 1)
        {
            // Continuation of isolated common
            isolatedEndStringIdx = commonStringIdx;
            isolatedEndIdx = i;
            continue;
        }

        int isolatedSize = isolatedEndStringIdx - isolatedStartStringIdx + 1;

        if (isolatedSize > isolatedCutSize || isolatedStartStringIdx == 0)
        {
            // Skip large isolated commons and common at the start
            isolatedStartIdx = i;
            isolatedEndIdx = i;
            isolatedStartStringIdx = commonStringIdx;
            isolatedEndStringIdx = commonStringIdx;
            continue;
        }

        // Remove small isolated common
        int removedIndices = isolatedEndIdx - isolatedStartIdx + 1;
        lcs.erase(lcs.begin() + isolatedStartIdx, lcs.begin() + isolatedEndIdx + 1);
        i -= removedIndices;
        isolatedStartIdx = i;
        isolatedEndIdx = i;
        isolatedStartStringIdx = commonStringIdx;
        isolatedEndStringIdx = commonStringIdx;
    }

    int isolatedSize = isolatedEndStringIdx - isolatedStartStringIdx + 1;

    // Cut last isolated common if not at the end of the string
    const QString& s = first ? strings.first : strings.second;

    if (isolatedSize <= isolatedCutSize && isolatedEndStringIdx < s.size() - 1)
        lcs.erase(lcs.begin() + isolatedStartIdx, lcs.begin() + isolatedEndIdx + 1);

    qDebug() << "first:" << first << "lcs:" << lcs.size();
}

}