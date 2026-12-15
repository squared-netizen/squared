// sq.text's changes: edits of a text planned once and made later, the text
// checked first so a change is never made over a text that moved on. A
// refactor (sqedit's `call`, Code's :SqReplace, a Lua recipe) plans its
// changes, shows them, then makes them all or none.

export module sq.text:change;

export import :pattern;
export import :replacement;
import std;

export namespace sq::text
{

/** @brief Why changes could not be made; `None` when they could. */
enum class ChangeErrorCode : std::uint8_t {
    None,
    /// The text is not the one the changes were planned for (its size or hash differs).
    Changed,
    /// A change ends past the text's end: `at` is its begin.
    OutOfRange,
    /// Two changes overlap, or are out of order: `at` is the second's begin.
    Overlapping,
};

/** @brief Fixed text for `code` (what `ChangeError::what()` gives). */
[[nodiscard]] constexpr const char *describe( ChangeErrorCode code ) noexcept
{
    switch( code ) {
        case ChangeErrorCode::None:
            return "no error";
        case ChangeErrorCode::Changed:
            return "the text changed since the changes were planned";
        case ChangeErrorCode::OutOfRange:
            return "a change ends past the end of the text";
        case ChangeErrorCode::Overlapping:
            return "two changes overlap or are out of order";
    }
    return "unknown change error";
}

/** @brief Why changes could not be made: sq.errors' shape. */
using ChangeError = errors::Error<ChangeErrorCode>;

/** @brief A `T`, or the ChangeError that kept it from being made. */
template<class T>
using ChangeResult = errors::Result<T, ChangeErrorCode>;

/** @brief What a text was: its size and a 64-bit hash (FNV-1a) of its bytes. */
struct TextStamp
{
        std::uint64_t size = 0;
        std::uint64_t hash = 0;

        friend constexpr bool operator==( const TextStamp &, const TextStamp & ) noexcept = default;
};

/** @brief `text`'s stamp. */
[[nodiscard]] TextStamp stamp_of( std::string_view text ) noexcept;

/** @brief Bytes [begin, end) of a text replaced by `text`. */
struct TextChange
{
        std::uint64_t begin = 0;
        std::uint64_t end = 0;
        std::string text;
};

/** @brief How plan_changes reads a text. */
struct PlanOptions
{
        /// The whole text is the subject (a match may take several lines);
        /// else each line is, as sqedit's `sub` and Code's Find read it.
        bool whole = false;
        PatternLimits limits{};
};

/**
 * @brief Every match of `pattern` in `text`, with what `with` makes of it,
 * as changes in order. Empty matches are skipped (they would only insert).
 * The pattern's errors (a limit) and the replacement's (a capture it does
 * not have) are the error.
 */
[[nodiscard]] PatternResult<std::vector<TextChange>> plan_changes( std::string_view text,
                                                                   const Pattern &pattern,
                                                                   const Replacement &with,
                                                                   PlanOptions options = {} );

/**
 * @brief `text` with `changes` made, when it is still `planned_for` and the
 * changes are in order, do not overlap and stay inside it. Nothing is made
 * otherwise.
 */
[[nodiscard]] ChangeResult<std::string> apply_changes( std::string_view text,
                                                       const TextStamp &planned_for,
                                                       std::span<const TextChange> changes );

/**
 * @brief `later`, changes planned over `text` with `earlier` made, and
 * `earlier` as one list of changes to `text` itself, in order: making it
 * gives what making `earlier` and then `later` gives. A later change that
 * touches an earlier one (overlaps it, or meets it end to end) is one change
 * with it, so every change keeps its place in `text`. How a refactor's steps
 * (one replace after another, over the same file) stay one plan to show
 * and make. `earlier` out of order or past `text`'s end, or `later` past the
 * end of `text` with `earlier` made, is the error.
 */
[[nodiscard]] ChangeResult<std::vector<TextChange>>
compose_changes( std::string_view text, std::span<const TextChange> earlier,
                 std::span<const TextChange> later );

} // namespace sq::text
