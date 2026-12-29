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

void StringUtils::longestCommonSequence(QPromise<LcsIndexType>& promise, const QString& s1, const QString& s2)
{
    const int n = s1.size();
    const int m = s2.size();
    std::vector<std::vector<int16_t>> dp(n + 1, std::vector<int16_t>(m + 1, 0));
    qDebug() << "LCS n:" << n << "m:" << m;

    // Calculate length of LCS
    for (int i = 1; i <= n; ++i)
    {
        for (int j = 1; j <= m; ++j)
        {
            promise.suspendIfRequested();

            if (promise.isCanceled())
                return;

            if (s1[i - 1] == s2[j - 1])
                dp[i][j] = dp[i - 1][j - 1] + 1;
            else {
                dp[i][j] = std::max(dp[i - 1][j], dp[i][j - 1]);
            }
        }
    }

    LcsIndexType lcs;
    lcs.reserve(std::min(n, m));

    int i = n;
    int j = m;

    // Find LCS
    while (i > 0 && j > 0)
    {
        promise.suspendIfRequested();

        if (promise.isCanceled())
            return;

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

}