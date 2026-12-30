// sq::FilesView: squared's one file widget, sqFiles (docs/plans/
// search-and-files.md, Sprint 2). The file dialog shows it in a pane, sqIDE's
// Files tab on a screen; any app shows it the same way.

export module sq.dialogs:files_view;

import std;
export import :file_filter;
export import :file_kind;
import sq.gui;
import sq.stage;
import sq.text;

export namespace sq
{

/** @brief A place the dialog offers as a button: a label and a folder. */
struct FilePlace final
{
        std::string label;
        std::string path;
};

/** @brief An icon by name (`"md-folder"`): a Stage's `icon_named`; null when none. */
using FileIcons = gui::DrawablePtr ( * )( void *context, std::string_view name );

/** @brief What a FilesView shows. */
struct FilesViewOptions final
{
        /// The folder at the top of the tree.
        std::string root;
        /// The places offered as buttons over the path; they also name a path
        /// (`App/journal/` for the app's files). Empty: no buttons, and paths
        /// from the root's own name.
        std::vector<FilePlace> places;
        /// The files shown, by ending (`.sq`), any case; empty: every file.
        std::vector<std::string> extensions;
        /// Names left out besides hidden ones (sqIDE's `build`).
        std::vector<std::string> skipped;
        /// Names that start with a dot.
        bool hidden = false;
        /// Folders only (the dialog choosing a folder).
        bool folders_only = false;
        /// Each card its name alone until chosen (no ls -l line): sqIDE's
        /// "Compact file list".
        bool compact = false;
        /// Folders open from the start (kept by an app across its views).
        std::vector<std::string> open;
        /// A chosen file's card's buttons, in order (sqIDE: Open, Copy path, Rename).
        std::vector<std::string> file_actions;
        /// A chosen folder's card's buttons.
        std::vector<std::string> folder_actions;
        /// The app's Stage: the cards' icons, the clipboard and what `acts`
        /// opens come from it.
        Stage *stage = nullptr;
        /// A file manager's own acts, done by the view: New file, New folder,
        /// Import, Copy path, Rename and Delete, on a menu where a card is
        /// held (or its More…, or the header's for the folder shown), and the
        /// first of them as the chosen card's buttons, after the app's own
        /// (`file_actions`, `folder_actions`). Needs `stage`.
        bool acts = false;
        /// It is in a dialog: `acts` has nothing that opens another (New
        /// file, Import), and its cards' only button is More….
        bool in_dialog = false;
        /// What New file offers besides Any file and Folder.
        std::vector<FileKind> kinds;
        /// Where the cards' icons come from (by a file's type), when not from
        /// `stage`; none of the two: no icons.
        FileIcons icons = nullptr;
        void *icons_context = nullptr;
};

/**
 * @brief squared's file widget (sqFiles): a tree of cards, a header that is
 * always there, and the search bar every squared app has.
 *
 * ```
 * [ App ] [ Shared ] [ Top ]          places (when there are any)
 * [ Up ] App / journal / 2026         where the top card is: it follows the
 *                                     scroll; each part goes to its folder
 * [ words, or match 'PEG'      ] [x]  the search bar (squared's one)
 * ┌───────────────────────────────┐
 * │ 📁 cartridges/               │   a card: its type's icon and name at the
 * │    drwx------  3 items  Dec 25│   left, ls -l's line under it
 * │   📄 one.sq ...              │   a folder's files under it, in from it
 * └───────────────────────────────┘
 * ```
 *
 * A tap on a folder's card opens or shuts it in place, and chooses it; a tap
 * on a file's card chooses it (its buttons and its path show), a tap on the
 * chosen file opens it (`set_on_open`). What a tap changes is never shown
 * inside the press, and **the card tapped stays where it was on the screen**:
 * what opens appears under it, what shuts goes from under it, and nothing
 * above it moves (docs/guidelines/gui.md, 6).
 *
 * A search looks in the folder at the top and every folder under it (at most
 * `max_entries` names read), and shows what it finds as a list of cards
 * with their folders; a folder found and tapped is shown in the tree. A line
 * may say what a file is besides its name (`ext:cpp size:>1M changed:7d`,
 * FileFilter). A path typed (`/`, or a place: `App/jour`) shows what it
 * leads to; a folder there, tapped, is gone to.
 *
 * RAM: cards exist only for open folders' entries (or a search's finds);
 * opening a folder reads that folder alone and makes its cards alone.
 */
class FilesView final : public gui::Widget
{
    public:
        static constexpr gui::ActorInterfaceId actor_interface_id = 0x46'49'4C'45U; // "FILE"
        /** @brief The most names a folder, or a search, reads. */
        static constexpr std::size_t max_entries = 2000;

        /** @brief A card chosen (a tap; null `path`: none): its path, and whether it is a folder. */
        using Chosen = void ( * )( void *context, FilesView &view, std::string_view path,
                                   bool folder ) noexcept;
        /** @brief The chosen file's card tapped again: open it. */
        using Open = void ( * )( void *context, FilesView &view, std::string_view path ) noexcept;
        /** @brief A button on the chosen card: its place in `file_actions` (or `folder_actions`). */
        using Action = void ( * )( void *context, FilesView &view, std::string_view path,
                                   std::size_t index ) noexcept;

        /** @brief A file or folder renamed or deleted here: its old path, and its new (empty: deleted). */
        using Moved = void ( * )( void *context, FilesView &view, std::string_view from,
                                  std::string_view to ) noexcept;

        explicit FilesView( FilesViewOptions options );
        ~FilesView() override;
        FilesView( const FilesView & ) = delete;
        FilesView &operator=( const FilesView & ) = delete;
        FilesView( FilesView && ) = delete;
        FilesView &operator=( FilesView && ) = delete;

        [[nodiscard]] void *actor_interface( gui::ActorInterfaceId id ) noexcept override
        {
            return id == actor_interface_id ? this : Widget::actor_interface( id );
        }
        [[nodiscard]] const void *
        actor_interface( gui::ActorInterfaceId id ) const noexcept override
        {
            return id == actor_interface_id ? this : Widget::actor_interface( id );
        }

        void set_on_choose( Chosen callback, void *context ) noexcept
        {
            on_choose_ = callback;
            choose_context_ = context;
        }
        /** @brief The tree's top moved (a place, Up): told its new folder. */
        void set_on_root( Open callback, void *context ) noexcept
        {
            on_root_ = callback;
            root_context_ = context;
        }
        void set_on_open( Open callback, void *context ) noexcept
        {
            on_open_ = callback;
            open_context_ = context;
        }
        void set_on_action( Action callback, void *context ) noexcept
        {
            on_action_ = callback;
            action_context_ = context;
        }

        /** @brief A file made here (New file): told its path, once it is shown and chosen. */
        void set_on_made( Open callback, void *context ) noexcept
        {
            on_made_ = callback;
            made_context_ = context;
        }
        /** @brief Something here renamed or deleted: an app with it open follows. */
        void set_on_moved( Moved callback, void *context ) noexcept
        {
            on_moved_ = callback;
            moved_context_ = context;
        }

        /**
         * @brief What `acts` offers for `path` (a file or a folder), its menu
         * opened at (`root_x`, `root_y`) on the screen: what holding its card
         * does.
         */
        void open_menu( std::string_view path, float root_x, float root_y );
        /** @brief New: the file dialog in create mode, in `folder`, with `kinds` (`acts`). */
        void ask_new( std::string_view folder );

        [[nodiscard]] const FilesViewOptions &options() const noexcept { return options_; }
        [[nodiscard]] const std::string &root() const noexcept { return root_; }
        /** @brief The tree from `path`, every folder shut, nothing chosen; false (kept) when it is no folder. */
        bool set_root( std::string_view path );
        /** @brief Up to the folder the root is in; false at the top. */
        bool up();
        /** @brief The tree from where it was before the last place, Up or path; false with none. */
        bool back();

        /** @brief A folder of the tree opened or shut, as a tap does (shown at the next act). */
        void toggle( std::string_view path );
        /** @brief Whether the folder `path` is open. */
        [[nodiscard]] bool is_open( std::string_view path ) const;
        /** @brief Every folder open now: what an app keeps for the next view. */
        [[nodiscard]] const std::set<std::string, std::less<>> &open_folders() const noexcept
        {
            return opened_;
        }
        /** @brief The card at `path` chosen, its folders opened down to it (at the next act). */
        void reveal( std::string_view path );
        /** @brief A card tapped, as a finger does: what `toggle`, choosing and opening do. */
        void tap( std::string_view path );
        /** @brief The chosen card's path; empty when none. */
        [[nodiscard]] const std::string &chosen() const noexcept { return chosen_; }
        [[nodiscard]] bool chosen_folder() const noexcept { return chosen_folder_; }
        /** @brief The chosen card's button `index` tapped (its card calls this). */
        void tap_action( std::size_t index );

        /** @brief The folders read again, the open ones kept open (a file made or gone). */
        void refresh();

        /**
         * @brief `path` from its place: `App/journal/2026/` (a folder ends in
         * `/`); from the root's own name when no place holds it; whole at
         * the top.
         */
        [[nodiscard]] std::string place_path( std::string_view path ) const;
        /** @brief The folder the header shows: the one the top card is in. */
        [[nodiscard]] const std::string &header_folder() const noexcept { return header_folder_; }
        /** @brief What the header's path says. */
        [[nodiscard]] std::string header_text() const;

        [[nodiscard]] gui::SearchBar &search() noexcept { return *search_; }
        /** @brief The card showing `path`, or null (a shut folder's files have none). */
        [[nodiscard]] gui::Card *card_of( std::string_view path ) const;
        /** @brief How many cards there are now. */
        [[nodiscard]] std::size_t card_count() const noexcept { return nodes_.size(); }
        /** @brief Why a folder shows nothing, or what it left out; empty when nothing went wrong. */
        [[nodiscard]] const std::string &problem() const noexcept { return problem_; }

        [[nodiscard]] gui::Size preferred_size( gui::Painter &painter,
                                                const gui::Skin &skin ) const override;
        [[nodiscard]] gui::Size minimum_size( gui::Painter &painter,
                                              const gui::Skin &skin ) const override;
        void layout( gui::Painter &painter, const gui::Skin &skin ) override;
        void act( double delta_seconds ) override;
        /** @brief Sees a finger held still on a card (`acts`): its menu, and no tap. */
        bool intercept_pointer( const gui::PointerEvent &event ) override;

    private:
        /// The menu, the sheets and the held finger of `acts` (file_acts.cpp).
        struct Acts;
        struct Node
        {
                gui::LinearLayout *slot = nullptr; ///< its card, then its folder's cards
                gui::Card *card = nullptr;
                gui::LinearLayout *inside = nullptr; ///< an open folder's cards; null when shut
                bool folder = false;
        };
        struct Entry
        {
                std::string name;
                bool folder = false;
        };

        /// `folder`'s entries as shown: folders first, by name in any case.
        [[nodiscard]] std::vector<Entry> read_folder( const std::string &folder );
        /// `folder`'s cards into `into`.
        void fill( const std::string &folder, gui::LinearLayout &into );
        /// `path`'s card in a slot of its own; a tree's folder's cards under it when it is open.
        [[nodiscard]] std::unique_ptr<gui::Widget> make_slot( const std::string &path, bool folder,
                                                              bool tree = true );
        void show_card( const std::string &path );
        void open_folder( const std::string &path, Node &node );
        void shut_folder( const std::string &path, Node &node );
        /// The tree made again from the root (the open folders kept, if under it).
        void rebuild();
        void run_search();
        /// What is typed names a place in the file system: the path it is, whole.
        [[nodiscard]] std::optional<std::string> typed_path() const;
        /// Everything the line asks for under the root, or at the path typed.
        void find_all();
        void choose( const std::string &path, bool folder );
        /// Keep the card at `path` where it is on the screen across the next layout.
        void anchor( const std::string &path );
        void show_header();
        [[nodiscard]] bool shown( const std::filesystem::directory_entry &entry ) const;
        /// The chosen card's buttons: the app's, then `acts`' own.
        [[nodiscard]] std::vector<std::string> card_buttons( bool folder ) const;
        /// Whether `path` may be renamed or deleted: not the top, nor a place.
        [[nodiscard]] bool may_change( std::string_view path ) const;
        void make_acts();
        void act_acts( double delta_seconds );
        void do_act( std::uint32_t id );
        void show_menu( std::unique_ptr<gui::ContextMenu> menu );
        /// A name asked for, for act `id` (New folder, Rename) on the menu's path.
        void ask_name( std::uint32_t id, std::string_view title, std::string start );
        void make_folder( const std::string &name );
        void rename( const std::string &name );
        static void menu_chosen( void *context, std::uint32_t id );
        static void name_given( void *context, gui::Sheet &sheet, std::uint32_t id );
        void tell_moved( const std::string &from, const std::string &to );
        /// What an act came to, on the search bar's quiet line; empty: its own hint again.
        void say( std::string said );

        FilesViewOptions options_;
        std::string root_;
        std::map<std::string, Node, std::less<>> nodes_;
        std::set<std::string, std::less<>> opened_;
        std::string chosen_;
        bool chosen_folder_ = false;
        std::string problem_;

        gui::LinearLayout *screen_ = nullptr;
        gui::LinearLayout *crumbs_ = nullptr;
        gui::SearchBar *search_ = nullptr;
        gui::ScrollPane *pane_ = nullptr;
        gui::LinearLayout *column_ = nullptr;
        gui::LinearLayout *tree_ = nullptr;
        gui::LinearLayout *found_ = nullptr;
        std::unique_ptr<gui::Actor> parked_; ///< the tree, while a search shows instead
        gui::Button *back_ = nullptr;
        std::string line_;       ///< the search bar's, as last read
        bool searching_ = false; ///< it asks for something: cards are finds, not the tree
        FileFilter filter_;
        text::Query query_;             ///< the line without its filters
        std::vector<std::string> past_; ///< the roots before this one, the last last
        std::vector<std::string> found_paths_;

        /// What a tap asked, done at the next act (never inside the press).
        std::string pending_tap_;
        std::string pending_reveal_;
        std::string pending_scroll_to_;
        bool pending_refresh_ = false;
        /// The card kept where it was, and where it was on the screen.
        std::string anchor_path_;
        float anchor_y_ = 0.0F;
        std::string header_folder_;

        Chosen on_choose_ = nullptr;
        void *choose_context_ = nullptr;
        Open on_open_ = nullptr;
        void *open_context_ = nullptr;
        Open on_root_ = nullptr;
        void *root_context_ = nullptr;
        Action on_action_ = nullptr;
        void *action_context_ = nullptr;
        Open on_made_ = nullptr;
        void *made_context_ = nullptr;
        Moved on_moved_ = nullptr;
        void *moved_context_ = nullptr;
        std::shared_ptr<Acts>
            acts_; ///< null without `acts`; shared only so Acts can stay unnamed here
};

/** @brief ls -l's line for `path`: its permissions, its size (a folder's: how many it holds), when it changed. */
[[nodiscard]] std::string file_listing( const std::filesystem::directory_entry &entry,
                                        bool folder );
/** @brief The icon name for a file's type, by its extension; a folder's, open or shut. */
[[nodiscard]] std::string_view file_icon_name( const std::filesystem::path &path, bool folder,
                                               bool open );

} // namespace sq
