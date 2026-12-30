// msgpack-RPC, the protocol nvim --embed speaks over its pipes: requests
// with ids answered by responses, notifications without, both ways.
//
//   request(method, params)   its bytes queued; the id its response will carry
//   notify(method, params)    a message that wants no answer
//   respond(id, error, result) the answer to a request the peer sent
//   take_outgoing()           the bytes to write to the peer, taken
//   feed(bytes)               bytes read from the peer: each whole message
//                             read, what is cut short kept for the next feed
//   take_messages()           what was read, oldest first, taken
//
// The protocol only: whoever owns the pipes (a process, a test replaying a
// session) moves the bytes. One thread; nothing here blocks.
export module sq.data:msgpack_rpc;

export import :json_value;
export import :msgpack_view;
import sq.function;
export import :src.json_error;
import std;

export namespace sq::data
{

/** @brief One message read from the peer. */
struct RpcMessage
{
        enum class Kind : std::uint8_t {
            response,     ///< the answer to a request sent: `id`, `error`, `result`
            notification, ///< `method` and `params`, no answer wanted (nvim's redraw)
            request,      ///< the peer asks: `id`, `method`, `params`; answer with `respond`
        };

        Kind kind = Kind::notification;
        std::uint32_t id = 0;
        std::string method;
        /// A response's: null when the request succeeded (nvim: [type, message]).
        JsonValue error;
        JsonValue result;
        /// A notification's or request's arguments: an array.
        JsonValue params;
};

/** @brief The protocol's end at one peer: what to write, and what was read. */
class MsgpackRpc
{
    public:
        /** @brief A request's bytes queued; returns the id its response will carry. */
        std::uint32_t request( std::string_view method, JsonValue::Array params );
        /** @brief A notification's bytes queued. */
        void notify( std::string_view method, JsonValue::Array params );
        /** @brief The answer to the peer's request `id`: `error` null when it succeeded. */
        void respond( std::uint32_t id, JsonValue error, JsonValue result );

        /** @brief The bytes queued for the peer, taken (empty when there are none). */
        [[nodiscard]] std::string take_outgoing();

        /**
         * @brief Bytes read from the peer. Each whole message is read; a message
         * cut short is kept until the next feed completes it.
         * @return Done (true), or the error when the bytes are not msgpack-RPC:
         *         the stream is broken, and nothing more is read from it.
         */
        JsonResult feed( std::string_view bytes ) { return feed( bytes, {} ); }

        /** @brief A notification seen as it comes, its params an array: true when it is dealt with. */
        using Seen = FunctionRef<bool( std::string_view method, MsgpackView params )>;

        /**
         * @brief As feed( bytes ), each notification first shown to `seen`
         * where its bytes are: one it takes makes no message (nvim's
         * redraws, several a key: nothing copied, nothing allocated).
         */
        JsonResult feed( std::string_view bytes, Seen seen );

        /** @brief The messages read so far, oldest first, taken. */
        [[nodiscard]] std::vector<RpcMessage> take_messages();

        /** @brief Requests sent and not answered yet. */
        [[nodiscard]] std::size_t pending() const noexcept { return pending_.size(); }

        /** @brief Whether a feed found bytes that are not msgpack-RPC. */
        [[nodiscard]] bool broken() const noexcept { return broken_; }

    private:
        std::uint32_t next_id_ = 1;
        std::string outgoing_;
        std::string incoming_; ///< read, not yet a whole message
        std::vector<RpcMessage> messages_;
        std::vector<std::uint32_t> pending_;
        bool broken_ = false;
};

} // namespace sq::data
