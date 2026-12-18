// The process-wide serial of native contexts: shared by the backends, so an
// object that outlives its Context can tell the context it was made in from
// the one it is drawn in now.

module sq.graphics;

import std;

namespace sq::graphics
{

namespace
{

std::atomic<std::uint64_t> &serials() noexcept
{
    static std::atomic<std::uint64_t> last{ 0 };
    return last;
}

} // namespace

std::uint64_t Context::next_serial() noexcept
{
    return serials().fetch_add( 1, std::memory_order_relaxed ) + 1;
}

std::uint64_t Context::latest_serial() noexcept
{
    return serials().load( std::memory_order_relaxed );
}

std::uint64_t Context::serial() const noexcept
{
    return serial_;
}

} // namespace sq::graphics
