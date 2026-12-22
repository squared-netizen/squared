// loader_test's library built for another interface version: its entry says
// 2, as a library built by a later squared would, and gives no object.

import sq.plugin;

namespace
{

const sq::plugin::Entry entry{
    .magic = sq::plugin::entry_magic, .interface = 2, .library = nullptr, .failure = nullptr
};

} // namespace

extern "C" [[gnu::visibility( "default" )]] const sq::plugin::Entry *sq_plugin_entry() noexcept
{
    return &entry;
}
