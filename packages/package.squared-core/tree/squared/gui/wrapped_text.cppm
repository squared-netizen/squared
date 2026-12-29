export module sq.gui:wrapped_text;

import std;

export namespace sq::gui
{

class FontResource;
class Painter;

/**
 * @brief Text wrapped to a width, kept: its lines one after another in one
 * string, and where each ends. However many lines, it holds two blocks of
 * memory, and wrapping into it again reuses them: a widget that wraps its
 * text at each new width allocates only when the text grows past any before.
 */
class WrappedText final
{
    public:
        /** @brief `text`'s lines, as wrap_text makes them, added after those held. */
        void add( Painter &painter, std::string_view text, float width, const FontResource *font );
        /** @brief No lines; the memory kept for the next. */
        void clear() noexcept
        {
            text_.clear();
            ends_.clear();
        }
        [[nodiscard]] std::size_t size() const noexcept { return ends_.size(); }
        [[nodiscard]] bool empty() const noexcept { return ends_.empty(); }
        /** @brief Line `at` (below size()). */
        [[nodiscard]] std::string_view line( std::size_t at ) const noexcept
        {
            const std::size_t from = at == 0 ? 0 : ends_[at - 1];
            return std::string_view( text_ ).substr( from, ends_[at] - from );
        }

    private:
        std::string text_;
        std::vector<std::size_t> ends_;
};

} // namespace sq::gui
