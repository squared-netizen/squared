// sq.text's patterns, compiled: the instructions a Pattern runs, and the
// character sets they test. Inside sq.text only (nothing here is exported):
// Pattern keeps one as its member.

export module sq.text:src.pattern_program;

import std;

namespace sq::text::pattern_detail
{

/** @brief A set of characters: ASCII as a bitmap, ranges above it, and classes. */
struct CharSet
{
        std::array<std::uint64_t, 2> ascii{};
        std::vector<std::pair<char32_t, char32_t>> ranges;
        std::vector<std::pair<char, bool>> classes; ///< class letter, complemented
        bool negated = false;

        void add( char32_t low, char32_t high );
        [[nodiscard]] bool has( char32_t point ) const noexcept;
};

enum class Op : std::uint8_t {
    Byte,
    Any,
    Set,
    Choice,
    Commit,
    PartialCommit,
    BackCommit,
    FailTwice,
    Fail,
    Call,
    Return,
    Jump,
    Open,
    Close,
    BackReference,
    End
};

struct Inst
{
        Op op = Op::End;
        std::uint8_t kind = 0; ///< Open: a CaptureKind
        std::uint32_t a = 0;   ///< byte, set, target, or string
};

struct Program
{
        std::vector<Inst> code;
        std::vector<CharSet> sets;
        std::vector<std::string> strings;
        /// The bytes a match can start with, when they are fewer than all of them
        /// (find skips every other byte without running the machine there).
        std::optional<std::bitset<256>> first_bytes;
        std::optional<unsigned char>
            first_byte; ///< when first_bytes holds just one (memchr finds it fastest)
        bool captures = false;
};

} // namespace sq::text::pattern_detail
