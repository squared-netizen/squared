// sniff: what a file's first bytes say it is, from the signature table, the
// ELF header, RIFF's form, a shebang line or a look at the text.

#include <stdio.h>

import sq.files;

import std;

namespace
{

#define CHECK( ... )                                                                               \
    do {                                                                                           \
        if( !( __VA_ARGS__ ) ) {                                                                   \
            std::fprintf( stderr, "sniff_test.cpp:%d: %s\n", __LINE__, #__VA_ARGS__ );             \
            std::abort();                                                                          \
        }                                                                                          \
    } while( false )

using sq::files::magic_hex;
using sq::files::sniff;

std::span<const std::byte> bytes( std::string_view text )
{
    return std::as_bytes( std::span( text.data(), text.size() ) );
}

std::string_view kind( std::string_view text )
{
    return sniff( bytes( text ) ).kind;
}

using namespace std::literals;

void signatures()
{
    const auto png = sniff( bytes( "\x89PNG\r\n\x1A\n\0\0\0\rIHDR"sv ) );
    CHECK( png.kind == "PNG image" );
    CHECK( png.mime == "image/png" );
    CHECK( png.magic_offset == 0 && png.magic_length == 8 );
    CHECK( kind( "\xFF\xD8\xFF\xE0" ) == "JPEG image" );
    CHECK( kind( "%PDF-1.7\n" ) == "PDF document" );
    CHECK( kind( "PK\3\4\x14\0"sv ) == "ZIP archive" );
    CHECK( kind( "\x28\xB5\x2F\xFD\0"sv ) == "Zstandard data" );
    CHECK( kind( "!<arch>\nfoo.o/" ) == "ar archive (static library)" );
    CHECK( kind( "SQLite format 3\0\x10\0"sv ) == "SQLite database" );
    CHECK( kind( "CPCH\1\0"sv ) == "Clang module or precompiled header" );
    CHECK( kind( "OTTO\0\x0A"sv ) == "OpenType font" );

    // A signature away from the start: tar's at 257.
    std::string tar( 300, '\0' );
    tar.replace( 0, 5, "a.txt" );
    tar.replace( 257, 5, "ustar" );
    const auto found = sniff( bytes( tar ) );
    CHECK( found.kind == "tar archive" );
    CHECK( found.magic_offset == 257 && found.magic_length == 5 );
    // Cut before it, the same bytes are just data.
    CHECK( kind( std::string_view( tar ).substr( 0, 200 ) ) == "binary data" );
}

void elf()
{
    // e_ident, then e_type: little-endian (5 = 1), big-endian (5 = 2).
    std::string head = "\x7F"
                       "ELF\2\1\1\0\0\0\0\0\0\0\0\0"s;
    CHECK( kind( head + "\3\0"s ) == "ELF shared object or PIE executable" );
    CHECK( kind( head + "\2\0"s ) == "ELF executable" );
    CHECK( kind( head + "\1\0"s ) == "ELF object" );
    head[5] = '\2';
    CHECK( kind( head + "\0\4"s ) == "ELF core dump" );
    CHECK( kind( "\x7F"
                 "ELF" ) == "ELF file" );
}

void riff()
{
    CHECK( kind( "RIFF\0\0\0\0WEBPVP8 "sv ) == "WebP image" );
    CHECK( kind( "RIFF\0\0\0\0WAVEfmt "sv ) == "WAV audio" );
    CHECK( kind( "RIFF\0\0\0\0????"sv ) == "RIFF data" );
}

void text_and_scripts()
{
    CHECK( kind( "" ) == "empty" );
    CHECK( kind( "int main() { return 0; }\n" ) == "UTF-8 text" );
    CHECK( kind( "caf\xC3\xA9 \xE2\x9C\x93\n" ) == "UTF-8 text" );
    // A sequence cut by the end of the head still counts as text.
    CHECK( kind( "abc\xE2\x9C" ) == "UTF-8 text" );
    CHECK( kind( "abc\0def"sv ) == "binary data" );
    CHECK( kind( "abc\xC0\x80" ) == "binary data" );     // overlong NUL
    CHECK( kind( "abc\xED\xA0\x80" ) == "binary data" ); // a surrogate
    CHECK( kind( "abc\xFF" ) == "binary data" );
    CHECK( kind( "\xEF\xBB\xBFhello" ) == "UTF-8 text with BOM" );

    CHECK( kind( "#!/bin/sh\necho hi\n" ) == "shell script" );
    CHECK( kind( "#!/usr/bin/env python3\n" ) == "Python script" );
    CHECK( kind( "#! /usr/bin/env  lua -e x\n" ) == "Lua script" );
    CHECK( kind( "#!/opt/thing --flag" ) == "script" );
    CHECK( sniff( bytes( "#!/bin/bash\n" ) ).mime == "text/x-shellscript" );
}

void hex()
{
    CHECK( magic_hex( bytes( "\x89PNG\r\n\x1A\n\0"sv ) ) == "89 50 4E 47 0D 0A 1A 0A" );
    CHECK( magic_hex( bytes( "AB" ), 8 ) == "41 42" );
    CHECK( magic_hex( bytes( "ABC" ), 2 ) == "41 42" );
    CHECK( magic_hex( {} ).empty() );
}

} // namespace

int main()
{
    signatures();
    elf();
    riff();
    text_and_scripts();
    hex();
    std::puts( "sniff_test: ok" );
}
