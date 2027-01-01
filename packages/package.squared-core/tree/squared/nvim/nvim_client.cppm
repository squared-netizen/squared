export module sq.nvim:nvim_client;

export import :nvim_grid;
export import sq.data;
export import sq.term;
import std;

export namespace sq::nvim
{

/** @brief What a UI draws itself instead of nvim (`nvim_ui_attach`'s `ext_` options). */
struct UiOptions
{
        /// The tab pages as `NvimGrid::tabs()`, nvim's own tab line not drawn.
        bool tabline = false;
        /// The completion menu as `NvimGrid::popup()`, nvim's own not drawn.
        bool popupmenu = false;
        /// The command line as `NvimGrid::cmdline()`, nvim's own not drawn.
        bool cmdline = false;
        /// The messages as `NvimGrid::messages()` (`ext_messages`): nvim
        /// keeps no room for them, and the command line is the UI's too.
        bool messages = false;
};

/**
 * @brief `nvim --embed`, driven: the process on pipes (sq.term's
 * PipedProcess), msgpack-RPC on them (sq.data's MsgpackRpc), and the
 * screen its `redraw` notifications draw (NvimGrid).
 *
 * Two threads of its own move the bytes: one reads nvim's stdout and
 * stderr, one writes its stdin. Everything else is the UI thread's, and
 * nothing on it waits on nvim: `request` and `notify` queue bytes for the
 * writer, `poll` takes what the reader brought and applies it.
 */
class NvimClient final
{
    public:
        /** How nvim is started: `program --embed` and the arguments after it. */
        struct Options
        {
                std::string program = "nvim";
                std::vector<std::string> arguments;   ///< after --embed (`--clean`, a file)
                std::vector<std::string> environment; ///< `NAME=value`; empty: this process's
                std::string directory;                ///< where it starts; empty: here
        };

        NvimClient() = default;
        NvimClient( const NvimClient & ) = delete;
        NvimClient &operator=( const NvimClient & ) = delete;
        ~NvimClient();

        /**
         * Starts nvim; true when it did, else why not (sq.term's `PtyError`:
         * `already_running`, or the step of starting that failed and its errno).
         */
        [[nodiscard]] term::PtyResult start( const Options &options );

        /**
         * @brief Attach as its UI, `columns` by `rows` (`ext_linegrid`, RGB
         * colours, and what `options` asks for): its redraws come to `grid`.
         * Returns the request's id.
         */
        std::uint32_t attach( std::uint16_t columns, std::uint16_t rows, UiOptions options = {} );
        /** The UI's new size (`nvim_ui_try_resize`). */
        void resize( std::uint16_t columns, std::uint16_t rows );
        /** Keys as nvim reads them (`nvim_input`: `ihello<Esc>`, `<C-w>`). */
        void input( std::string_view keys );
        /**
         * @brief A touch or a wheel as nvim reads it (`nvim_input_mouse`):
         * `button` "left", "right", "middle" or "wheel"; `action` "press",
         * "drag" or "release", a wheel's "up", "down", "left" or "right";
         * `modifier` "" or nvim's ("C", "S-A"); at a cell of the grid.
         */
        void input_mouse( std::string_view button, std::string_view action,
                          std::string_view modifier, std::uint16_t row, std::uint16_t column );

        /**
         * @brief A completion chosen from the menu (`nvim_select_popupmenu_item`):
         * `item` from 0 (-1: none, the text typed back); put in the text, or
         * only marked; the menu closed, or left open.
         */
        void select_popup_item( std::int64_t item, bool insert, bool finish );

        /** A request (its id), or a notification: queued for the writer. */
        std::uint32_t request( std::string_view method, data::JsonValue::Array params );
        void notify( std::string_view method, data::JsonValue::Array params );
        /** The answer to a request nvim sent (`rpcrequest`). */
        void respond( std::uint32_t id, data::JsonValue error, data::JsonValue result );

        /**
         * @brief What the reader brought since the last poll: `redraw`s
         * applied to `grid`, everything else returned (responses, other
         * notifications, nvim's own requests), oldest first.
         */
        [[nodiscard]] std::vector<data::RpcMessage> poll();

        [[nodiscard]] NvimGrid &grid() noexcept { return grid_; }
        [[nodiscard]] const NvimGrid &grid() const noexcept { return grid_; }

        /** nvim is running: started, not ended, its pipes whole. */
        [[nodiscard]] bool running() noexcept;
        /** How it ended, once it has. */
        [[nodiscard]] std::optional<term::ProcessExit> exit_status() noexcept;
        /** What it wrote to stderr since the last take. */
        [[nodiscard]] std::string take_errors();
        /** The stream broke (bytes that are not msgpack-RPC): its words, else empty. */
        [[nodiscard]] const std::string &broken() const noexcept { return broken_; }

        /** Ends nvim (its stdin closed, then signals) and the threads. */
        void stop() noexcept;

    private:
        void read_loop();
        void write_loop();
        void queue();

        term::PipedProcess process_;
        data::MsgpackRpc rpc_;
        NvimGrid grid_;
        std::string broken_;

        std::mutex mutex_;
        std::condition_variable wake_;
        std::string inbox_;  ///< read, not yet polled
        std::string errors_; ///< stderr, not yet taken
        std::string outbox_; ///< queued, not yet written
        bool stopping_ = false;
        bool ended_ = false; ///< the reader saw stdout end
        /// When `running` first saw one of the two: its exit, its output's end.
        std::optional<std::chrono::steady_clock::time_point> exit_seen_;
        std::thread reader_;
        std::thread writer_;
};

} // namespace sq::nvim
