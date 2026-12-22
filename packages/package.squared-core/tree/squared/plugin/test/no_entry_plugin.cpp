// loader_test's library with no squared plugin entry: a C function of
// another name.

extern "C" [[gnu::visibility( "default" )]] int not_the_entry() noexcept
{
    return 1;
}
