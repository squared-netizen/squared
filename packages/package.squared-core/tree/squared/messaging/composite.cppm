export module sq.messaging:composite;

export import :harness;
import sq.time;
import std;

export namespace sq::messaging
{

/**
 * @brief Given for a part of a `Composite` that is made with no arguments,
 * where the others are given theirs: `Composite<Shell, Files>( places, no_args )`.
 */
struct NoArgs
{
        explicit NoArgs() = default;
};
inline constexpr NoArgs no_args{};

namespace detail
{

template<typename P>
concept PartTakes = requires {
    { P::takes.begin() };
    { P::takes.end() };
    requires std::same_as<std::remove_cvref_t<decltype( *P::takes.begin() )>, Name>;
};

template<typename P>
concept PartHears = requires { requires NameList<decltype( P::hears )>; };

template<typename P>
concept PartReads = requires( P &part, Telegraph &telegraph ) { part.readable( telegraph, 0 ); };

template<typename P>
concept PartWatches = requires( const P &part ) {
    { part.watches( 0 ) } -> std::convertible_to<bool>;
};

template<typename P>
concept PartStarts = requires( P &part, Telegraph &telegraph ) { part.start( telegraph ); };
template<typename P>
concept PartTicks = requires( P &part, Telegraph &telegraph ) { part.tick( telegraph, 0.0 ); };
template<typename P>
concept PartLowMemory = requires( P &part, Telegraph &telegraph ) { part.low_memory( telegraph ); };
template<typename P>
concept PartBackground =
    requires( P &part, Telegraph &telegraph ) { part.background( telegraph ); };
template<typename P>
concept PartForeground =
    requires( P &part, Telegraph &telegraph ) { part.foreground( telegraph, std::uint64_t{} ); };
template<typename P>
concept PartDue =
    requires( P &part, Telegraph &telegraph, time::TimePoint now ) { part.due( telegraph, now ); };

template<typename P, typename S>
concept PartSaves = requires( P &part, S &save ) { part.save( save ); };

template<typename P>
concept PartTimed = requires( P &part ) {
    { part.wake_at() } -> std::convertible_to<std::optional<time::TimePoint>>;
};

/// Every name the parts take, once each: two parts taking one name is a mistake.
template<typename... Parts>
consteval bool names_taken_once()
{
    std::vector<std::uint64_t> ids;
    (
        [&] {
            if constexpr( PartTakes<Parts> ) {
                for( const Name name : Parts::takes ) {
                    ids.push_back( name.id );
                }
            }
            if constexpr( requires { std::span<const ServiceKind>( Parts::provides ); } ) {
                for( const ServiceKind &provided : Parts::provides ) {
                    ids.push_back( provided.name.id );
                }
            }
        }(),
        ... );
    std::ranges::sort( ids );
    return std::ranges::adjacent_find( ids ) == ids.end();
}

/// The names each part says in `List` (its takes, or its hears), each once.
template<typename List, typename... Parts>
[[nodiscard]] consteval auto joined_names()
{
    constexpr auto gather = [] {
        std::vector<Name> all;
        (
            [&] {
                if constexpr( List::template said<Parts> ) {
                    for( const Name name : List::template of<Parts>() ) {
                        if( std::ranges::find( all, name ) == all.end() ) {
                            all.push_back( name );
                        }
                    }
                }
            }(),
            ... );
        return all;
    };
    constexpr std::size_t count = gather().size();
    std::array<Name, count> names{};
    std::ranges::copy( gather(), names.begin() );
    return names;
}

struct Takes
{
        template<typename P>
        static constexpr bool said = PartTakes<P>;
        template<typename P>
        static constexpr auto of()
        {
            return P::takes;
        }
};
struct Hears
{
        template<typename P>
        static constexpr bool said = PartHears<P>;
        template<typename P>
        static constexpr auto of()
        {
            return P::hears;
        }
};

template<typename P>
concept PartProvides = requires { std::span<const ServiceKind>( P::provides ); };

/// The services the parts provide: each once, as names_taken_once has it.
template<typename... Parts>
[[nodiscard]] consteval auto joined_services()
{
    constexpr auto gather = [] {
        std::vector<ServiceKind> all;
        (
            [&] {
                if constexpr( PartProvides<Parts> ) {
                    all.insert( all.end(), Parts::provides.begin(), Parts::provides.end() );
                }
            }(),
            ... );
        return all;
    };
    constexpr std::size_t count = gather().size();
    std::array<ServiceKind, count> services{};
    std::ranges::copy( gather(), services.begin() );
    return services;
}

/// Whether `P` says `name` is for it: what it takes, or a service it provides.
template<typename P>
[[nodiscard]] constexpr bool part_takes( Name name ) noexcept
{
    bool takes = false;
    if constexpr( PartTakes<P> ) {
        takes = std::ranges::find( P::takes, name ) != P::takes.end();
    }
    if constexpr( PartProvides<P> ) {
        takes = takes || std::ranges::contains( P::provides, name, &ServiceKind::name );
    }
    return takes;
}

template<typename P>
concept PartTagged = requires { std::span<const Tag>( P::tags ); };

/// The parts' tags, each once.
template<typename... Parts>
[[nodiscard]] consteval auto joined_tags()
{
    constexpr auto gather = [] {
        std::vector<Tag> all;
        (
            [&] {
                if constexpr( PartTagged<Parts> ) {
                    for( const Tag &tag : Parts::tags ) {
                        if( std::ranges::find( all, tag ) == all.end() ) {
                            all.push_back( tag );
                        }
                    }
                }
            }(),
            ... );
        return all;
    };
    constexpr std::size_t count = gather().size();
    return [&]<std::size_t... I>( std::index_sequence<I...> /*each*/ ) {
        return std::array<Tag, count>{ gather()[I]... };
    }( std::make_index_sequence<count>{} );
}

/// One part, made in place (a part need not move: a pty, a thread's handle).
template<typename P>
struct PartSlot
{
        P part;

        PartSlot()
            : part()
        {}
        explicit PartSlot( NoArgs /*no_args*/ )
            : part()
        {}
        template<typename A>
            requires( !std::same_as<std::remove_cvref_t<A>, NoArgs> )
        explicit PartSlot( A &&argument )
            : part( std::forward<A>( argument ) )
        {}
};

} // namespace detail

/**
 * @brief Several models that share a thread: each part is a model of its own,
 * with its own file, and they take their turns one after another.
 *
 * Each part is a `TelegraphModel` (it has `receive`), and says which names
 * it takes, as a `static constexpr` array of `Name`s:
 *
 *     struct Shell {
 *         static constexpr std::array takes{ term_input.name(), term_size.name() };
 *         void receive( sq::messaging::Telegraph &, const sq::messaging::Received & );
 *         ...
 *     };
 *     using Model = sq::messaging::Composite<Shell, Workspaces, Editor>;
 *     app.run<Model>( places, sq::messaging::no_args, editor_options );
 *
 * A telegram goes to the part that takes its name. One part may say nothing
 * (no `takes`): it has every name no other part takes (its saved values
 * too), as a single model does. Two parts taking one name does not compile.
 *
 * What another model or another part says (`event`, `state`) goes to each
 * part that hears its name (`hears`), and an answer to the part that asked.
 * To the rest of the app a Composite is one model: one thread, one line, one
 * place at the dispatcher. So a part launched on its own instead, on a
 * thread of its own, is reached by the same names, and no code that talks to
 * it changes.
 *
 * The other hooks go to each part that has them, in the order the parts are
 * named: `start`, `tick`, `low_memory`, `background`, `foreground`, and
 * `save` (a part that keeps values). Timers: the composite wakes at the
 * earliest of its parts' `wake_at()`, and calls `due` on each whose time has
 * come. Watched descriptors: a part that watches one and has `readable`
 * says which are its own with `bool watches( int fd ) const` when more than
 * one part reads; a ready descriptor no part says is its own is unwatched,
 * so it cannot keep waking the model.
 *
 * Made with no arguments, every part is made with none; or with one
 * argument a part, in order, `no_args` for a part made with none. Parts are
 * made in order on the model's thread, destroyed in reverse.
 */
template<typename... Parts>
class Composite final
{
        static_assert( sizeof...( Parts ) > 0, "a composite has parts" );
        static_assert( ( TelegraphModel<Parts> && ... ),
                       "each part has receive(Telegraph&, const Received&)" );
        static_assert( ( ( !detail::PartTakes<Parts> ? 1 : 0 ) + ... ) <= 1,
                       "at most one part takes what no other does (has no `takes`)" );
        static_assert( detail::names_taken_once<Parts...>(), "two parts take the same name" );
        static_assert( ( !LoopModel<Parts> && ... ),
                       "a part has no main_loop: a thread has one loop (launch it on its own)" );
        static_assert( sizeof...( Parts ) <= 32, "at most 32 parts" );
        static constexpr std::size_t readers = ( ( detail::PartReads<Parts> ? 1 : 0 ) + ... );
        static_assert(
            readers <= 1 || ( ( !detail::PartReads<Parts> || detail::PartWatches<Parts> ) && ... ),
            "with more than one part reading descriptors, each says which are its own (watches)" );

        struct Storage : detail::PartSlot<Parts>...
        {
                Storage() = default;
                template<typename... Args>
                explicit Storage( Args &&...args )
                    : detail::PartSlot<Parts>( std::forward<Args>( args ) )...
                {}
        };

    public:
        /** @brief What its parts take and hear, together: what the dispatcher knows it by. */
        static constexpr auto takes = detail::joined_names<detail::Takes, Parts...>();
        static constexpr auto hears = detail::joined_names<detail::Hears, Parts...>();
        static constexpr auto provides = detail::joined_services<Parts...>();
        static constexpr auto tags = detail::joined_tags<Parts...>();
        /** @brief One part takes what no other does. */
        static constexpr bool takes_rest = ( !detail::PartTakes<Parts> || ... );
        static constexpr std::size_t part_count = sizeof...( Parts );
        /** @brief Each part's type, in order: what the App keeps a part's save by. */
        static constexpr std::array<std::string_view, part_count> part_types{
            detail::type_text<Parts>()...
        };

        Composite() = default;

        /** @brief Each part from its argument, in order (`no_args`: made with none). */
        template<typename... Args>
            requires( sizeof...( Args ) == sizeof...( Parts ) && sizeof...( Args ) > 0 )
        explicit Composite( Args &&...args )
            : parts_( std::forward<Args>( args )... )
        {}

        /** @brief A part, by its type: what the app's own code reaches it by. */
        template<typename P>
        [[nodiscard]] P &part() noexcept
        {
            return static_cast<detail::PartSlot<P> &>( parts_ ).part;
        }
        template<typename P>
        [[nodiscard]] const P &part() const noexcept
        {
            return static_cast<const detail::PartSlot<P> &>( parts_ ).part;
        }

        void receive( Telegraph &telegraph, const Received &received ) noexcept
        {
            const Name name = received.telegram.address().name;
            const Verb verb = received.telegram.verb();
            bool taken = false;
            if( received.answer ) {
                // For the part that asked, whatever it says it takes or hears.
                each( telegraph, [&]( auto &p, std::size_t part ) {
                    if( part == received.part ) {
                        p.receive( telegraph, received );
                    }
                } );
                return;
            }
            if( received.tag != 0 ) {
                // Each part with the tag, but the one that sent it.
                const bool ours = received.from == telegraph.station();
                each( telegraph, [&]( auto &p, std::size_t part ) {
                    using P = std::remove_cvref_t<decltype( p )>;
                    if constexpr( detail::PartTagged<P> ) {
                        const auto same = [&]( const Tag &tag ) {
                            return tag.brief() == received.tag;
                        };
                        if( ( !ours || part != received.part ) &&
                            std::ranges::any_of( P::tags, same ) ) {
                            p.receive( telegraph, received );
                        }
                    }
                } );
                return;
            }
            if( const int holder = telegraph.part_taking( name ); holder >= 0 ) {
                // A name one of them took while running.
                each( telegraph, [&]( auto &p, std::size_t part ) {
                    if( std::cmp_equal( part, holder ) ) {
                        p.receive( telegraph, received );
                    }
                } );
                return;
            }
            if( verb == Verb::state || verb == Verb::event ) {
                // Each part that hears it, but the one that said it.
                const bool ours = received.from == telegraph.station();
                each( telegraph, [&]( auto &p, std::size_t part ) {
                    using P = std::remove_cvref_t<decltype( p )>;
                    if constexpr( detail::PartHears<P> ) {
                        if( std::ranges::find( P::hears, name ) != P::hears.end() ) {
                            taken = true;
                            if( !ours || part != received.part ) {
                                p.receive( telegraph, received );
                            }
                        }
                    }
                } );
            }
            each( telegraph, [&]( auto &p, std::size_t /*part*/ ) {
                using P = std::remove_cvref_t<decltype( p )>;
                if( !taken && detail::part_takes<P>( name ) ) {
                    taken = true;
                    p.receive( telegraph, received );
                }
            } );
            each( telegraph, [&]( auto &p, std::size_t /*part*/ ) {
                if constexpr( !detail::PartTakes<std::remove_cvref_t<decltype( p )>> ) {
                    if( !taken ) {
                        p.receive( telegraph, received );
                    }
                }
            } );
        }

        void start( Telegraph &telegraph ) noexcept
            requires( detail::PartStarts<Parts> || ... )
        {
            each( telegraph, [&]( auto &p, std::size_t /*part*/ ) {
                if constexpr( requires { p.start( telegraph ); } ) {
                    p.start( telegraph );
                }
            } );
        }

        void tick( Telegraph &telegraph, double seconds ) noexcept
            requires( detail::PartTicks<Parts> || ... )
        {
            each( telegraph, [&]( auto &p, std::size_t /*part*/ ) {
                if constexpr( requires { p.tick( telegraph, seconds ); } ) {
                    p.tick( telegraph, seconds );
                }
            } );
        }

        void low_memory( Telegraph &telegraph ) noexcept
            requires( detail::PartLowMemory<Parts> || ... )
        {
            each( telegraph, [&]( auto &p, std::size_t /*part*/ ) {
                if constexpr( requires { p.low_memory( telegraph ); } ) {
                    p.low_memory( telegraph );
                }
            } );
        }

        void background( Telegraph &telegraph ) noexcept
            requires( detail::PartBackground<Parts> || ... )
        {
            each( telegraph, [&]( auto &p, std::size_t /*part*/ ) {
                if constexpr( requires { p.background( telegraph ); } ) {
                    p.background( telegraph );
                }
            } );
        }

        void foreground( Telegraph &telegraph, std::uint64_t elapsed ) noexcept
            requires( detail::PartForeground<Parts> || ... )
        {
            each( telegraph, [&]( auto &p, std::size_t /*part*/ ) {
                if constexpr( requires { p.foreground( telegraph, elapsed ); } ) {
                    p.foreground( telegraph, elapsed );
                }
            } );
        }

        void readable( Telegraph &telegraph, int fd ) noexcept
            requires( readers > 0 )
        {
            bool claimed = false;
            each( telegraph, [&]( auto &p, std::size_t /*part*/ ) {
                using P = std::remove_cvref_t<decltype( p )>;
                if constexpr( detail::PartReads<P> ) {
                    bool mine = true;
                    if constexpr( detail::PartWatches<P> ) {
                        mine = p.watches( fd );
                    }
                    if( mine && !claimed ) {
                        claimed = true;
                        p.readable( telegraph, fd );
                    }
                }
            } );
            if( !claimed ) {
                telegraph.unwatch( fd ); // no one's: it would wake the model for ever
            }
        }

        [[nodiscard]] std::optional<time::TimePoint> wake_at() noexcept
            requires( detail::PartTimed<Parts> || ... )
        {
            std::optional<time::TimePoint> earliest;
            visit( [&]( auto &p, std::size_t /*part*/ ) {
                using P = std::remove_cvref_t<decltype( p )>;
                if constexpr( detail::PartTimed<P> ) {
                    const std::optional<time::TimePoint> at = p.wake_at();
                    if( at && ( !earliest || *at < *earliest ) ) {
                        earliest = at;
                    }
                }
            } );
            return earliest;
        }

        void due( Telegraph &telegraph, time::TimePoint now ) noexcept
            requires( detail::PartDue<Parts> || ... )
        {
            each( telegraph, [&]( auto &p, std::size_t /*part*/ ) {
                using P = std::remove_cvref_t<decltype( p )>;
                if constexpr( detail::PartTimed<P> && detail::PartDue<P> ) {
                    if( const std::optional<time::TimePoint> at = p.wake_at();
                        at && !( now < *at ) ) {
                        p.due( telegraph, now );
                    }
                }
            } );
        }

        /** @brief Each part's values (sq::Save), for a model that keeps them. */
        template<typename S>
            requires( detail::PartSaves<Parts, S> || ... )
        void save( S &save ) noexcept
        {
            visit( [&]( auto &p, std::size_t /*part*/ ) {
                if constexpr( detail::PartSaves<std::remove_cvref_t<decltype( p )>, S> ) {
                    p.save( save );
                }
            } );
        }

        /** @brief Each part in turn, and its number, to `f`: for what keeps something for each. */
        template<typename F>
        void visit( const F &f ) noexcept
        {
            std::size_t part_number = 0;
            ( f( part<Parts>(), part_number++ ), ... );
        }

    private:
        // The same for its hooks, with the telegraph told which part it is.
        template<typename F>
        void each( Telegraph &telegraph, const F &f ) noexcept
        {
            std::size_t part_number = 0;
            (
                [&] {
                    telegraph.as_part( part_number );
                    f( part<Parts>(), part_number++ );
                }(),
                ... );
        }

        Storage parts_;
};

} // namespace sq::messaging
