export module sq.code:mapped_text;

import sq.files;
import sq.gui;
import std;

export namespace sq::code
{

/**
 * @brief A file's lines, read-only, however large: the file mapped, not read
 * in, and its lines found by a thread of its own.
 *
 * The thread notes where every 64th line starts (8 bytes for 64 lines: a
 * 1 GB file of 40-byte lines costs 3 MB), so a line is found by going to its
 * mark and on past at most 63 line breaks. Lines are there as they are found:
 * `line_count()` grows and `version()` moves until `indexed()`. A line keeps
 * no '\n', nor a '\r' before it (CRLF files).
 *
 * The UI thread reads it (`line`, `line_count`); the indexing thread only
 * writes marks the UI has not been told of yet, then tells (one atomic
 * count): nothing waits or locks. Destroying it stops the thread.
 *
 * The mapping is the file as it was opened. A file written by rename (as
 * nvim and most editors save) leaves it as it was. One cut short in place
 * takes pages from under it: those read as zeros (the mapping's guard), and
 * `cut_short()` says to open the file again.
 */
class MappedText final : public gui::TextModel
{
    public:
        /// Lines between two marks.
        static constexpr std::size_t lines_per_mark = 64;

        /** @brief Nothing: one empty line. */
        MappedText();
        /** @brief `file`'s lines, found from now on (`indexed` once all are). */
        explicit MappedText( files::MappedFile file );

        /** @brief A file's lines as the one who wrote it knows them (EditText::save). */
        struct KnownLines
        {
                /// Where line k * lines_per_mark starts, for each k up to the last line's.
                std::vector<std::size_t> marks;
                std::size_t lines = 1;
                std::size_t longest = 0;
        };
        /**
         * @brief `file`'s lines as `known` says, indexed at once, with no
         * thread. Found by a thread as the other constructor does when
         * `known` cannot be the file's (its marks are not one per 64 lines).
         */
        MappedText( files::MappedFile file, const KnownLines &known );
        ~MappedText() override;
        MappedText( const MappedText & ) = delete;
        MappedText &operator=( const MappedText & ) = delete;
        MappedText( MappedText && ) = delete;
        MappedText &operator=( MappedText && ) = delete;

        /** @brief The lines found so far; one at least. */
        [[nodiscard]] std::size_t line_count() const noexcept override;
        [[nodiscard]] std::string_view line( std::size_t index ) const noexcept override;
        [[nodiscard]] std::uint64_t version() const noexcept override;

        /** @brief Every line found: `line_count` is the file's. */
        [[nodiscard]] bool indexed() const noexcept;
        /** @brief The longest line found so far, in bytes (what a view scrolls across). */
        [[nodiscard]] std::size_t longest() const noexcept;
        /** @brief The file's bytes as they are (line endings and all). */
        [[nodiscard]] std::string_view raw() const noexcept { return text_; }
        /** @brief The file's size, in bytes. */
        [[nodiscard]] std::size_t size() const noexcept { return text_.size(); }

        /** @brief Whether the file was cut short under it: some lines read as zeros. Open it again. */
        [[nodiscard]] bool cut_short() const noexcept { return file_.cut_short(); }

        /** @brief Wait for every line (tests, a tool reading a file through). */
        void wait() const noexcept;

    private:
        /// The marks made room for and the thread started (or, empty, indexed).
        void find_lines();
        void index( const std::stop_token &stop ) noexcept;

        files::MappedFile file_;
        std::string_view text_;
        /// Where line k * lines_per_mark starts: written by the indexer, read
        /// below `marks_`. Allocated for the most a file of this size can need.
        std::unique_ptr<std::size_t[]> starts_;
        std::atomic<std::size_t> marks_{ 0 };
        std::atomic<std::size_t> lines_{ 1 };
        std::atomic<std::size_t> longest_{ 0 };
        std::atomic<bool> indexed_{ false };
        /// The last line found by `line` and where it starts: the next is near.
        mutable std::size_t cached_line_ = 0;
        mutable std::size_t cached_start_ = 0;
        std::jthread indexer_;
};

} // namespace sq::code
