#ifndef TURBO_FUZZY_H
#define TURBO_FUZZY_H

#include <string>
#include <string_view>
#include <vector>

namespace turbo {

// Fuzzy matching of file paths, as in 'Go to File': the characters of the
// query must appear in the path in the same order, ignoring ASCII case.
//
// Matches score higher when their characters are consecutive, start words
// (after '/', '_', '-', '.', a space or a lowercase letter followed by an
// uppercase one) or are in the file name rather than in its directories.
// Based on the algorithm of fzy (https://github.com/jhawthorn/fzy).
namespace fuzzy {

// Whether 'query' matches 'path' at all. Much faster than 'score'.
bool matches(std::string_view query, std::string_view path) noexcept;

// The score of 'path' for 'query', which must match it. Higher is better.
// If 'positions' is not null, it receives the byte offsets in 'path' of
// the characters that matched 'query', in order.
double score(std::string_view query, std::string_view path, std::vector<size_t> *positions = nullptr);

struct Result
{
    size_t index; // In the list of paths.
    double score;
};

// The paths that match 'query', best first (equal scores: shorter paths
// first). At most 'maxResults' are returned. An empty query matches all
// paths, in their original order.
std::vector<Result> search( std::string_view query, const std::vector<std::string> &paths,
                            size_t maxResults );

} // namespace fuzzy
} // namespace turbo

#endif // TURBO_FUZZY_H
