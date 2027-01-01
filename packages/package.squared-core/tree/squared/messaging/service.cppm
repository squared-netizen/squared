export module sq.messaging:service;

export import :key;
export import :name;
export import :telegram_ring;
import std;

export namespace sq::messaging
{

/** @brief A service, for any kind of thing or for one: what a model `provides`. */
struct ServiceKind
{
        Name name;                ///< what a request for it is sent to
        std::string_view service; ///< its text
        std::string_view kind;    ///< empty: any
};

/**
 * @brief Something an app can have done without knowing by whom: a file
 * chosen, a page shown. Whoever does it says so, for one kind of thing or
 * for any, and who wants it asks for the service, as an Android app asks for
 * an activity:
 *
 *     inline constexpr sq::messaging::Service show_page{ "page.show" };
 *
 *     // who can: a model or a part (a screen: Stage::provide)
 *     static constexpr auto provides = sq::messaging::services( show_page.kind( ".md" ) );
 *
 *     // who asks
 *     t.request( show_page, ".md", path );
 *
 * One provider answers: the one for that very kind, else the one for any.
 * A second for the same kind is refused, as a second model that takes a name.
 */
class Service
{
    public:
        /** @brief A name as an address has, checked as it compiles. */
        template<std::size_t Length>
        explicit consteval Service( const char ( &text )[Length] ) noexcept
            : name_( Name::from_id( name_hash( ".service", Name( text ).id ) ) )
            , text_( text, Length - 1 )
        {}

        /** @brief It, for any kind. */
        [[nodiscard]] constexpr Name name() const noexcept { return name_; }

        /**
         * @brief It, for one kind: `.sq`, `image/png`, whatever its askers
         * say. Empty: any. `which` outlives who provides it (a literal).
         */
        [[nodiscard]] constexpr ServiceKind kind( std::string_view which ) const noexcept
        {
            const Name name =
                which.empty() ? name_ : Name::from_id( name_hash( which, ~name_.id ) );
            return { name, text_, which };
        }
        // NOLINTNEXTLINE(google-explicit-constructor): services( show_page ) is "for any kind"
        constexpr operator ServiceKind() const noexcept { return kind( {} ); }

        [[nodiscard]] constexpr std::string_view text() const noexcept { return text_; }

    private:
        Name name_;
        std::string_view text_;
};

/** @brief What a model provides, for its `provides`: services, for any kind or for one. */
template<typename... S>
    requires( std::convertible_to<S, ServiceKind> && ... )
[[nodiscard]] consteval std::array<ServiceKind, sizeof...( S )>
services( const S &...provided ) noexcept
{
    return { static_cast<ServiceKind>( provided )... };
}

/** @brief The services squared itself knows, and what they are answered with. */
namespace service
{
/**
 * @brief A file, a file to be, or a folder, chosen by the person. The kind:
 * the ending (`.sq`), or empty for any. What: the folder to start in
 * (`file_save`: and the name to start with, `folder/name`), or empty. An app
 * with file dialogs provides them (`FileDialog::provide`).
 *
 * Answered with `event file.chosen <path>`: the whole path, or empty when
 * the person cancelled.
 */
inline constexpr Service file_open{ "file.open" };
inline constexpr Service file_save{ "file.save" };
inline constexpr Service folder_open{ "folder.open" };
inline constexpr Key<std::string_view, event> file_chosen{ "file.chosen" };
} // namespace service

/** @brief What was asked of a service: the kind, and what to do it with. */
struct ServiceRequest
{
        std::string_view kind;
        std::string_view what;
};

/**
 * @brief What `received` asks of `service`; nothing when it is no request of
 * it. The provider's: `if( const auto asked = request_of( received, show_page ) )`.
 * The views are good as long as `received` is.
 */
[[nodiscard]] constexpr std::optional<ServiceRequest> request_of( const Received &received,
                                                                  const Service &service ) noexcept
{
    if( received.telegram.verb() != Verb::do_ || received.telegram.type() != ValueType::text ) {
        return std::nullopt;
    }
    const std::string_view text = received.as_text();
    const std::size_t end = text.find( '\n' );
    if( end == std::string_view::npos ) {
        return std::nullopt;
    }
    const ServiceRequest request{ text.substr( 0, end ), text.substr( end + 1 ) };
    const Name name = received.telegram.address().name;
    if( name != service.name() && name != service.kind( request.kind ).name ) {
        return std::nullopt;
    }
    return request;
}

} // namespace sq::messaging
