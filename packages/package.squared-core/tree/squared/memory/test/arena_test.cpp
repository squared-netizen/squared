// sq.memory: an Arena hands out zeroed, aligned memory; a Scope takes back
// what was pushed inside it; reset keeps the pages and trim gives them back;
// grow extends in place when it can; copy and format make views; and none of
// it touches the heap. ArenaText builds text a piece at a time.

#include <stdio.h>
#include <stdlib.h>

import sq.memory;

import std;

// Every allocation counted (term_test's way: sq.memory depends on nothing).
namespace
{
std::size_t allocations = 0;
} // namespace

void *operator new( std::size_t size )
{
    ++allocations;
    void *p = std::malloc( size == 0 ? 1 : size ); // NOLINT(cppcoreguidelines-no-malloc)
    if( p == nullptr ) {
        std::abort();
    }
    return p;
}
void *operator new[]( std::size_t size )
{
    return operator new( size );
}
void operator delete( void *p ) noexcept
{
    std::free( p ); // NOLINT(cppcoreguidelines-no-malloc)
}
void operator delete( void *p, std::size_t /*size*/ ) noexcept
{
    std::free( p ); // NOLINT(cppcoreguidelines-no-malloc)
}
void operator delete[]( void *p ) noexcept
{
    std::free( p ); // NOLINT(cppcoreguidelines-no-malloc)
}
void operator delete[]( void *p, std::size_t /*size*/ ) noexcept
{
    std::free( p ); // NOLINT(cppcoreguidelines-no-malloc)
}

namespace
{

int failures = 0;

#define CHECK( condition )                                                                         \
    do {                                                                                           \
        if( !( condition ) ) {                                                                     \
            std::println( stderr, "{}:{}: CHECK failed: {}", __FILE__, __LINE__, #condition );     \
            ++failures;                                                                            \
        }                                                                                          \
    } while( false )

struct Point
{
        float x = 0.0F;
        float y = 0.0F;
        std::int32_t id = 0;
};

struct alignas( 64 ) Line
{
        std::array<std::byte, 64> bytes{};
};

static_assert( sq::ArenaValue<Point> );
static_assert( sq::ArenaValue<std::string_view> );
static_assert( !sq::ArenaValue<std::string> );
static_assert( !sq::ArenaValue<std::vector<int>> );

} // namespace

int main()
{
    const std::size_t before = allocations;
    {
        // Its zero is a value: nothing reserved until it is used.
        sq::Arena arena;
        CHECK( arena.reserved() == 0 && arena.committed() == 0 && arena.used() == 0 );

        std::span<Point> points = arena.push<Point>( 3 );
        CHECK( points.size() == 3 );
        CHECK( arena.reserved() == sq::Arena::default_reserve );
        CHECK( arena.committed() == sq::Arena::step );
        for( const Point &p : points ) {
            CHECK( p.x == 0.0F && p.y == 0.0F && p.id == 0 );
        }
        CHECK( arena.push<int>( 0 ).empty() );

        // Aligned for what it holds.
        std::span<Line> lines = arena.push<Line>( 2 );
        CHECK( reinterpret_cast<std::uintptr_t>( lines.data() ) % 64 == 0 );

        Point &one = arena.make<Point>( 1.5F, 2.0F, 7 );
        CHECK( one.x == 1.5F && one.y == 2.0F && one.id == 7 );

        // Dirty memory comes back as zero after a reset.
        std::span<int> numbers = arena.push<int>( 16 );
        std::ranges::fill( numbers, 42 );
        arena.reset();
        CHECK( arena.used() == 0 && arena.committed() == sq::Arena::step );
        std::span<int> again = arena.push<int>( 16 );
        CHECK( std::ranges::all_of( again, []( int v ) noexcept { return v == 0; } ) );

        // A Scope takes back what was pushed inside it, and only that.
        arena.reset();
        std::span<int> kept = arena.push<int>( 4 );
        const std::size_t mark = arena.used();
        {
            const sq::Arena::Scope working = arena.scope();
            static_cast<void>( arena.push<double>( 100 ) );
            {
                const sq::Arena::Scope inner = arena.scope();
                static_cast<void>( arena.push<double>( 50 ) );
            }
            CHECK( arena.used() == mark + ( 100 * sizeof( double ) ) );
        }
        CHECK( arena.used() == mark && kept.size() == 4 );
        // The peak remembers what the scopes used.
        CHECK( arena.peak() >= mark + ( 150 * sizeof( double ) ) );

        // Growing across a step's edge makes pages real as it goes.
        arena.reset();
        std::span<std::byte> big = arena.push<std::byte>( ( 3 * sq::Arena::step ) + 1 );
        CHECK( big.size() == ( 3 * sq::Arena::step ) + 1 );
        CHECK( arena.committed() == 4 * sq::Arena::step );
        big.back() = std::byte{ 1 };

        // trim gives the pages back, keeping what is used (at least a step).
        arena.reset();
        arena.trim();
        CHECK( arena.committed() == sq::Arena::step );
        std::span<std::byte> fresh = arena.push<std::byte>( 3 * sq::Arena::step );
        CHECK(
            std::ranges::all_of( fresh, []( std::byte b ) noexcept { return b == std::byte{}; } ) );

        // grow: in place when it is the newest, else a copy.
        arena.reset();
        std::span<int> list = arena.push<int>( 2 );
        list[0] = 1;
        list[1] = 2;
        std::span<int> longer = arena.grow( list, 3 );
        CHECK( longer.data() == list.data() && longer.size() == 5 );
        CHECK( longer[0] == 1 && longer[1] == 2 && longer[4] == 0 );
        static_cast<void>( arena.push<int>( 1 ) );
        std::span<int> moved = arena.grow( longer, 1 );
        CHECK( moved.data() != longer.data() && moved.size() == 6 );
        CHECK( moved[0] == 1 && moved[1] == 2 && moved[5] == 0 );
        CHECK( arena.grow( std::span<int>{}, 2 ).size() == 2 );

        // copy and format make views, and no string.
        std::string_view copied = arena.copy( "hello" );
        CHECK( copied == "hello" );
        CHECK( arena.copy( {} ).empty() );
        std::string_view formatted = arena.format( "{} of {}: {:.1f}", 3, 12, 2.25 );
        CHECK( formatted == "3 of 12: 2.2" );
        CHECK( copied == "hello" );
        CHECK( arena.format( "" ).empty() );
        // Longer than what is real: made real as it is written.
        arena.reset();
        arena.trim();
        static_cast<void>( arena.push<std::byte>( sq::Arena::step - 4 ) );
        std::string_view across = arena.format( "{:>20}", "x" );
        CHECK( across.size() == 20 && across.back() == 'x' && across.front() == ' ' );
        CHECK( arena.committed() == 2 * sq::Arena::step );

        // A small reserve is a step at least.
        sq::Arena small( 1 );
        static_cast<void>( small.push<char>( 10 ) );
        CHECK( small.reserved() == sq::Arena::step );

        // ArenaText: pieces land one after another, with no copy; something
        // pushed between moves the text to the top, once.
        arena.reset();
        sq::ArenaText text( arena );
        CHECK( text.empty() && text.view().empty() );
        text += "#date\n";
        const char *first = text.view().data();
        text.format( "{}\t{}", 12, "Mar" );
        text += '\n';
        text += std::string_view{};
        CHECK( text.view() == "#date\n12\tMar\n" && text.view().data() == first );
        static_cast<void>( arena.push<int>( 3 ) );
        text += "end";
        CHECK( text.view() == "#date\n12\tMar\nend" && text.view().data() != first );
        text += "!";
        const std::string_view whole = text;
        CHECK( whole == "#date\n12\tMar\nend!" && text.size() == whole.size() );

        // release: back to a new arena's zero.
        arena.release();
        CHECK( arena.reserved() == 0 && arena.committed() == 0 && arena.used() == 0 );
        CHECK( arena.push<int>( 1 ).size() == 1 );
    }
    // None of it touched the heap.
    CHECK( allocations == before );

    if( failures != 0 ) {
        std::println( stderr, "arena_test: {} failed", failures );
        return 1;
    }
    std::println( "arena_test: ok" );
    return 0;
}
