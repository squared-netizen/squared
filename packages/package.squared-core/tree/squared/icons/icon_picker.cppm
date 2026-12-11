export module sq.icons:icon_picker;

export import :icon_font;
import std;

export namespace sq::icons
{

/**
 * @brief A searchable grid of icons to choose one from: what an editor's
 * properties open for an `icon` key, and what an app may show too.
 *
 * Top to bottom: the search (typed: every word must be in the name), the
 * sets as chips (All, md, fa, cod, ...), the icons that match, a grid that a
 * drag scrolls, and the one chosen, by name. A tap on an icon chooses it and
 * says so (`set_on_chosen`); a tap on a chip narrows to that set.
 *
 * Drawn in the skin's colours: its surface, raised, accent and text. UI
 * thread only; the font must outlive it.
 */
class IconPicker final : public gui::Widget
{
    public:
        /** @brief Told the name of the icon chosen. */
        using Chosen = void ( * )( void *context, std::string_view name ) noexcept;

        /** @brief At most this many icons shown for a search: type more to find others. */
        static constexpr std::size_t most_shown = 600;
        /** @brief A cell of the grid, in logical units. */
        static constexpr float cell = 56.0F;
        /** @brief The search's and the chips' rows. */
        static constexpr float row = 48.0F;

        explicit IconPicker( IconFont &font );

        void set_on_chosen( Chosen chosen, void *context ) noexcept;

        /** @brief What is searched for; the grid follows. */
        void set_query( std::string_view query );
        [[nodiscard]] const std::string &query() const noexcept { return query_; }

        /** @brief Narrow to one set ("md"); empty: all of them. */
        void set_set( std::string_view set );
        [[nodiscard]] std::string_view set() const noexcept { return set_; }

        /** @brief Choose `name` (shown as chosen, the grid scrolled to it when it is there). */
        void choose( std::string_view name );
        [[nodiscard]] const std::string &chosen() const noexcept { return chosen_; }

        /** @brief The icons the grid shows now, in order. */
        [[nodiscard]] std::span<const IconName> shown() const noexcept { return shown_; }

        /** @brief Where icon `i` of `shown()` is, in the widget's own units. */
        [[nodiscard]] gui::Rectangle cell_of( std::size_t i ) const noexcept;
        /** @brief Where set chip `i` is (0: All, then `icon_sets()`'s). */
        [[nodiscard]] gui::Rectangle chip_of( std::size_t i ) const noexcept;

        [[nodiscard]] gui::Size preferred_size( gui::Painter &painter,
                                                const gui::Skin &skin ) const override;
        void paint( gui::Painter &painter, const gui::Skin &skin, float x, float y ) const override;
        bool pointer_event( const gui::PointerEvent &event ) override;
        /// A drag on it moves its grid: a scroll pane around it leaves it.
        [[nodiscard]] bool keeps_drag( float, float ) const noexcept override { return true; }
        bool text_input( std::string_view text ) override;
        bool key_down( app::Key key, app::KeyModifiers modifiers ) override;
        [[nodiscard]] bool focusable() const noexcept override { return true; }
        [[nodiscard]] bool wants_text_input() const noexcept override { return true; }

    private:
        void search();
        [[nodiscard]] std::size_t columns() const noexcept;
        [[nodiscard]] float grid_top() const noexcept { return row * 2.0F; }
        [[nodiscard]] float grid_height() const noexcept;
        [[nodiscard]] std::optional<std::size_t> cell_at( float x, float y ) const noexcept;

        IconFont &font_;
        std::vector<std::string_view> sets_;
        std::vector<IconName> shown_;
        std::string query_;
        std::string set_;
        std::string chosen_;
        float scroll_ = 0.0F;
        float press_x_ = 0.0F;
        float press_y_ = 0.0F;
        float last_y_ = 0.0F;
        bool pressed_ = false;
        bool dragged_ = false;
        Chosen on_chosen_ = nullptr;
        void *context_ = nullptr;
        mutable std::vector<std::pair<char32_t, gui::DrawablePtr>> drawables_;
};

} // namespace sq::icons
