export module sq.gui:layout_book;

export import :layout;
export import :layout_file;
import sq.data;
import std;

export namespace sq::gui
{

/**
 * @brief Where a workspace keeps `names.json` and `layouts/`: `sq/`, or its
 * app's folder (`sq_app/`) in the older shape.
 */
[[nodiscard]] std::filesystem::path layouts_home( const std::filesystem::path &workspace );

/**
 * @brief A dotted name as the C++ name the build writes for it (a dot
 * becomes an underscore); empty when it cannot be one, with `why` saying why
 * (a digit first, `__` or `_` first, a C++ keyword, or a name the build's
 * own files use).
 */
[[nodiscard]] std::string layout_identifier( std::string_view name, std::string &why );

/**
 * @brief One node of a layout file: its path as the build names it
 * (`rows[1][0]`, `rows[3][0].rows[0][1]`, `.node` in a scroll, `.nodes[i]`
 * in a stack, `.row` in a list), its depth, and its JSON.
 */
struct LayoutVisit final
{
        std::string path;
        int depth = 0;
        const data::JsonValue *node = nullptr;
};

/** @brief Every node of a layout file, in the file's order. */
[[nodiscard]] std::vector<LayoutVisit> layout_visits( const data::JsonValue &root );

/** @brief Node `node`'s path in a compiled layout, as `layout_visits` names it; empty for no such node. */
[[nodiscard]] std::string layout_path( const Layout &layout, std::size_t node );

/** @brief The node holding `node` (a table, scroll, stack or list); none when the layout's own rows do. */
[[nodiscard]] std::optional<std::size_t> layout_parent( const Layout &layout, std::size_t node );

/**
 * @brief A button's tap, read from its file: the layout it is in, its first
 * word (push, replace, open, close, back, quit, do, set), the screen or pane
 * it names (push, replace and open; empty otherwise) and where it is
 * (`rows[1][0].tap`).
 */
struct LayoutTap final
{
        std::string from;
        std::string verb;
        std::string target;
        std::string path;
};

/** @brief Whether a tap's first word goes to another layout: push, replace or open. */
[[nodiscard]] bool navigates( std::string_view verb ) noexcept;

/**
 * @brief Where an app's C++ pushes its first screen: the first
 * `push(layouts::NAME)` in `squared_main`'s body, under `sources` (its
 * `.cpp` files, sorted). `at` is the name's first byte in `text`, the
 * file's words; `line` counts from 1.
 */
struct LayoutLanding final
{
        std::filesystem::path file;
        std::string text;
        std::size_t at = 0;
        std::string name;
        std::size_t line = 1;
};

/** @brief The landing, or why there is none (no `squared_main`, or it pushes no layout). */
[[nodiscard]] std::expected<LayoutLanding, std::string>
find_landing( const std::filesystem::path &sources );

/**
 * @brief A layout compiled into storage of its own, so it outlives the book's
 * next compile: what the build writes out, and what a viewer keeps.
 */
struct LayoutTable final
{
        std::string name;
        std::string identifier; ///< `name` as the build's C++ names it
        LayoutKind kind = LayoutKind::screen;
        PaneShape pane{};
        std::vector<LayoutNode> nodes;
        std::string text;
        std::vector<float> numbers;
        std::vector<NodeExtra> extras;
        std::vector<ClassRule> rules;

        /** @brief A view of it; valid while it lives and is not changed. */
        [[nodiscard]] Layout layout() const noexcept;
};

/**
 * @brief An app's layouts, read as the build reads them: `names.json`, every
 * file in `layouts/` (its kind first, so each knows where the others may
 * go), each compiled and checked, with the build's problems word for word.
 * One reader for the build (sqgui-gen), sqgui and sqIDE's editor.
 *
 * ```cpp
 * sq::gui::LayoutBook book;
 * book.read( sq::gui::LayoutBook::place_of( workspace ) );
 * for( std::size_t i : book.flow() ) {
 *     if( const auto layout = book.compile( i ) ) { ... }
 * }
 * ```
 *
 * A compile writes into the book's storage, sized to the layout it writes
 * (a few hundred nodes take a few kilobytes), so the `Layout` it gives
 * points into the book until the next compile or read.
 */
class LayoutBook final
{
    public:
        /** @brief Where its files are; an empty path is none. */
        struct Place final
        {
                std::filesystem::path names;   ///< names.json
                std::filesystem::path layouts; ///< the folder of layout files
                std::filesystem::path sources; ///< the app's C++ (src/), for the landing
        };

        /** @brief A workspace's place: `layouts_home`'s names.json (when there is one), layouts/ and src/. */
        [[nodiscard]] static Place place_of( const std::filesystem::path &workspace );

        /** @brief Read every file at `place`; what was read before is gone. */
        void read( const Place &place );

        [[nodiscard]] const Place &place() const noexcept { return place_; }
        [[nodiscard]] std::size_t size() const noexcept { return files_.size(); }
        [[nodiscard]] const std::string &name( std::size_t i ) const { return files_[i].name; }
        [[nodiscard]] const std::string &identifier( std::size_t i ) const
        {
            return files_[i].identifier;
        }
        /** @brief File `i`'s kind: a screen, pushed, or a pane, opened over one. */
        [[nodiscard]] LayoutKind kind( std::size_t i ) const { return files_[i].kind; }
        /** @brief File `i` as JSON, as it was read. */
        [[nodiscard]] const data::JsonValue &root( std::size_t i ) const { return files_[i].root; }
        [[nodiscard]] std::optional<std::size_t> index_of( std::string_view name ) const noexcept;

        /**
         * @brief File `i` as `text` from now on, in place of what was read:
         * an editor's edit, before it is in the file (1.75.0). Only that file
         * is read again; its kind too, so the others' taps know it.
         * @return False when `text` is not a layout file as far as its kind:
         * nothing changes, and `problems()` says why.
         */
        [[nodiscard]] bool replace( std::size_t i, std::string_view text );

        /** @brief names.json, read: what a bind and a tap may name. */
        [[nodiscard]] const NameSchema &schema() const noexcept { return schema_; }
        /** @brief Each address's C++ name, as `schema().names` orders them; empty where it has none. */
        [[nodiscard]] const std::vector<std::string> &key_identifiers() const noexcept
        {
            return keys_;
        }
        /** @brief names.json was named but could not be opened (not one of its problems: say so). */
        [[nodiscard]] bool names_unreadable() const noexcept { return names_unreadable_; }
        /** @brief Every layout read, with its kind: what a tap may push or open. */
        [[nodiscard]] const std::vector<LayoutTarget> &targets() const noexcept { return targets_; }

        /** @brief The screen squared_main pushes first; empty when it pushes none (or a C++ screen). */
        [[nodiscard]] const std::string &landing() const noexcept { return landing_; }
        /** @brief Every tap in file `i`, in the file's order. */
        [[nodiscard]] std::vector<LayoutTap> taps( std::size_t i ) const;
        /** @brief File `i`'s taps that go to another layout, each verb and target once. */
        [[nodiscard]] std::vector<LayoutTap> exits( std::size_t i ) const;
        /** @brief Every file's taps, file by file. */
        [[nodiscard]] std::vector<LayoutTap> taps() const;
        /** @brief The files in the flow's order: the landing, then what each one's taps reach, breadth first; then the rest. */
        [[nodiscard]] std::vector<std::size_t> flow() const;

        /**
         * @brief Layout `i`, compiled and checked into the book's storage, or
         * nothing with the reasons in `problems()`. Valid until the next
         * compile or read.
         */
        [[nodiscard]] std::optional<Layout> compile( std::size_t i );
        /** @brief Every layout that compiles, each in storage of its own; the others' reasons added to `problems()`. */
        [[nodiscard]] std::vector<LayoutTable> compile_all();

        /** @brief What reading found wrong, in the build's words (`file: where: what`). */
        [[nodiscard]] const FileProblems &read_problems() const noexcept { return read_problems_; }
        /** @brief Reading's problems, then the last compile's. */
        [[nodiscard]] const FileProblems &problems() const noexcept { return problems_; }

        /** @brief The nodes the book's storage holds now (it grows to the largest layout compiled). */
        [[nodiscard]] std::size_t storage_nodes() const noexcept { return nodes_.size(); }

    private:
        struct File
        {
                std::string name;
                std::string identifier;
                LayoutKind kind = LayoutKind::screen;
                data::JsonValue root;
        };

        void read_names();
        void read_layouts();
        /// File `i` into the storage, grown until it fits; appends to `problems`.
        [[nodiscard]] std::optional<Layout> write( std::size_t i, FileProblems &problems );

        Place place_;
        std::vector<File> files_;
        std::string landing_;
        NameSchema schema_;
        std::vector<std::string> keys_;
        bool names_unreadable_ = false;
        std::vector<LayoutTarget> targets_;
        FileProblems read_problems_;
        FileProblems problems_;
        std::vector<LayoutNode> nodes_;
        std::vector<char> text_;
        std::vector<float> numbers_;
        std::vector<NodeExtra> extras_;
        std::vector<ClassRule> rules_;
};

} // namespace sq::gui
