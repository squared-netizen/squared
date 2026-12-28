export module sq.gui:search_bar;

export import :src.size;
export import :widget;
import sq.text;
import std;

export namespace sq::gui
{

class Painter;
class Skin;
class TextField;
class Label;
class LinearLayout;

/**
 * @brief Every squared search line (docs/plans/search-and-files.md, Sprint
 * 1): what is typed, read as `sq::text::Query` reads it (words, or sqedit's
 * `match PATTERN`), so a line finds the same things in every app. A cross
 * clears it; a quiet line under it says what was found or what is wrong:
 *
 * ```
 * [ Back ] [ match '"tab" %s'          ] [ x ]
 *   3 found
 * ```
 *
 * Put it above what it searches, outside that list's scroll pane, so it
 * never scrolls away. The app is told once when the query changes
 * (`set_on_change`, from act(): never inside a key press), filters its
 * list with `query().matches(...)`, and says how many it kept
 * (`set_found`). Back clears it before anything else (`clear_search`, which says
 * whether there was something to clear). The line under it is always
 * there, one line high, so nothing below moves as it changes.
 */
class SearchBar final : public Widget
{
    public:
        static constexpr ActorInterfaceId actor_interface_id = 0x53'52'43'48U; // "SRCH"
        /** @brief What `set_on_change` takes: `context`, and the bar, whose `query()` is new. */
        using ChangeCallback = void ( * )( void *context, SearchBar &bar );

        /** @brief What the quiet line says while nothing is typed. */
        static constexpr std::string_view default_hint = "words, or match 'PEG'";

        SearchBar();
        ~SearchBar() override;
        SearchBar( const SearchBar & ) = delete;
        SearchBar &operator=( const SearchBar & ) = delete;
        SearchBar( SearchBar && ) = delete;
        SearchBar &operator=( SearchBar && ) = delete;

        [[nodiscard]] void *actor_interface( ActorInterfaceId id ) noexcept override
        {
            return id == actor_interface_id ? this : Widget::actor_interface( id );
        }
        [[nodiscard]] const void *actor_interface( ActorInterfaceId id ) const noexcept override
        {
            return id == actor_interface_id ? this : Widget::actor_interface( id );
        }

        /** @brief A widget before the field (a screen's Back); one, the last given. */
        void set_leading( std::unique_ptr<Widget> widget );

        /** @brief The query as last read (`set_on_change` is told when it changes). */
        [[nodiscard]] const text::Query &query() const noexcept { return query_; }
        /** @brief What is typed. */
        [[nodiscard]] const std::string &text() const noexcept;
        /** @brief The line typed for the person (a search kept from before); the change is told at the next act. */
        void set_text( std::string_view line );
        /** @brief Empty it; false when it was empty already (Back goes on to the screen). */
        bool clear_search();

        void set_on_change( ChangeCallback callback, void *context ) noexcept
        {
            on_change_ = callback;
            on_change_context_ = context;
        }

        /** @brief How many the app kept: the quiet line says it ("3 found", "nothing matches"). */
        void set_found( std::size_t count );
        /** @brief What the quiet line says while nothing is typed; empty: `default_hint`. */
        void set_hint( std::string hint );
        /**
         * @brief Where the search looks, said after the count ("in player/
         * and below"): people forget a scope (NN/g); empty: none.
         */
        void set_scope( std::string scope );
        /** @brief What the quiet line says now. */
        [[nodiscard]] const std::string &said() const noexcept;

        /** @brief The field, for focus and its style. */
        [[nodiscard]] TextField &field() noexcept { return *field_; }

        /**
         * @brief Read what is typed: true, and the app told, when it changed.
         * act() does this each frame; a test calls it after typing.
         */
        bool read();

        [[nodiscard]] Size preferred_size( Painter &painter, const Skin &skin ) const override;
        [[nodiscard]] Size minimum_size( Painter &painter, const Skin &skin ) const override;
        void layout( Painter &painter, const Skin &skin ) override;
        void act( double delta_seconds ) override;

    private:
        void say();

        LinearLayout *column_ = nullptr;
        LinearLayout *row_ = nullptr;
        Widget *leading_ = nullptr;
        TextField *field_ = nullptr;
        Label *line_ = nullptr;
        text::Query query_;
        std::string hint_;
        std::string scope_;
        std::optional<std::size_t> found_;
        ChangeCallback on_change_ = nullptr;
        void *on_change_context_ = nullptr;
};

} // namespace sq::gui
