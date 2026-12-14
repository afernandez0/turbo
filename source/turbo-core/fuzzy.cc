#include <turbo/fuzzy.h>

#include <algorithm>
#include <limits>

namespace turbo {
namespace fuzzy {

namespace {

constexpr double scoreMin = -std::numeric_limits<double>::infinity();
constexpr double scoreMax = std::numeric_limits<double>::infinity();

constexpr double gapLeading = -0.005;
constexpr double gapTrailing = -0.005;
constexpr double gapInner = -0.01;
constexpr double matchConsecutive = 1.0;
constexpr double matchSlash = 0.9;
constexpr double matchWord = 0.8;
constexpr double matchCapital = 0.7;
constexpr double matchDot = 0.6;
// For each matched character in the file name, so that 'app' prefers
// 'src/app.cc' to 'app/src/main.cc'.
constexpr double matchFileName = 0.25;

// Longer paths are not scored (they still match, with the lowest score).
constexpr size_t maxPathLength = 1024;

inline char lower(char c) noexcept
{
    return 'A' <= c && c <= 'Z' ? char(c - 'A' + 'a') : c;
}

inline bool isLower(char c) noexcept { return 'a' <= c && c <= 'z'; }
inline bool isUpper(char c) noexcept { return 'A' <= c && c <= 'Z'; }
inline bool isDigit(char c) noexcept { return '0' <= c && c <= '9'; }

// The bonus for matching 'c', which follows 'prev'.
double bonusFor(char prev, char c) noexcept
{
    if (isLower(c) || isDigit(c) || isUpper(c))
    {
        switch (prev)
        {
            case '/': return matchSlash;
            case '-': case '_': case ' ': return matchWord;
            case '.': return matchDot;
        }
        if (isUpper(c) && isLower(prev))
            return matchCapital;
    }
    return 0;
}

} // namespace

bool matches(std::string_view query, std::string_view path) noexcept
{
    size_t j = 0;
    for (char q : query)
    {
        q = lower(q);
        while (j < path.size() && lower(path[j]) != q)
            ++j;
        if (j == path.size())
            return false;
        ++j;
    }
    return true;
}

double score(std::string_view query, std::string_view path, std::vector<size_t> *positions)
{
    size_t n = query.size(), m = path.size();
    if (positions)
        positions->clear();
    if (n == 0)
        return scoreMin;
    if (m > maxPathLength || n > m)
        return scoreMin;
    if (n == m)
    {
        // The query is the path itself (only the case may differ).
        if (positions)
            for (size_t i = 0; i < n; ++i)
                positions->push_back(i);
        return scoreMax;
    }

    std::vector<double> bonus(m);
    size_t nameStart = path.find_last_of('/') + 1; // 0 if there is no '/'.
    for (size_t j = 0; j < m; ++j)
        bonus[j] = bonusFor(j > 0 ? path[j - 1] : '/', path[j]) + (j >= nameStart ? matchFileName : 0);

    // D[i][j]: the best score with query[i] matched at path[j].
    // M[i][j]: the best score with query[0..i] matched in path[0..j].
    // Full matrices are only kept when the positions are requested.
    size_t rows = positions ? n : 2;
    std::vector<double> D(rows * m), M(rows * m);
    for (size_t i = 0; i < n; ++i)
    {
        double *d = &D[(positions ? i : i % 2) * m];
        double *mm = &M[(positions ? i : i % 2) * m];
        const double *dPrev = i > 0 ? &D[(positions ? i - 1 : (i - 1) % 2) * m] : nullptr;
        const double *mPrev = i > 0 ? &M[(positions ? i - 1 : (i - 1) % 2) * m] : nullptr;
        double prevScore = scoreMin;
        double gap = i == n - 1 ? gapTrailing : gapInner;
        char q = lower(query[i]);
        for (size_t j = 0; j < m; ++j)
        {
            if (lower(path[j]) == q)
            {
                double s = scoreMin;
                if (i == 0)
                    s = j * gapLeading + bonus[j];
                else if (j > 0)
                    s = std::max(mPrev[j - 1] + bonus[j], dPrev[j - 1] + matchConsecutive);
                d[j] = s;
                mm[j] = prevScore = std::max(s, prevScore + gap);
            }
            else
            {
                d[j] = scoreMin;
                mm[j] = prevScore = prevScore + gap;
            }
        }
    }
    double result = M[(positions ? n - 1 : (n - 1) % 2) * m + m - 1];

    if (positions && result != scoreMin)
    {
        positions->resize(n);
        bool matchRequired = false;
        size_t j = m;
        for (size_t i = n; i-- > 0;)
        {
            while (j-- > 0)
            {
                double d = D[i * m + j], mm = M[i * m + j];
                if (d != scoreMin && (matchRequired || d == mm))
                {
                    // The previous character must also match if this one
                    // was reached through a consecutive match.
                    matchRequired = i > 0 && j > 0 && mm == D[(i - 1) * m + j - 1] + matchConsecutive;
                    (*positions)[i] = j;
                    break;
                }
            }
        }
    }
    return result;
}

std::vector<Result> search( std::string_view query, const std::vector<std::string> &paths,
                            size_t maxResults )
{
    std::vector<Result> results;
    if (query.empty())
    {
        for (size_t i = 0; i < paths.size() && i < maxResults; ++i)
            results.push_back({i, 0});
        return results;
    }
    for (size_t i = 0; i < paths.size(); ++i)
        if (matches(query, paths[i]))
            results.push_back({i, score(query, paths[i])});
    auto better = [&] (const Result &a, const Result &b) {
        if (a.score != b.score)
            return a.score > b.score;
        if (paths[a.index].size() != paths[b.index].size())
            return paths[a.index].size() < paths[b.index].size();
        return paths[a.index] < paths[b.index];
    };
    if (results.size() > maxResults)
    {
        std::partial_sort(results.begin(), results.begin() + maxResults, results.end(), better);
        results.resize(maxResults);
    }
    else
        std::sort(results.begin(), results.end(), better);
    return results;
}

} // namespace fuzzy
} // namespace turbo
