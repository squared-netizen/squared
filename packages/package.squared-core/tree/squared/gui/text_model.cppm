export module sq.gui:text_model;

import std;

export namespace sq::gui
{

/** @brief A place in text: its line, and the byte in that line (at a codepoint's start). */
struct TextPosition final
{
        std::size_t line = 0;
        std::size_t column = 0;

        friend constexpr auto operator<=>( const TextPosition &,
                                           const TextPosition & ) noexcept = default;
        friend constexpr bool operator==( const TextPosition &,
                                          const TextPosition & ) noexcept = default;
};

/**
 * @brief Lines of text a TextArea shows: its own TextBuffer, or a model of the
 * app's (a log, nvim's grid). Lines have no '\n'; there is always one at least.
 */
class TextModel
{
    public:
        virtual ~TextModel() = default;

        [[nodiscard]] virtual std::size_t line_count() const noexcept = 0;
        /** @brief Line `index`; empty past the end. */
        [[nodiscard]] virtual std::string_view line( std::size_t index ) const noexcept = 0;
        /** @brief Changes whenever any line does: what a view keys its caches on. */
        [[nodiscard]] virtual std::uint64_t version() const noexcept = 0;
        /**
         * @brief How many lines at the start are as they were at `since` (an
         * earlier `version()`): all of them at the version now, 0 when that
         * is not known (the default, for a model that does not keep it).
         */
        [[nodiscard]] virtual std::size_t unchanged_lines( std::uint64_t since ) const noexcept
        {
            return since == version() ? line_count() : 0;
        }
};

/**
 * @brief Text kept as lines, edited at positions, with undo and redo: a
 * TextArea's own model. Positions given past a line's end or the last line
 * are kept to them.
 */
class TextBuffer final : public TextModel
{
    public:
        explicit TextBuffer( std::string_view text = {} );

        [[nodiscard]] std::size_t line_count() const noexcept override { return lines_.size(); }
        [[nodiscard]] std::string_view line( std::size_t index ) const noexcept override;
        [[nodiscard]] std::uint64_t version() const noexcept override { return version_; }

        /** @brief All of it, lines joined by '\n'. */
        [[nodiscard]] std::string text() const;
        /** @brief All of it anew: what undo had is forgotten. */
        void set_text( std::string_view text );

        /** @brief `text` put in at `at`; where it ends. One undo step. */
        TextPosition insert( TextPosition at, std::string_view text );
        /** @brief From `from` up to `to` taken out (either order). One undo step. */
        void erase( TextPosition from, TextPosition to );
        /** @brief From `from` up to `to` (either order), lines joined by '\n'. */
        [[nodiscard]] std::string range( TextPosition from, TextPosition to ) const;

        /** @brief `at` kept inside the text. */
        [[nodiscard]] TextPosition clamp( TextPosition at ) const noexcept;
        /** @brief The end of the last line. */
        [[nodiscard]] TextPosition end() const noexcept;

        /** @brief The last edit undone; where it leaves the caret. Nothing when none. */
        std::optional<TextPosition> undo();
        /** @brief The last undone edit again; where it leaves the caret. */
        std::optional<TextPosition> redo();
        [[nodiscard]] bool can_undo() const noexcept { return !undo_.empty(); }
        [[nodiscard]] bool can_redo() const noexcept { return !redo_.empty(); }

    private:
        /// One edit: at `at`, `removed` went and `inserted` came.
        struct Edit
        {
                TextPosition at;
                std::string removed;
                std::string inserted;
        };

        TextPosition put( TextPosition at, std::string_view text );
        void take( TextPosition from, TextPosition to );
        [[nodiscard]] TextPosition after( TextPosition at, std::string_view text ) const noexcept;

        std::vector<std::string> lines_;
        std::uint64_t version_ = 1;
        std::vector<Edit> undo_;
        std::vector<Edit> redo_;
};

} // namespace sq::gui
