export module sq.code:nvim_mode;

export import :code_view;
export import :edit_text;
import sq.app;
import sq.gui;
import sq.nvim;
import sq.term;
import std;

export namespace sq::code
{

/**
 * @brief Vim mode: a CodeView's text edited by neovim, over its RPC channel
 * (msgpack-RPC on pipes, sq.nvim's NvimClient: threads of its own move the
 * bytes). The view shows; nvim owns the buffer, its modes, its undo and its
 * writes. Keys, typed text and taps go to nvim (it is the view's KeySink);
 * nvim tells, through Lua it is given at the start:
 *
 *   sq_lines   a buffer's lines changed (its on_lines): the same lines
 *              replaced in the EditText (replace_lines), so a file of any
 *              size is never sent whole, only what changes;
 *   sq_cursor  the cursor, the mode, and visual mode's other end;
 *   sq_written a buffer written (the text is as its file);
 *   sq_buffer  another buffer shown (`:e`, a tag jump): its file, for the
 *              app to open and `follow`. A buffer with no file (a quickfix
 *              or location list, :new, a terminal, a folder) is named
 *              nvim://<its number>, with a title: the app shows it as a tab
 *              of its own, its lines sent whole once it is followed;
 *   sq_gone    a buffer with no file wiped, for the app to close its tab;
 *   sq_command one of the app's own commands run (`define_commands`);
 *   sq_folds   the closed folds of the buffer shown, each as its first line
 *              and the lines after it, outermost only (`foldclosed`): the
 *              view hides those (CodeView::tell_folds), so j, za and zj
 *              move over what is on screen. Told when they change, looked
 *              for again in full only after a z or ':' key, an edit with
 *              folds that are not manual, or a fold option set; otherwise
 *              only those told are checked, so a key costs nothing when
 *              there are none.
 *
 * The view's depth (CodeView::set_depth) becomes nvim's folds: the runs it
 * hides made manual folds, closed, in place of the window's others (`zE`),
 * when the depth changes or another buffer is shown at a depth. All lines
 * removes them. A tap on a fold's marker opens it in nvim (`:foldopen`).
 *
 * The app's command line is nvim's: `complete` asks what a line completes
 * to and `run` runs it, as ':' would.
 *
 * Lines and writes of a buffer not shown (`:wall`, `:bufdo`, a rename
 * across files) go to the text `set_text_for` finds for its file, so every
 * open file stays as nvim has it, not only the one shown.
 *
 * The UI is attached with ext_cmdline, ext_messages and ext_popupmenu, so
 * `grid()` has the command line, the messages and completion for the app
 * to draw; its cells are not drawn, so none are kept. nvim's screen is the
 * view's rows and columns, one window having all of it: no splits, as each
 * buffer is a tab of the app's (a command that opens a window, :help,
 * :split, :copen, has it alone, and :q shows the buffer before, telling the
 * one left gone), and the page keys (Ctrl-D, Ctrl-F, H, M, L)
 * move as far as the view shows. The view follows nvim's top line as it
 * scrolls (zt, Ctrl-E), and a touch scroll of the view, once let go,
 * scrolls nvim's window too, its cursor brought inside as a wheel would.
 *
 * Another editor (or one of the app's own) is another KeySink: the view
 * does not know which.
 */
/**
 * @brief `line` (an Ex command line) with `match`, one of what
 * `NvimMode::complete` gave for it, in place of the part it completes: the
 * longest end of `line` that `match` begins with (ignoring ASCII case), else
 * what follows the last space, '=', '&', ':', ',', '|' or '!'.
 */
[[nodiscard]] std::string completed_line( std::string_view line, std::string_view match );

/**
 * @brief One of the app's commands as nvim's (`define_commands`): its name,
 * and whether it takes arguments, the first completing from `first`, the
 * rest as file names (`:SqRefactor module old new`).
 */
struct NvimCommand
{
        std::string name;
        bool takes_args = false;
        std::vector<std::string> first{};
};

/** @brief One of the app's commands, run in nvim: its name and its arguments as typed. */
struct NvimCommandRun
{
        std::string name;
        std::string args{};

        friend bool operator==( const NvimCommandRun &, const NvimCommandRun & ) = default;
};

class NvimMode final : public KeySink
{
    public:
        struct Options
        {
                std::string program = "nvim";
                std::vector<std::string> arguments;
                std::vector<std::string> environment;
                std::string directory;
                /// The file to edit (as the EditText was opened from it).
                std::string path;
        };

        NvimMode() = default;
        ~NvimMode() override;
        NvimMode( const NvimMode & ) = delete;
        NvimMode &operator=( const NvimMode & ) = delete;
        NvimMode( NvimMode && ) = delete;
        NvimMode &operator=( NvimMode && ) = delete;

        /**
         * @brief nvim started on `options.path`, mirrored into `text`: true when
         * it did, else why not (`NvimClient::start`'s `PtyError`).
         */
        [[nodiscard]] term::PtyResult start( const Options &options, EditText &text );
        [[nodiscard]] bool running() noexcept { return nvim_.running(); }
        void stop() noexcept { nvim_.stop(); }

        /** @brief Mirror nvim's buffer `path` into `text` from now on (after `switched`). */
        void follow( std::string path, EditText &text );
        /**
         * @brief The app's open text for `path`, or null when the file is not
         * open: asked as news of a buffer not shown comes, so nothing is kept
         * that a closed file could leave dangling.
         */
        using TextFor = EditText *( * )( void *context, std::string_view path ) noexcept;
        /** @brief Where news of buffers not shown goes (none, when not set). */
        void set_text_for( TextFor find, void *context ) noexcept
        {
            text_for_ = find;
            text_for_context_ = context;
        }
        /** @brief nvim's news, handled: lines into the text, the cursor into `view`. Each frame. */
        void poll( CodeView &view );
        /** @brief A buffer nvim shows: its file (or nvim://<number>) and a title. */
        struct Shown
        {
                std::string path;
                /// For a buffer with no file: "Quickfix list", "Terminal",
                /// "[No Name]", a folder's name and '/'.
                std::string title;
        };
        /** @brief nvim shows another buffer: which, once. */
        [[nodiscard]] std::optional<Shown> switched() noexcept
        {
            return std::exchange( switched_, {} );
        }
        /**
         * @brief nvim shows `path`'s buffer (a file, edited; or
         * nvim://<number>), as the app's tab does: its error in nvim's
         * messages.
         */
        void show( std::string_view path );
        /** @brief Buffers wiped (with no file) or left with :q since the last call: their tabs close. */
        [[nodiscard]] std::vector<std::string> take_gone() noexcept
        {
            return std::exchange( gone_, {} );
        }
        /** @brief `path`'s buffer number when it names a buffer with no file (nvim://<number>). */
        [[nodiscard]] static std::optional<std::int64_t>
        buffer_number( std::string_view path ) noexcept;
        /** @brief Whether `path` names a buffer with no file: nothing on the disk to read or write. */
        [[nodiscard]] static bool no_file( std::string_view path ) noexcept
        {
            return buffer_number( path ).has_value();
        }
        /** @brief An Ex command (`w`, `e other.cpp`). */
        void command( std::string_view command );
        /**
         * @brief The shown buffer written when it has edits (`:update`). One
         * with no file yet (`:enew`, `[No Name]`) asks for a path on nvim's
         * command line, nvim's folder offered, and is written there
         * (`:saveas`). A write that fails says why in nvim's messages.
         */
        void save();
        /**
         * @brief Lua run in nvim (`nvim_exec_lua`, no arguments): what it
         * returns comes to `answer` with the id given here. The app's way to
         * ask nvim's plugins (sqIDE: nvim-sqide's actions).
         */
        std::uint32_t evaluate( std::string_view code );
        /**
         * @brief What the last command printed when it took more than a line
         * (`:ls`, `:registers`, `:messages`, `:!make`, an error with its
         * traceback), its messages joined: for the app to show whole, as the
         * status line cannot. nvim's press-Enter prompt after it is answered
         * here (<Esc>, which moves nothing), so nvim never waits on it.
         */
        [[nodiscard]] std::string_view output() const noexcept { return output_; }
        /** @brief Moves on each time `output` changes. */
        [[nodiscard]] std::uint32_t output_version() const noexcept { return output_version_; }
        /** @brief `evaluate`, with `arguments` as the Lua's `...`. */
        std::uint32_t evaluate( std::string_view code, data::JsonValue::Array arguments );
        /**
         * @brief What `line` (an Ex command line, without its ':') completes
         * to, as Tab would complete it there (`getcompletion(line,
         * 'cmdline')`): `answer` gives an array of strings, each to put in
         * with `completed_line`.
         */
        std::uint32_t complete( std::string_view line );
        /**
         * @brief `line` run as if typed after ':' in Normal mode: its messages
         * show (the grid's), and it goes into the command history.
         */
        void run( std::string_view line );
        /**
         * @brief The app's own commands as Ex commands (each name starting
         * with a capital, as nvim's user commands must): run in nvim
         * (`:SqBuild`, `:SqRefactor module a b`), each is told back for
         * `take_commands`, with its arguments. Kept, and given again to an
         * nvim started anew; a later call replaces them.
         */
        void define_commands( std::vector<NvimCommand> commands );
        /** @brief The app's commands run in nvim since the last call, oldest first. */
        [[nodiscard]] std::vector<NvimCommandRun> take_commands() noexcept
        {
            return std::exchange( commanded_, {} );
        }
        /**
         * @brief The files nvim wrote since the last call (`:w`, `:wall`, a
         * close that saves), oldest first: as on the disk now, so an app
         * takes their disk stamps afresh. Only nvim's own writes: an edit
         * undone back to the file's text is not one.
         */
        [[nodiscard]] std::vector<std::string> take_written() noexcept
        {
            return std::exchange( written_, {} );
        }
        /**
         * @brief The buffers of `paths` (absolute) closed in nvim, so a file
         * opened again is the disk's and a closed one holds no memory: each
         * written first when `save` and it has edits, then wiped. One that
         * cannot be written stays, nvim's error in its messages. The one
         * shown gives way to an empty buffer first.
         * @return When `save`, `evaluate`'s id: `answer` gives the array of
         * the paths whose buffers stayed (empty when all closed). Else 0:
         * every buffer goes, and nothing is answered.
         */
        std::uint32_t close_buffers( const std::vector<std::string> &paths, bool save );
        /**
         * @brief The buffer of `from` (absolute), or each under it when it is
         * a folder, now `to`'s: the file was moved on the disk already. Its
         * edits are kept (still unsaved), and `:w` writes the new file (a
         * buffer only renamed would refuse, the file being another). Its undo
         * history goes. A window showing it shows the new one.
         */
        void rename_buffers( std::string_view from, std::string_view to );
        /**
         * @brief What `evaluate`'s `id` returned, once it came: taken, so a
         * second call gives nothing. Null when the Lua failed.
         */
        [[nodiscard]] std::optional<data::JsonValue> answer( std::uint32_t id );

        [[nodiscard]] const nvim::NvimGrid &grid() const noexcept { return nvim_.grid(); }
        [[nodiscard]] nvim::NvimClient &client() noexcept { return nvim_; }

        bool key( app::Key key, app::KeyModifiers modifiers ) override;
        bool text( std::string_view text, app::KeyModifiers modifiers ) override;
        void tapped( gui::TextPosition at ) override;
        /** @brief Whether nvim's buffer is typed into: not help, a quickfix
         * list or another 'nomodifiable' one (a link or an entry tapped
         * there brings no keyboard). */
        [[nodiscard]] bool keyboard_on_tap() const noexcept override { return typed_; }
        /** @brief nvim's own delete of the visual selection (`gvd`, from normal
         * mode): into its registers, one undo step. */
        bool cut() override;
        /** @brief A touch selection as nvim's visual mode (charwise, `gv` over
         * marks set to it), so `cut` and a paste take it; `from == to`:
         * normal mode, the cursor there. */
        void selected( gui::TextPosition from, gui::TextPosition to ) override;
        /** @brief nvim's fold after `head` opened (`:foldopen`, one level). */
        bool fold_opened( std::size_t head ) override;

        /** @brief The Lua that makes nvim tell (sq_lines, sq_cursor, sq_written, sq_buffer). */
        [[nodiscard]] static std::string_view telling() noexcept;

    private:
        nvim::NvimClient nvim_;
        EditText *text_ = nullptr;
        std::string path_;
        TextFor text_for_ = nullptr;
        void *text_for_context_ = nullptr;
        /** @brief The text mirroring buffer `name`: the shown one's, else the app's, else null. */
        [[nodiscard]] EditText *text_of( std::string_view name ) const noexcept;
        std::optional<Shown> switched_;
        /// The grid's messages as last looked at; what they printed in more
        /// than a line (`output`).
        std::uint32_t messages_seen_ = 0;
        std::string output_;
        std::uint32_t output_version_ = 0;
        /** @brief A print of more than a line kept as `output`; a press-Enter prompt answered. */
        void take_output();
        /// Buffers with no file wiped, or left with :q, since `take_gone`.
        std::vector<std::string> gone_;
        /// Asked for our channel's id; the Lua sent once it came.
        std::uint32_t channel_asked_ = 0;
        bool attached_ = false;
        /// Our channel's id, as nvim gave it (null until it came).
        data::JsonValue channel_;
        /// `define_commands`' commands, and the app's commands run since taken.
        std::vector<NvimCommand> commands_;
        std::vector<NvimCommandRun> commanded_;
        /// The files nvim wrote since `take_written`.
        std::vector<std::string> written_;
        /// nvim's screen as last sized (`fit`), and its window's top line as
        /// last told or sent (none: not known yet, for the buffer followed).
        std::uint16_t columns_ = 0;
        std::uint16_t rows_ = 0;
        std::optional<std::size_t> top_;
        /// The current buffer is typed into (sq_cursor's last).
        bool typed_ = true;
        /** @brief nvim's screen the view's size; a touch scroll of the view sent as nvim's. */
        void fit( CodeView &view );
        /** @brief `commands_` given to nvim (once attached). */
        void send_commands();
        /// `evaluate`'s ids not answered yet; answers come, kept until taken.
        std::vector<std::uint32_t> evaluating_;
        std::vector<std::pair<std::uint32_t, data::JsonValue>> answers_;
        /// The closed folds last told (sq_folds) and whose buffer they are;
        /// what the view was last told, for which buffer.
        std::string folds_key_;
        std::vector<CodeView::Fold> folds_;
        std::uint32_t folds_version_ = 0;
        std::uint32_t folds_told_version_ = 0;
        std::string folds_told_path_;
        /// The view's depth as last made nvim's folds, and for which buffer.
        std::size_t depth_sent_ = CodeView::all_depths;
        std::string depth_path_;
        /** @brief The view told nvim's folds; its depth made nvim's when it changed. */
        void sync_folds( CodeView &view );
};

} // namespace sq::code
