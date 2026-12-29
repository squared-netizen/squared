// sq::Arena against operator new and std::pmr::monotonic_buffer_resource:
// a frame's worth of small blocks (1000 of 32 bytes), made then all freed,
// 2000 frames; and a frame's line of text, formatted 1000 times.
// `sqmake arena-bench` (docs/design/research/frame-memory.md, Measured).

import sq.memory;

import std;

namespace
{

constexpr int frames = 2000;
constexpr int blocks = 1000;
constexpr std::size_t size = 32;

struct Block
{
        std::array<std::byte, size> bytes{};
};

template<typename F>
double per_frame_ns( F &&frame )
{
    frame(); // warm: pages made real, the allocator's caches filled
    const auto start = std::chrono::steady_clock::now();
    for( int i = 0; i < frames; ++i ) {
        frame();
    }
    const std::chrono::duration<double, std::nano> took = std::chrono::steady_clock::now() - start;
    return took.count() / frames;
}

std::uintptr_t sink = 0;

} // namespace

int main()
{
    std::array<Block *, blocks> held{};
    const double heap = per_frame_ns( [&] {
        for( Block *&b : held ) {
            b = new Block{};
            sink += reinterpret_cast<std::uintptr_t>( b );
        }
        for( Block *b : held ) {
            delete b;
        }
    } );
    std::array<std::byte, 64 * 1024> buffer{};
    const double pmr = per_frame_ns( [&] {
        std::pmr::monotonic_buffer_resource resource( buffer.data(), buffer.size(),
                                                      std::pmr::null_memory_resource() );
        std::pmr::polymorphic_allocator<Block> alloc( &resource );
        for( Block *&b : held ) {
            b = alloc.new_object<Block>();
            sink += reinterpret_cast<std::uintptr_t>( b );
        }
    } );
    sq::Arena arena;
    const double bump = per_frame_ns( [&] {
        arena.reset();
        for( Block *&b : held ) {
            b = &arena.make<Block>();
            sink += reinterpret_cast<std::uintptr_t>( b );
        }
    } );
    const double strings = per_frame_ns( [&] {
        for( int i = 0; i < blocks; ++i ) {
            std::string s =
                std::format( "The zombie hits you for {} damage ({} left).", i, blocks );
            sink += s.size();
        }
    } );
    const double formatted = per_frame_ns( [&] {
        arena.reset();
        for( int i = 0; i < blocks; ++i ) {
            sink +=
                arena.format( "The zombie hits you for {} damage ({} left).", i, blocks ).size();
        }
    } );
    std::println( "1000 blocks of 32 bytes a frame, made and freed: new/delete {:.0f} ns, "
                  "pmr monotonic {:.0f} ns, sq::Arena {:.0f} ns ({:.1f}x new, {:.1f}x pmr)",
                  heap, pmr, bump, heap / bump, pmr / bump );
    std::println( "1000 lines formatted a frame: std::format to std::string {:.0f} ns, "
                  "sq::Arena::format {:.0f} ns ({:.1f}x)",
                  strings, formatted, strings / formatted );
    return sink == 1 ? 1 : 0;
}
