export module sq.code:dap_client;

import :json_stream;
import sq.data;
import sq.term;
import std;

export namespace sq::code
{

/** @brief A breakpoint as the adapter took it: its line (0 first) and whether it could be set there. */
struct DapBreakpoint
{
        std::uint32_t line = 0;
        bool verified = false;
};

/** @brief One frame of the stopped thread's stack: innermost first. `path` is empty where there is no source. */
struct DapFrame
{
        std::int64_t id = 0;
        std::string name;
        std::string path;
        std::uint32_t line = 0; ///< 0 first, as the views count
};

/**
 * @brief A variable: its name, its value and type as the adapter says them,
 * and `children`, the reference that `expand` takes when it has members or
 * elements (0: none).
 */
struct DapVariable
{
        std::string name;
        std::string value;
        std::string type;
        std::int64_t children = 0;
};

/**
 * @brief A debug adapter (lldb-dap) driven over its stdin and stdout: the
 * Debug Adapter Protocol, in the Content-Length frames LSP uses (a
 * JsonStream), through sq.data's JSON.
 *
 * `start` launches the adapter and asks it to launch the program; the
 * breakpoints set by then (and any set later) go to it once it says it is
 * ready, then the program runs. When it stops, the client asks for the
 * stopped thread's stack and the innermost frame's locals on its own:
 * `frames` and `locals` fill in, `version` moving on with each answer. The
 * rest is one call each: resume, the three steps, pause, a frame chosen,
 * a variable expanded.
 *
 * As LspClient: the stream's threads move and parse the bytes; everything
 * else is the UI thread's and nothing on it waits (`poll`, each frame,
 * takes what came). Lines are 0 first, as the views count them; the adapter
 * is told it is 1 first and each is turned on the way.
 */
class DapClient final
{
    public:
        enum class State : std::uint8_t {
            idle,     ///< not started, or stopped by `stop`
            starting, ///< launched; the program has not run yet
            running,
            stopped, ///< at a breakpoint, a step's end, a pause or an exception
            ended    ///< the program ended (`exit_code`) or the adapter went
        };

        struct Options
        {
                std::string adapter = "lldb-dap";
                std::vector<std::string> adapter_arguments;
                /// The adapter's, as NAME=VALUE (empty: this process's own). On
                /// Android an app's own has no TMPDIR, which lldb writes to.
                std::vector<std::string> adapter_environment;
                /// The program to debug, and what it is given.
                std::string program;
                std::vector<std::string> arguments;
                /// Where it runs (and the adapter starts).
                std::string directory;
                /// The program's, as NAME=VALUE.
                std::vector<std::string> environment;
                bool stop_at_entry = false;
        };

        /** @brief The most of the program's output kept (the oldest goes first). */
        static constexpr std::size_t output_kept = std::size_t{ 64 } * 1024;

        DapClient() = default;
        ~DapClient();
        DapClient( const DapClient & ) = delete;
        DapClient &operator=( const DapClient & ) = delete;
        DapClient( DapClient && ) = delete;
        DapClient &operator=( DapClient && ) = delete;

        /** @brief The adapter started and asked to launch the program: true when it did, else why not. */
        [[nodiscard]] term::PtyResult start( const Options &options );
        /** @brief The adapter is running. */
        [[nodiscard]] bool running() noexcept { return stream_.running(); }
        /** @brief The program ended (asked to, if it still ran) and the adapter with it. It can wait: from the UI thread, `stop_later`. */
        void stop() noexcept;
        /** @brief `client` stopped on a thread of its own, then let go: the caller waits for nothing. */
        static void stop_later( std::unique_ptr<DapClient> client ) noexcept;

        /** @brief `path`'s breakpoints, all of them, at these lines (0 first): sent now, or once the adapter is ready. */
        void set_breakpoints( std::string_view path, std::span<const std::uint32_t> lines );
        /** @brief `path`'s breakpoints as the adapter took them (as set, unverified, until it answers). */
        [[nodiscard]] std::span<const DapBreakpoint> breakpoints( std::string_view path ) const;

        /** @brief On from where it stopped. */
        void resume();
        /** @brief The stopped thread on a line, over calls. */
        void step_over();
        /** @brief The stopped thread on a line, into a call. */
        void step_in();
        /** @brief The stopped thread on until its frame returns. */
        void step_out();
        /** @brief The running program stopped where it is. */
        void pause();
        /** @brief `frames()[index]`'s locals asked for (`locals` follow). */
        void select_frame( std::size_t index );
        /** @brief A variable's members or elements asked for (`children(reference)` follow). */
        void expand( std::int64_t reference );

        /** @brief What came since, handled. UI thread. */
        void poll();
        /** @brief One message handled, as `poll` does each (a test's, too). */
        void handle( const data::JsonValue &message );

        [[nodiscard]] State state() const noexcept { return state_; }
        /** @brief Moves on whenever anything here does. */
        [[nodiscard]] std::uint64_t version() const noexcept { return version_; }
        /** @brief Why it stopped, in the adapter's word ("breakpoint", "step", "pause", "exception"). */
        [[nodiscard]] const std::string &stop_reason() const noexcept { return stop_reason_; }
        [[nodiscard]] std::int64_t stopped_thread() const noexcept { return thread_; }
        [[nodiscard]] const std::vector<DapFrame> &frames() const noexcept { return frames_; }
        /** @brief The chosen frame's index in `frames` (0: the innermost). */
        [[nodiscard]] std::size_t frame() const noexcept { return frame_; }
        [[nodiscard]] const std::vector<DapVariable> &locals() const noexcept { return locals_; }
        /** @brief An expanded variable's members or elements; empty until they come. */
        [[nodiscard]] std::span<const DapVariable> children( std::int64_t reference ) const;
        /** @brief The program's output (stdout, stderr and the adapter's console), its last `output_kept` bytes. */
        [[nodiscard]] const std::string &output() const noexcept { return output_; }
        [[nodiscard]] std::optional<std::int64_t> exit_code() const noexcept { return exit_code_; }
        /** @brief Why the last refused request was refused, as the adapter said; empty: none was. */
        [[nodiscard]] const std::string &refused() const noexcept { return refused_; }

    private:
        std::int64_t request( std::string_view command, data::JsonValue arguments );
        void send_breakpoints( const std::string &path );
        void step( std::string_view command );
        void forget_stop();
        void answered( const data::JsonValue &message );
        void event( const data::JsonValue &message );

        JsonStream stream_;
        Options options_;
        State state_ = State::idle;
        std::uint64_t version_ = 0;
        std::int64_t next_seq_ = 1;
        /// The requests asked, and their commands.
        std::map<std::int64_t, std::string> asked_;
        /// What a request was for: setBreakpoints' file, variables' reference.
        std::map<std::int64_t, std::string> breakpoints_asked_;
        std::map<std::int64_t, std::int64_t> variables_asked_;
        /// The adapter said `initialized`: breakpoints go straight on.
        bool configured_ = false;
        std::map<std::string, std::vector<DapBreakpoint>, std::less<>> breakpoints_;
        std::string stop_reason_;
        std::int64_t thread_ = 0;
        std::vector<DapFrame> frames_;
        std::size_t frame_ = 0;
        std::int64_t locals_reference_ = 0;
        std::vector<DapVariable> locals_;
        std::map<std::int64_t, std::vector<DapVariable>> children_;
        std::string output_;
        std::optional<std::int64_t> exit_code_;
        std::string refused_;
};

} // namespace sq::code
