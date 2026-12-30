// sq.function: Callback's size, its empty value, what it holds in place and
// what in one allocation; copies that share it and the last that frees it;
// and that what it holds outlives a call that replaces or destroys it.

#include <stdio.h>

import sq.function;

import std;

// Every allocation counted (term_test's way: sq.function depends on nothing).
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

int twice( int value )
{
    return value * 2;
}

struct Screen
{
        int chosen_at = 0;
        std::string name;

        void chosen( int at ) { chosen_at = at; }
        [[nodiscard]] std::size_t length() const { return name.size(); }
        static void told( void *context, int at ) noexcept
        {
            static_cast<Screen *>( context )->chosen_at = -at;
        }
};

struct Button
{
        sq::Callback<void()> tap;
};

} // namespace

int main()
{
    using Tap = sq::Callback<void()>;
    static_assert( sizeof( Tap ) == 2 * sizeof( void * ) );
    static_assert( sizeof( sq::Callback<int( int, std::string )> ) == 2 * sizeof( void * ) );
    static_assert( std::is_nothrow_move_constructible_v<Tap> );
    static_assert( std::is_nothrow_copy_constructible_v<Tap> );
    // Its copies share what it holds, so nothing in it changes: no mutable lambda.
    static_assert(
        !std::is_constructible_v<Tap, decltype( [n = 0]() mutable { std::ignore = ++n; } )> );
    static_assert( !std::is_constructible_v<Tap, int ( * )( int )> );

    // Empty: its zero, nullptr, and a null function.
    Tap none;
    CHECK( !none );
    CHECK( !Tap( nullptr ) );
    CHECK( !Tap( static_cast<void ( * )()>( nullptr ) ) );

    // In place, nothing allocated: a function, `this`, an index, a bound member.
    Screen screen;
    int count = 0;
    std::size_t before = allocations;
    {
        const sq::Callback<int( int )> function = twice;
        const Tap reference = [&count] { ++count; };
        const sq::Callback<std::size_t()> index = [at = std::size_t{ 7 }] { return at; };
        const sq::Callback<void( int )> member = sq::bind_front<&Screen::chosen>( &screen );
        const sq::Callback<void( int )> context = sq::bind_front<&Screen::told>( &screen );
        const Tap copy = reference;
        const int doubled = function( 4 );
        reference();
        copy();
        const std::size_t at = index();
        member( 3 );
        const int chosen = screen.chosen_at;
        context( 5 );
        const std::size_t made = allocations - before;
        CHECK( made == 0 );
        CHECK( doubled == 8 );
        CHECK( count == 2 );
        CHECK( at == 7 );
        CHECK( chosen == 3 );
        CHECK( screen.chosen_at == -5 );
    }

    // More than a pointer: one allocation, shared by its copies, freed once.
    {
        const auto held = std::make_shared<int>( 40 );
        before = allocations;
        sq::Callback<int( int )> sum = [held, &count]( int v ) { return *held + count + v; };
        const std::size_t made = allocations - before;
        CHECK( made == 1 );
        CHECK( held.use_count() == 2 );
        before = allocations;
        sq::Callback<int( int )> copy = sum;
        const int first = copy( 1 );
        sum = {};
        const int second = copy( 2 );
        const sq::Callback<int( int )> moved = std::move( copy );
        const int third = moved( 3 );
        const std::size_t after = allocations - before;
        CHECK( after == 0 );
        CHECK( first == 43 && second == 44 && third == 45 );
        CHECK( !sum );
        CHECK( held.use_count() == 2 );
        sum = moved;
        sum = moved;
        CHECK( held.use_count() == 2 );
        copy = {};
    }

    // What it holds may be moved in and never copied.
    {
        const sq::Callback<int()> own = [p = std::make_unique<int>( 9 )] { return *p; };
        const sq::Callback<int()> again = own;
        CHECK( own() == 9 && again() == 9 );
        const sq::Callback<int( std::unique_ptr<int> )> takes = []( std::unique_ptr<int> p ) {
            return *p;
        };
        CHECK( takes( std::make_unique<int>( 6 ) ) == 6 );
    }

    // A tap that destroys its own button, and one that gives it another tap:
    // what the lambda holds is there until it returns.
    {
        auto button = std::make_unique<Button>();
        std::string said;
        button->tap = [&button, &said, words = std::string( "still here, all of it" )] {
            button.reset();
            said = words;
        };
        button->tap();
        CHECK( said == "still here, all of it" );

        button = std::make_unique<Button>();
        button->tap = [&button, &said, words = std::string( "the first tap's own words" )] {
            button->tap = [&said] { said = "second"; };
            said = words;
        };
        button->tap();
        CHECK( said == "the first tap's own words" );
        button->tap();
        CHECK( said == "second" );
    }

    if( failures != 0 ) {
        std::println( stderr, "callback_test: {} failed", failures );
        return 1;
    }
    std::println( "callback_test: ok" );
    return 0;
}
