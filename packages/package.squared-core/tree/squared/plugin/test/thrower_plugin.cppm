// loader_test's library whose make() throws: the entry keeps what it threw.

export module thrower_plugin;

import sq.plugin;
import std;

export namespace thrower_plugin
{

sq::plugin::Library &make()
{
    throw std::runtime_error( "no tiles to draw" );
}

} // namespace thrower_plugin
