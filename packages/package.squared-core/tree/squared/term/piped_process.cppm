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

        /** Starts `config.program`; an error (true) when it could not. */
        [[nodiscard]] PtyError spawn( const PtyConfig &config );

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

        /** Waits up to `timeout_ms` for stdout or stderr to have something (or to end); true when one has. */
        [[nodiscard]] bool wait_readable( int timeout_ms ) const noexcept;
        /** How it ended, once it has; nothing while it runs. */
        [[nodiscard]] std::optional<ProcessExit> poll_exit() noexcept;
        /** Its stdout has ended: nothing more will be read. */
        [[nodiscard]] bool closed() const noexcept { return closed_; }
        /** Its stdin closed (it reads the end), then SIGTERM, then SIGKILL after 200 ms. */
        void end() noexcept;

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

} // namespace sq::term
