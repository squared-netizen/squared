export module sq.messaging:parcel;

export import :name;
import std;

export namespace sq::messaging
{

namespace detail
{

/// An address of its own for each type: what a parcel says it holds.
template<typename T>
inline constexpr char parcel_type = 0;

/// A parcel on its way, from its sending until its taker has opened it.
struct Parcel
{
        explicit Parcel( Name to, const void *holds ) noexcept
            : name( to )
            , type( holds )
        {}
        Parcel( const Parcel & ) = delete;
        Parcel &operator=( const Parcel & ) = delete;
        Parcel( Parcel && ) = delete;
        Parcel &operator=( Parcel && ) = delete;
        virtual ~Parcel() = default;

        Name name;
        const void *type;
        std::uint8_t from = 0; ///< who sent it: 0 the stage, or a model's station
        std::uint8_t part = 0; ///< the part of a Composite that did
};

template<typename T>
struct ParcelOf final : Parcel
{
        ParcelOf( Name to, T &&what )
            : Parcel( to, &parcel_type<T> )
            , value( std::move( what ) )
        {}
        T value;
};

} // namespace detail

/**
 * @brief An address for whole objects: a struct of the app's own, moved from
 * a screen to a model, from a model to a screen, or between two models.
 *
 * ```cpp
 * struct RefactorPlan { std::vector<FileEdits> files; std::string failed; };
 * inline constexpr sq::messaging::ParcelKey<RefactorPlan> refactor_planned{ "refactor.planned" };
 *
 * // who has it
 * t.send( refactor_planned, std::move( plan ) );
 *
 * // who takes it: a screen or a widget, while it is there
 * planned_ = stage.take( refactor_planned, [this]( RefactorPlan plan ) { show( std::move( plan ) ); } );
 * // or a model, with the name among its `takes`
 * if( auto plan = unpack( received, refactor_planned ) ) { apply( *plan ); }
 * ```
 *
 * For what a telegram's text is too small for, and what no text can say: an
 * open connection, a plan. Of any size, nothing written out and read back.
 *
 * **A parcel is not lost for want of a taker.** Sent while no one takes its
 * name (Android is making the window again, another screen shows), it waits,
 * up to 32 of a name, and goes to whoever takes the name next. Each is
 * opened once. Those of one name arrive in the order they were sent; between
 * names, and beside telegrams, there is no order.
 */
template<typename T>
    requires std::movable<T>
class ParcelKey final
{
    public:
        using value_type = T;

        /** @brief From a literal: hashed and checked at compile time, like `Name`. */
        template<std::size_t Length>
        // NOLINTNEXTLINE(google-explicit-constructor): a literal is a key, as in "refactor.planned"
        consteval ParcelKey( const char ( &text )[Length] ) noexcept
            : name_( text )
            , text_( text )
        {}

        [[nodiscard]] constexpr Name name() const noexcept { return name_; }
        [[nodiscard]] constexpr std::string_view text() const noexcept { return text_; }

    private:
        Name name_;
        const char *text_;
};

/** @brief Whether `K` is a `ParcelKey`. */
template<typename K>
inline constexpr bool is_parcel_key = false;
template<typename T>
inline constexpr bool is_parcel_key<ParcelKey<T>> = true;

} // namespace sq::messaging
