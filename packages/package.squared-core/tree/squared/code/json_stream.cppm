export module sq.code:json_stream;

import sq.data;
import sq.term;
import std;

export namespace sq::code
{

/**
 * @brief A program spoken to in JSON messages over its stdin and stdout,
 * each in a Content-Length frame: the transport a language server (LSP)
 * and a debug adapter (DAP) share. What the messages mean is the client's.
 *
 * Two threads of its own move the bytes: one reads the program's output and
 * frames and parses its messages, one writes. `send` and `take` are for one
 * other thread (the UI's), and neither waits: `send` queues, `take` hands
 * over what has been parsed since.
 */
class JsonStream final
{
    public:
        struct Options
        {
                std::string program;
                std::vector<std::string> arguments;
                /// Where it starts.
                std::string directory;
                std::vector<std::string> environment;
        };

        JsonStream() = default;
        ~JsonStream();
        JsonStream( const JsonStream & ) = delete;
        JsonStream &operator=( const JsonStream & ) = delete;
        JsonStream( JsonStream && ) = delete;
        JsonStream &operator=( JsonStream && ) = delete;

        /** @brief The program started, with the threads: true when it did, else why not. */
        [[nodiscard]] term::PtyResult start( const Options &options );
        /** @brief Started, and not stopped since. */
        [[nodiscard]] bool started() const noexcept { return reader_.joinable(); }
        /** @brief Started, and the program has not ended. */
        [[nodiscard]] bool running() noexcept;
        /** @brief How the program ended, once `running` has seen it end; nothing before. */
        [[nodiscard]] std::optional<term::ProcessExit> ended() noexcept;
        /**
         * @brief The end of what the program wrote to stderr: its last
         * `errors_kept` bytes, so a program that stops can say why (clangd
         * stopping on Jesse's phone, Dec 29, said nothing anyone could read).
         */
        [[nodiscard]] std::string errors();
        static constexpr std::size_t errors_kept = 4096;
        /** @brief `message`, framed, queued for the writer. */
        void send( const data::JsonValue &message );
        /** @brief The messages parsed since the last take, in the order they came. */
        [[nodiscard]] std::vector<data::JsonValue> take();
        /**
         * @brief The threads told to end and joined, then the program ended
         * (its stdin closed, then signals: a program slow to go is given a
         * moment). It can wait: from the UI thread, `let_go` first and
         * destroy it on a thread of its own.
         */
        void stop() noexcept;
        /** @brief The threads told to end, at once; nothing waited for. */
        void let_go() noexcept;

        /** @brief `message` framed: Content-Length, a blank line, the JSON. */
        [[nodiscard]] static std::string frame( const data::JsonValue &message );
        /** @brief The whole frames at the front of `bytes`, taken off it and parsed (bad ones skipped). */
        [[nodiscard]] static std::vector<data::JsonValue> unframe( std::string &bytes );

    private:
        void read_loop();
        void write_loop();
        void keep_errors( std::span<std::byte> buffer );

        term::PipedProcess process_;
        std::mutex mutex_;
        std::condition_variable wake_;
        std::vector<data::JsonValue> inbox_; ///< parsed by the reader, not yet taken
        std::string outbox_;                 ///< framed, not yet written
        bool stopping_ = false;
        std::string errors_;                       ///< stderr's end, under mutex_
        std::optional<term::ProcessExit> ended_{}; ///< under mutex_
        std::thread reader_;
        std::thread writer_;
};

} // namespace sq::code
