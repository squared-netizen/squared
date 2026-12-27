// sq.function: FunctionRef's size, its empty value, and what it refers to:
// a lambda, a function, a callable object; arguments and results passed
// through; and that making and calling one allocates nothing.

#include <stdio.h>

import sq.dev;
import sq.function;

import std;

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

int twice( int value ) noexcept
{
    return value * 2;
}

int add( int a, int b )
{
    return a + b;
}

struct Counter
{
        int calls = 0;
        void operator()() noexcept { ++calls; }
};

int call_with( sq::FunctionRef<int( int ) noexcept> f, int value ) noexcept
{
    return f ? f( value ) : -1;
}

std::string joined( sq::FunctionRef<std::string( std::string_view, std::string_view )> f )
{
    return f( "left", "right" );
}

void move_only( sq::FunctionRef<int( std::unique_ptr<int> )> f )
{
    CHECK( f( std::make_unique<int>( 7 ) ) == 7 );
}

} // namespace

int main()
{
    static_assert( sizeof( sq::FunctionRef<void()> ) == 2 * sizeof( void * ) );
    static_assert( sizeof( sq::FunctionRef<int( int, int ) noexcept> ) == 2 * sizeof( void * ) );
    static_assert( std::is_trivially_copyable_v<sq::FunctionRef<void()>> );
    // A noexcept FunctionRef takes only what cannot throw.
    static_assert(
        !std::is_constructible_v<sq::FunctionRef<int( int, int ) noexcept>, decltype( &add )> );
    static_assert( std::is_constructible_v<sq::FunctionRef<int( int, int )>, decltype( &add )> );

    // Empty: its zero, and nullptr.
    const sq::FunctionRef<int( int ) noexcept> none{};
    CHECK( !none );
    CHECK( call_with( {}, 3 ) == -1 );
    CHECK( call_with( nullptr, 3 ) == -1 );

    // A lambda with captures, written in the call.
    int base = 10;
    CHECK( call_with( [&base]( int v ) noexcept { return base + v; }, 5 ) == 15 );

    // A function.
    CHECK( call_with( twice, 4 ) == 8 );
    CHECK( call_with( &twice, 6 ) == 12 );
    const sq::FunctionRef<int( int, int )> plus = add;
    CHECK( plus( 2, 3 ) == 5 );

    // An object, called in place: what it changes is the object's own.
    Counter counter;
    const sq::FunctionRef<void() noexcept> bump = counter;
    bump();
    bump();
    CHECK( counter.calls == 2 );

    // Arguments and results, a move-only argument among them.
    CHECK( joined( []( std::string_view a, std::string_view b ) {
               return std::string( a ) + "+" + std::string( b );
           } ) == "left+right" );
    move_only( []( std::unique_ptr<int> p ) { return *p; } );

    // Making and calling one allocates nothing, even for captures far past
    // std::function's small buffer.
    std::array<int, 16> many{};
    many.fill( 1 );
    sq::dev::frame_begin();
    const int sum =
        call_with( [&many, &base]( int v ) noexcept { return many[0] + many[15] + base + v; }, 1 );
    const sq::dev::FrameAllocations made = sq::dev::frame_end();
    CHECK( sum == 13 );
    CHECK( made.count == 0 );

    if( failures != 0 ) {
        std::println( stderr, "function_ref_test: {} failed", failures );
        return 1;
    }
    std::println( "function_ref_test: ok" );
    return 0;
}
