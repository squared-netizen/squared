export module sq.text:search;

import std;

export namespace sq::text
{

/**
 * @brief Whether every word of `query` starts a word in one of `texts`: what
 * a search line keeps (Settings' cards, docs/plans/settings-cards.md, Sprint
 * 3). Words are split at anything that is not an ASCII letter or digit, and
 * case is ignored, so "tab wid" finds "Tab width" and "summar" finds
 * "Summarize". A capital after a small letter starts a word too, so
 * "build" finds "SqBuild" and "run" finds "SqgameRun". A word only inside another word is no match ("idth" does not
 * find "width"): what people type is the start of what they look for. An
 * empty query matches everything. Nothing is allocated.
 */
[[nodiscard]] bool words_match( std::string_view query,
                                std::span<const std::string_view> texts ) noexcept;

} // namespace sq::text
