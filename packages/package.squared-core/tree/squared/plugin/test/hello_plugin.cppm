// loader_test's library: a plugin as its author writes one, plain C++ in its
// own module. build.lua names hello_plugin::make; squared writes the entry.

export module hello_plugin;

import sq.plugin;
import std;

export namespace hello_plugin
{

class Hello final : public sq::plugin::Library
{
    public:
        [[nodiscard]] std::string_view id() const noexcept override { return "hello"; }

        [[nodiscard]] void *query( std::string_view interface_id,
                                   std::uint32_t version ) noexcept override
        {
            // One later interface, to show query: a std::string the test reads back as text.
            if( interface_id == "test.greeting" && version == 1 ) {
                return greeting_.data();
            }
            // The play window's interface: the test hands an int as the
            // activity, and on_create counts the calls in it.
            if( interface_id == sq::plugin::play_interface &&
                version == sq::plugin::play_version ) {
                return &play_;
            }
            return nullptr;
        }

    private:
        static void on_create( void *activity, const void *, std::size_t ) noexcept
        {
            ++*static_cast<int *>( activity );
        }

        sq::plugin::Play play_{ .on_create = &Hello::on_create };
        std::string greeting_ = std::format( "hello from {}", "a plugin library" );
};

sq::plugin::Library &make()
{
    static Hello hello;
    return hello;
}

} // namespace hello_plugin
