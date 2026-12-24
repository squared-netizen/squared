// sq.console's bridge client: the other end of the bridge (bridge.cppm), for
// an app that talks to another app's Console on the same device: sqIDE's
// editor link to a game in its play window. sqconsole is the shell's end.

export module sq.console:bridge_client;

import std;
import :src.level;

export namespace sq::console
{

/** @brief Where a BridgeClient stands. */
enum class BridgeClientState : std::uint8_t {
    closed,     ///< Not connected: never, or the app went (or refused the secret).
    connecting, ///< The connection is being made, or the secret was sent and not yet answered.
    connected,  ///< The app took the secret: lines flow both ways.
};

/** @brief What came from the app (BridgeClient::poll). */
struct BridgeEvent
{
        enum class Kind : std::uint8_t {
            /// The secret was taken.
            connected,
            /// A line the app's Console printed: `level`, `text`.
            line,
            /// A command finished (its end mark); after a pull, its file is complete.
            done,
            /// A pulled file arrived whole: `text` is its name, written in the pull folder.
            file,
            /// The connection closed: the app went, refused the secret, or close() was called.
            closed,
        };
        Kind kind = Kind::line;
        Level level = Level::info;
        std::string text{};
};

/**
 * @brief A client of another app's bridge, on 127.0.0.1: it connects, gives
 * the secret, sends command lines and reads what the app's Console prints
 * back, each command's end mark and pulled files.
 *
 * It never blocks: connect() starts the connection, and poll(), called as
 * often as the owner likes (a frame, or when fd() is ready), takes what has
 * arrived. One thread. A newer client takes the app's bridge from this one,
 * which then reads `closed`.
 *
 * ```cpp
 * sq::console::BridgeClient link;
 * link.connect( port, secret );
 * // each frame:
 * events.clear();
 * link.poll( events );
 * for( const auto &e : events ) { ... }
 * if( link.state() == sq::console::BridgeClientState::connected ) link.send( "time" );
 * ```
 */
class BridgeClient final
{
    public:
        BridgeClient() noexcept = default;
        ~BridgeClient() { close(); }
        BridgeClient( const BridgeClient & ) = delete;
        BridgeClient &operator=( const BridgeClient & ) = delete;
        BridgeClient( BridgeClient && ) = delete;
        BridgeClient &operator=( BridgeClient && ) = delete;

        /**
         * @brief Start connecting to 127.0.0.1:`port` with `secret` (16 to 64
         * letters and digits), closing any connection first. `quiet` asks for
         * no replay of what the Console printed before. `pull_directory`, when
         * not empty, is where a pulled file is written; without it a pulled
         * file is read and dropped. False when the secret does not read or the
         * system refused a socket.
         */
        [[nodiscard]] bool connect( std::uint16_t port, std::string_view secret, bool quiet = true,
                                    std::string_view pull_directory = {} ) noexcept;

        /** @brief Close the connection (poll() then says nothing more). */
        void close() noexcept;

        /**
         * @brief Send one command line (a newline ends it; one inside is cut
         * there). False when not connected, or the app reads too slowly for
         * it to be queued (at most 64 KB waits).
         */
        bool send( std::string_view line );

        /** @brief What has arrived, appended to `out`; never blocks. */
        void poll( std::vector<BridgeEvent> &out );

        [[nodiscard]] BridgeClientState state() const noexcept { return state_; }
        /** @brief The socket, to wait on (-1 when closed). */
        [[nodiscard]] int fd() const noexcept { return fd_; }
        /** @brief Lines the app said it dropped, since connect(). */
        [[nodiscard]] std::uint64_t dropped() const noexcept { return dropped_; }

    private:
        void take_line( std::string_view line, std::vector<BridgeEvent> &out );
        void flush() noexcept;
        void finish( std::vector<BridgeEvent> &out );

        std::string secret_{};
        std::string pull_directory_{};
        std::string in_{};  // bytes read, not yet taken
        std::string out_{}; // bytes to send
        std::string file_name_{};
        std::uint64_t dropped_{ 0 };
        std::uint64_t file_left_{ 0 }; // bytes of the current "d" chunk still to read
        int file_fd_{ -1 };            // the pulled file being written
        int fd_{ -1 };
        bool sent_hello_{ false };
        bool quiet_{ true };
        bool in_file_{ false }; // between a "p" and the "." that ends it
        BridgeClientState state_{ BridgeClientState::closed };
};

} // namespace sq::console
