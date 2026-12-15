export module sq.nvim:nvim_grid;

export import sq.data;
export import sq.term;
import std;

export namespace sq::nvim
{

/** @brief How the cursor is drawn in a mode (nvim's `mode_info_set`). */
enum class CursorShape : std::uint8_t {
    block,      ///< the whole cell (normal mode)
    vertical,   ///< a bar at its left (insert mode)
    horizontal, ///< a bar along its foot (replace mode)
};

/** @brief One of nvim's tab pages, as `ext_tabline` lists them. */
struct NvimTab
{
        std::int64_t handle = 0; ///< nvim's Tabpage handle
        std::string name;        ///< what nvim calls it: its window's buffer's name
};

/** @brief One completion, as `ext_popupmenu` lists it (`popupmenu_show`). */
struct NvimPopupItem
{
        std::string word; ///< what it puts in
        std::string kind; ///< a letter or word for what it is (`f`, `v`, `Function`)
        std::string menu; ///< more, beside it (where it comes from)
        std::string info; ///< more still, for a preview
};

/**
 * @brief The completion menu, when attached with `ext_popupmenu`: nvim
 * draws none, and a frontend shows these items at the cell it names.
 */
struct NvimPopup
{
        bool shown = false;
        std::vector<NvimPopupItem> items;
        std::int64_t selected = -1; ///< the item chosen, -1 for none
        std::uint16_t row = 0;      ///< the cell it hangs from: the word's start
        std::uint16_t column = 0;
};

/**
 * @brief The command line, when attached with `ext_cmdline`: nvim draws
 * none, and a frontend shows what is typed after `:`, `/` or `?` (or an
 * `input()` prompt) as a line of its own.
 */
struct NvimCmdline
{
        bool shown = false;
        std::string text;        ///< what is typed so far (its highlights not kept)
        std::size_t cursor = 0;  ///< where in `text` the cursor is, in bytes
        std::string first;       ///< `:`, `/`, `?`, or empty for a prompt
        std::string prompt;      ///< an `input()`'s prompt, else empty
        std::int64_t indent = 0; ///< spaces before the text
        std::int64_t level = 0;  ///< 1, or more for one opened from another (Ctrl-R =)
};

/** @brief One message nvim shows (`msg_show`), as `ext_messages` sends it. */
struct NvimMessage
{
        /// What it is: `emsg` (an error), `wmsg` (a warning), `echo`,
        /// `return_prompt` (press Enter), `confirm`, ... or empty.
        std::string kind;
        std::string text; ///< its pieces joined (their highlights not kept); may hold "\n"
};

/**
 * @brief neovim's screen as `nvim --embed` draws it with `ext_linegrid`:
 * each `redraw` notification's events applied to rows of sq.term cells,
 * each cell's highlight resolved to its colours and attributes. Grid 1
 * only (no `ext_multigrid`). One thread, the UI's: the batches come to it.
 *
 * A cell whose highlight gives no colour says so (`CellFlags`), and is
 * drawn in `default_foreground` / `default_background`, which nvim may
 * change later (`default_colors_set`) without the cells being written
 * again.
 */
class NvimGrid final
{
    public:
        /**
         * @brief A `redraw` notification's params: its events, each
         * `[name, args, args, ...]`, applied in order. Events this grid does
         * not keep (`option_set`, `busy_start`, ...) are skipped; one of the
         * wrong shape is skipped too and counted (`skipped`).
         */
        void apply( const data::JsonValue &events );

        [[nodiscard]] std::uint16_t columns() const noexcept { return columns_; }
        [[nodiscard]] std::uint16_t rows() const noexcept { return rows_; }
        /** @brief Row `row`'s cells; empty past the last. */
        [[nodiscard]] std::span<const term::Cell> row( std::uint16_t row ) const noexcept;
        /** @brief Moves on each time row `row` changes: what a view keys its caches on. */
        [[nodiscard]] std::uint32_t version( std::uint16_t row ) const noexcept;

        [[nodiscard]] term::Cursor cursor() const noexcept { return cursor_; }
        [[nodiscard]] CursorShape cursor_shape() const noexcept { return shape_; }
        /** @brief How much of the cell a bar takes, 1 to 100 (a block: 100). */
        [[nodiscard]] std::uint8_t cursor_percentage() const noexcept { return percentage_; }
        /** @brief The mode's name, as nvim calls it (`normal`, `insert`, `visual`, `cmdline_normal`, ...). */
        [[nodiscard]] std::string_view mode() const noexcept { return mode_; }

        [[nodiscard]] term::Rgb default_foreground() const noexcept { return foreground_; }
        [[nodiscard]] term::Rgb default_background() const noexcept { return background_; }

        /**
         * @brief The tab pages, in order, when attached with `ext_tabline`
         * (`tabline_update`): nvim draws no tab line of its own then, and a
         * frontend shows these. Empty before the first, and without it.
         */
        [[nodiscard]] std::span<const NvimTab> tabs() const noexcept { return tabs_; }
        /** @brief The current tab page's handle (one of `tabs()`'), 0 before any. */
        [[nodiscard]] std::int64_t current_tab() const noexcept { return current_tab_; }
        /** @brief Moves on each time the tabs or the current one change. */
        [[nodiscard]] std::uint32_t tabs_version() const noexcept { return tabs_version_; }

        /** @brief The completion menu (`ext_popupmenu`); not `shown` without it. */
        [[nodiscard]] const NvimPopup &popup() const noexcept { return popup_; }
        /** @brief Moves on each time the menu, its items or its choice change. */
        [[nodiscard]] std::uint32_t popup_version() const noexcept { return popup_version_; }

        /** @brief The command line (`ext_cmdline`), the innermost; not `shown` without it. */
        [[nodiscard]] const NvimCmdline &cmdline() const noexcept { return cmdline_; }
        /** @brief Moves on each time the command line, its text or its cursor change. */
        [[nodiscard]] std::uint32_t cmdline_version() const noexcept { return cmdline_version_; }

        /**
         * @brief The messages shown now (`ext_messages`), oldest first: nvim
         * keeps no room for them and clears them itself (`msg_clear`). The
         * 20 newest at most. `:messages` shows the history in their place
         * (`msg_history_show`), each entry one of them.
         */
        [[nodiscard]] std::span<const NvimMessage> messages() const noexcept { return messages_; }
        /** @brief `showmode`'s (`-- INSERT --`, `recording @q`), empty when none. */
        [[nodiscard]] std::string_view showmode() const noexcept { return showmode_; }
        /** @brief `showcmd`'s: a command being typed (`2d`), empty when none. */
        [[nodiscard]] std::string_view showcmd() const noexcept { return showcmd_; }
        /** @brief `ruler`'s, where no status line has it, empty when none. */
        [[nodiscard]] std::string_view ruler() const noexcept { return ruler_; }
        /** @brief Moves on each time any of the four change. */
        [[nodiscard]] std::uint32_t messages_version() const noexcept { return messages_version_; }

        /**
         * @brief Keep the cells (on by default), or only the rest: an app that
         * draws nvim's text itself (sq.code's NvimMode) needs no cells, so
         * none are stored and `grid_line` and `grid_scroll` only check their
         * shape. `rows()`, `columns()` and the cursor are kept either way;
         * `row()` is empty and `version()` 0 without cells. Turning them on
         * again takes effect at the next `grid_resize`.
         */
        void keep_cells( bool keep ) noexcept;
        [[nodiscard]] bool keeps_cells() const noexcept { return keep_cells_; }

        /** @brief Whether a `flush` came since the last take: the screen is whole, to be drawn. */
        [[nodiscard]] bool take_flush() noexcept { return std::exchange( flushed_, false ); }
        /** @brief Events of a shape this grid does not read: a sign the peer is not nvim's UI protocol. */
        [[nodiscard]] std::size_t skipped() const noexcept { return skipped_; }

    private:
        /// A highlight as `hl_attr_define` gives it: colours when it has them.
        struct Highlight
        {
                std::optional<term::Rgb> foreground;
                std::optional<term::Rgb> background;
                term::CellAttributes attributes{};
        };
        /// A mode's cursor (`mode_info_set`), by its index.
        struct ModeCursor
        {
                CursorShape shape = CursorShape::block;
                std::uint8_t percentage = 100;
                std::string name;
        };

        void resize( std::uint16_t columns, std::uint16_t rows );
        void line( const data::JsonValue::Array &args );
        void scroll( const data::JsonValue::Array &args );
        void define( const data::JsonValue::Array &args );
        void modes( const data::JsonValue::Array &args );
        [[nodiscard]] bool tabline( const data::JsonValue::Array &args );
        [[nodiscard]] bool popup_show( const data::JsonValue::Array &args );
        [[nodiscard]] bool cmdline_show( const data::JsonValue::Array &args );
        [[nodiscard]] bool message_show( const data::JsonValue::Array &args );
        [[nodiscard]] bool message_history( const data::JsonValue::Array &args );
        [[nodiscard]] bool message_line( const data::JsonValue::Array &args, std::string &into );
        void touch( std::uint16_t row ) noexcept;
        [[nodiscard]] term::Cell blank() const noexcept;
        [[nodiscard]] term::Cell cell_of( char32_t code, std::uint64_t highlight ) const;

        std::uint16_t columns_ = 0;
        std::uint16_t rows_ = 0;
        std::vector<term::Cell> cells_;
        std::vector<std::uint32_t> versions_;
        std::uint32_t next_version_ = 1;
        std::unordered_map<std::uint64_t, Highlight> highlights_;
        std::vector<ModeCursor> mode_cursors_;
        term::Cursor cursor_{};
        CursorShape shape_ = CursorShape::block;
        std::uint8_t percentage_ = 100;
        std::string mode_;
        term::Rgb foreground_{ 0xE0, 0xE0, 0xE0 };
        term::Rgb background_{ 0x10, 0x10, 0x10 };
        std::vector<NvimTab> tabs_;
        std::int64_t current_tab_ = 0;
        std::uint32_t tabs_version_ = 0;
        NvimPopup popup_;
        std::uint32_t popup_version_ = 0;
        NvimCmdline cmdline_;
        std::uint32_t cmdline_version_ = 0;
        std::vector<NvimMessage> messages_;
        std::string showmode_;
        std::string showcmd_;
        std::string ruler_;
        std::uint32_t messages_version_ = 0;
        std::size_t skipped_ = 0;
        bool flushed_ = false;
        bool keep_cells_ = true;
};

} // namespace sq::nvim
