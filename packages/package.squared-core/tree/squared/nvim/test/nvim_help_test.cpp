// help_file_of and help_entry: a tag found in a tags file; an entry taken
// from its tag line to the next entry, its markup out and its tabs
// expanded; a rule and a line limit ending it; a tag not there.

#include <stdio.h>

import std;
import sq.nvim;

namespace
{

#define CHECK( ... )                                                                               \
    do {                                                                                           \
        if( !( __VA_ARGS__ ) ) {                                                                   \
            std::fprintf( stderr, "nvim_help_test.cpp:%d: %s\n", __LINE__, #__VA_ARGS__ );         \
            std::abort();                                                                          \
        }                                                                                          \
    } while( false )

using sq::nvim::help_entry;
using sq::nvim::help_file_of;

constexpr std::string_view tags = ":w\tediting.txt\t/*:w*\n"
                                  ":write\tediting.txt\t/*:write*\n"
                                  ":write_a\tediting.txt\t/*:write_a*\n"
                                  ":wq\tediting.txt\t/*:wq*\n";

constexpr std::string_view help =
    "*editing.txt*\tFor Nvim.\n"
    "\n"
    "==============================================================================\n"
    "5. Writing\t\t\t\t\t*write* *save-file*\n"
    "\n"
    "\t\t\t\t\t\t\t*:w* *:write*\n"
    ":w[rite] [++opt]\tWrite the whole buffer to the current file.  See\n"
    "\t\t\t|:wq| for writing and quitting.\n"
    "\n"
    "\t\t\t\t\t\t\t*:write_a*\n"
    ":w[rite] >> {file}\tAppend to {file}.\n"
    "Example: >\n"
    "\t:w >> log\n"
    "<\n"
    "Heading ~\n"
    "==============================================================================\n"
    "6. Quitting\t\t\t\t\t*:wq*\n"
    ":wq\tWrite and quit.\n";

void finds_the_file()
{
    CHECK( help_file_of( tags, ":write" ) == "editing.txt" );
    CHECK( help_file_of( tags, ":w" ) == "editing.txt" );
    CHECK( help_file_of( tags, ":wr" ).empty() ); // whole tags only
    CHECK( help_file_of( tags, ":wq" ) == "editing.txt" );
    CHECK( help_file_of( tags, "" ).empty() );
    CHECK( help_file_of( "", ":w" ).empty() );
}

void takes_one_entry()
{
    const std::string entry = help_entry( help, ":write" );
    // The tag line goes; the tabs line up at 8 columns; |:wq| is :wq.
    CHECK( entry == ":w[rite] [++opt]        Write the whole buffer to the current file.  See\n"
                    "                        :wq for writing and quitting." );
    CHECK( help_entry( help, ":w" ) == entry ); // a tag on the same line: the same entry
}

void markup_and_a_rule()
{
    // The example's '>' and '<' and the heading's '~' go; the rule ends it.
    CHECK( help_entry( help, ":write_a" ) == ":w[rite] >> {file}      Append to {file}.\n"
                                             "Example:\n"
                                             "        :w >> log\n"
                                             "\n"
                                             "Heading" );
    // A tag at the end of a heading line: the heading is the entry's start.
    CHECK( help_entry( help, ":wq" ) == "6. Quitting\n:wq     Write and quit." );
}

void limits()
{
    CHECK( help_entry( help, ":write", 1 ) ==
           ":w[rite] [++opt]        Write the whole buffer to the current file.  See" );
    CHECK( help_entry( help, ":nothing" ).empty() );
    CHECK( help_entry( help, "" ).empty() );
    CHECK( help_entry( "", ":w" ).empty() );
    // Words with stars in them define nothing: a*b*c, *a b*.
    CHECK( help_entry( "x a*b*c y\n", "b" ).empty() );
    CHECK( help_entry( "x *a b* y\n", "a b" ).empty() );
}

void nvims_own()
{
    // The installed runtime's, when this machine has one: a real entry comes.
    const std::filesystem::path doc = "/usr/share/nvim/runtime/doc";
    std::ifstream tags_in( doc / "tags", std::ios::binary );
    if( !tags_in ) {
        return;
    }
    const std::string all{ std::istreambuf_iterator<char>( tags_in ), {} };
    const std::string_view file = help_file_of( all, ":write" );
    CHECK( file == "editing.txt" );
    std::ifstream help_in( doc / std::string( file ), std::ios::binary );
    const std::string text{ std::istreambuf_iterator<char>( help_in ), {} };
    const std::string entry = help_entry( text, ":write" );
    CHECK( entry.starts_with( ":w[rite]" ) );
    CHECK( entry.find( '*' ) == std::string::npos && entry.find( '\t' ) == std::string::npos );
    std::fprintf( stderr, "%s\n----\n", entry.c_str() );
}

} // namespace

int main()
{
    finds_the_file();
    takes_one_entry();
    markup_and_a_rule();
    limits();
    nvims_own();
    std::puts( "nvim_help_test: ok" );
    return 0;
}
