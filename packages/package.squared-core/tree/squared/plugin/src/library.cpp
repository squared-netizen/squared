// sq.plugin's library side (library.cppm).

module sq.plugin;

import std;

namespace sq::plugin::inline v1
{

const Entry *entry_for( Library &( *make )() ) noexcept
{
    // Made once, on the first call: the app calls the entry once per load.
    static const Entry entry = [make]() noexcept {
        Entry made{ .magic = entry_magic,
                    .interface = interface_version,
                    .library = nullptr,
                    .failure = nullptr };
        static std::string failure;
#if defined( __cpp_exceptions )
        try {
            made.library = &make();
        } catch( const std::exception &thrown ) {
            failure = thrown.what();
            made.failure = failure.c_str();
        } catch( ... ) {
            failure = "an exception that is not a std::exception";
            made.failure = failure.c_str();
        }
#else
        made.library = &make(); // a library built without them throws none
#endif
        return made;
    }();
    return &entry;
}

} // namespace sq::plugin::inline v1
