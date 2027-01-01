export module sq.term:piped_process;

export import :process_exit;
export import :pty_config;
export import :pty_error;
import std;

export namespace sq::term
{

/**
 * @brief A program on pipes, not a terminal: its stdin written, its stdout
 * and stderr read, as `nvim --embed` is driven (msgpack-RPC on stdin and
 * stdout). Spawned as Pty spawns (PATH looked up, the app's own files
 * closed, signals reset); `config.columns` and `rows` are not used.
 *
 * Our ends are non-blocking: `read` returns what has come, 0 when nothing
 * waits; `write` waits up to its timeout for room. Whoever owns it reads on
 * a thread of its own (`wait_readable`), never on the UI's.
 */
class PipedProcess final
{
    public:
        PipedProcess() = default;
        PipedProcess( const PipedProcess & ) = delete;
        PipedProcess &operator=( const PipedProcess & ) = delete;
        PipedProcess( PipedProcess &&other ) noexcept;
        PipedProcess &operator=( PipedProcess &&other ) noexcept;
        ~PipedProcess();

        /** Starts `config.program`; true when it did, else why not. */
        [[nodiscard]] PtyResult spawn( const PtyConfig &config );

        /** What the program wrote to stdout, up to `into.size()` bytes; 0 when nothing waits. */
        [[nodiscard]] std::size_t read( std::span<std::byte> into ) noexcept;
        /** What it wrote to stderr, as `read`. */
        [[nodiscard]] std::size_t read_errors( std::span<std::byte> into ) noexcept;
        /** Bytes to its stdin, waiting up to `timeout_ms` for room; how many went. */
        std::size_t write( std::span<const std::byte> bytes, int timeout_ms = 1000 ) noexcept;
        std::size_t write( std::string_view text, int timeout_ms = 1000 ) noexcept
        {
            return write( std::as_bytes( std::span{ text } ), timeout_ms );
        }

        /**
         * Waits up to `timeout_ms` for stdout or stderr to have something (or to end); true when
         * one has. `or_room`: or for its stdin to take more, for a large `write` between reads.
         */
        [[nodiscard]] bool wait_readable( int timeout_ms, bool or_room = false ) const noexcept;
        /** How it ended, once it has; nothing while it runs. */
        [[nodiscard]] std::optional<ProcessExit> poll_exit() noexcept;
        /** Its stdout has ended: nothing more will be read (and our end is closed). */
        [[nodiscard]] bool closed() const noexcept { return closed_; }
        /** Its stderr has ended, as `closed` for stdout. */
        [[nodiscard]] bool errors_closed() const noexcept { return err_ < 0; }
        /** Its stdin closed: a program that reads it sees the end. It goes on running. */
        void close_input() noexcept;
        /** SIGTERM to it and what it started; no wait: `closed` and `poll_exit` say when it has. */
        void ask_to_end() noexcept;
        /** Its stdin closed (it reads the end), then SIGTERM, then SIGKILL after 200 ms. */
        void end() noexcept;

        /** Its stdout's descriptor, for a model's `Telegraph::watch`; -1 once it has ended. */
        [[nodiscard]] int fd() const noexcept { return out_; }
        /** The program's process; 0 when none. */
        [[nodiscard]] int pid() const noexcept { return pid_; }

    private:
        int in_ = -1;  ///< its stdin: we write
        int out_ = -1; ///< its stdout: we read
        int err_ = -1; ///< its stderr: we read
        int pid_ = 0;
        int status_ = 0;
        bool exited_ = false;
        bool closed_ = false;
};

/** @brief How far `run_to_end` lets a program go. */
struct RunLimits
{
        /** It is ended (`PipedProcess::end`) when it runs longer. */
        int timeout_ms = 10'000;
        /** Or when stdout and stderr together pass this many bytes. */
        std::size_t most_bytes = std::size_t{ 16 } << 20U;
};

/** @brief What a program run to its end wrote, and how it ended. */
struct RunOutput
{
        ProcessExit exit;
        std::string output; ///< its stdout
        std::string errors; ///< its stderr
        /** It passed a limit, or was asked to stop, and was ended: `output` and `errors` are what came before. */
        bool cut_short = false;
};

/**
 * @brief Runs a program on pipes to its end, its stdin closed: a short
 * command whose output is read whole (`git status`, `git log`). Blocks the
 * calling thread: a model asks for it with `Telegraph::work`, and the
 * program is ended within a tenth of a second when the job is dropped.
 *
 * @code
 * const std::array<std::string_view, 2> args{ "status", "--porcelain=v2" };
 * const auto ran = sq::term::run_to_end( { .program = "git", .arguments = args,
 *                                          .directory = workspace }, {}, stop );
 * if( ran && ran->exit.code == 0 ) { read( ran->output ); }
 * @endcode
 */
[[nodiscard]] errors::Result<RunOutput, PtyErrorCode>
run_to_end( const PtyConfig &config, RunLimits limits = {}, const std::stop_token &stop = {} );

} // namespace sq::term
