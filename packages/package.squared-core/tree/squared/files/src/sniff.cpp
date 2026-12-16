module sq.files;

import std;

namespace sq::files
{

namespace
{

struct Signature
{
        std::uint16_t offset;
        std::string_view bytes;
        std::string_view kind;
        std::string_view mime;
};

using namespace std::string_view_literals;

// First match wins, so a longer signature goes before a shorter one that
// begins the same way. Each is the format's documented magic number.
// clang-format off
constexpr std::array signatures = {
    Signature{ 0, "\x89PNG\r\n\x1A\n"sv, "PNG image", "image/png" },
    Signature{ 0, "\xFF\xD8\xFF"sv, "JPEG image", "image/jpeg" },
    Signature{ 0, "GIF87a"sv, "GIF image", "image/gif" },
    Signature{ 0, "GIF89a"sv, "GIF image", "image/gif" },
    Signature{ 0, "II*\0"sv, "TIFF image", "image/tiff" },
    Signature{ 0, "MM\0*"sv, "TIFF image", "image/tiff" },
    Signature{ 0, "\0\0\1\0"sv, "Windows icon", "image/vnd.microsoft.icon" },
    Signature{ 0, "%PDF-"sv, "PDF document", "application/pdf" },
    Signature{ 0, "PK\3\4"sv, "ZIP archive", "application/zip" },
    Signature{ 0, "PK\5\6"sv, "ZIP archive (empty)", "application/zip" },
    Signature{ 0, "\x1F\x8B"sv, "gzip data", "application/gzip" },
    Signature{ 0, "\x28\xB5\x2F\xFD"sv, "Zstandard data", "application/zstd" },
    Signature{ 0, "\xFD" "7zXZ\0"sv, "XZ data", "application/x-xz" },
    Signature{ 0, "BZh"sv, "bzip2 data", "application/x-bzip2" },
    Signature{ 0, "7z\xBC\xAF\x27\x1C"sv, "7-Zip archive", "application/x-7z-compressed" },
    Signature{ 257, "ustar"sv, "tar archive", "application/x-tar" },
    Signature{ 0, "!<arch>\n"sv, "ar archive (static library)", "application/x-archive" },
    Signature{ 0, "SQLite format 3\0"sv, "SQLite database", "application/vnd.sqlite3" },
    Signature{ 0, "\0asm"sv, "WebAssembly module", "application/wasm" },
    Signature{ 0, "BC\xC0\xDE"sv, "LLVM bitcode", "application/x-llvm-bitcode" },
    Signature{ 0, "CPCH"sv, "Clang module or precompiled header", "application/x-clang-ast" },
    Signature{ 0, "dex\n"sv, "Android DEX bytecode", "application/vnd.android.dex" },
    Signature{ 0, "\xFE\xED\xFA\xCE"sv, "Mach-O binary", "application/x-mach-binary" },
    Signature{ 0, "\xFE\xED\xFA\xCF"sv, "Mach-O binary", "application/x-mach-binary" },
    Signature{ 0, "\xCE\xFA\xED\xFE"sv, "Mach-O binary", "application/x-mach-binary" },
    Signature{ 0, "\xCF\xFA\xED\xFE"sv, "Mach-O binary", "application/x-mach-binary" },
    Signature{ 0, "\xCA\xFE\xBA\xBE"sv, "Java class or Mach-O universal binary", "application/octet-stream" },
    Signature{ 0, "MZ"sv, "Windows executable", "application/vnd.microsoft.portable-executable" },
    Signature{ 0, "OggS"sv, "Ogg media", "application/ogg" },
    Signature{ 0, "fLaC"sv, "FLAC audio", "audio/flac" },
    Signature{ 0, "ID3"sv, "MP3 audio", "audio/mpeg" },
    Signature{ 4, "ftyp"sv, "MP4 media", "video/mp4" },
    Signature{ 0, "\x1A\x45\xDF\xA3"sv, "Matroska or WebM media", "video/x-matroska" },
    Signature{ 0, "\0\1\0\0"sv, "TrueType font", "font/ttf" },
    Signature{ 0, "OTTO"sv, "OpenType font", "font/otf" },
    Signature{ 0, "ttcf"sv, "font collection", "font/collection" },
    Signature{ 0, "wOFF"sv, "WOFF font", "font/woff" },
    Signature{ 0, "wOF2"sv, "WOFF2 font", "font/woff2" },
    Signature{ 0, "\xEF\xBB\xBF"sv, "UTF-8 text with BOM", "text/plain" },
};
// clang-format on

[[nodiscard]] bool at( std::span<const std::byte> head, std::size_t offset,
                       std::string_view bytes ) noexcept
{
    if( offset + bytes.size() > head.size() ) {
        return false;
    }
    for( std::size_t i = 0; i < bytes.size(); ++i ) {
        if( head[offset + i] != static_cast<std::byte>( bytes[i] ) ) {
            return false;
        }
    }
    return true;
}

// The two-byte e_type at offset 16, in the byte order at offset 5.
[[nodiscard]] Sniffed elf( std::span<const std::byte> head ) noexcept
{
    Sniffed found{ "ELF file", "application/x-elf", 0, 4 };
    if( head.size() < 18 ) {
        return found;
    }
    const auto lo = std::to_integer<unsigned>( head[5] == std::byte{ 2 } ? head[17] : head[16] );
    const auto hi = std::to_integer<unsigned>( head[5] == std::byte{ 2 } ? head[16] : head[17] );
    switch( hi << 8 | lo ) {
        case 1:
            found.kind = "ELF object";
            found.mime = "application/x-object";
            break;
        case 2:
            found.kind = "ELF executable";
            found.mime = "application/x-executable";
            break;
        case 3:
            // Executables built as PIE are shared objects too: say both.
            found.kind = "ELF shared object or PIE executable";
            found.mime = "application/x-sharedlib";
            break;
        case 4:
            found.kind = "ELF core dump";
            found.mime = "application/x-coredump";
            break;
        default:
            break;
    }
    return found;
}

// RIFF names its form at offset 8.
[[nodiscard]] Sniffed riff( std::span<const std::byte> head ) noexcept
{
    if( at( head, 8, "WEBP" ) ) {
        return { "WebP image", "image/webp", 0, 4 };
    }
    if( at( head, 8, "WAVE" ) ) {
        return { "WAV audio", "audio/wav", 0, 4 };
    }
    if( at( head, 8, "AVI " ) ) {
        return { "AVI video", "video/x-msvideo", 0, 4 };
    }
    return { "RIFF data", "application/octet-stream", 0, 4 };
}

// Valid UTF-8 with no NUL. A sequence cut off by the end of `head` still
// counts, since `head` is often only the start of the file.
[[nodiscard]] bool text( std::span<const std::byte> head ) noexcept
{
    std::size_t i = 0;
    while( i < head.size() ) {
        const auto b = std::to_integer<unsigned>( head[i] );
        if( b == 0 ) {
            return false;
        }
        std::size_t more = 0;
        unsigned least = 0;
        if( b < 0x80 ) {
            ++i;
            continue;
        } else if( b >= 0xC2 && b <= 0xDF ) {
            more = 1;
            least = 0x80;
        } else if( b >= 0xE0 && b <= 0xEF ) {
            more = 2;
            least = 0x800;
        } else if( b >= 0xF0 && b <= 0xF4 ) {
            more = 3;
            least = 0x10000;
        } else {
            return false;
        }
        unsigned code = b & ( 0x3F >> more );
        std::size_t j = 1;
        for( ; j <= more && i + j < head.size(); ++j ) {
            const auto c = std::to_integer<unsigned>( head[i + j] );
            if( ( c & 0xC0 ) != 0x80 ) {
                return false;
            }
            code = code << 6 | ( c & 0x3F );
        }
        if( j > more &&
            ( code < least || code > 0x10FFFF || ( code >= 0xD800 && code <= 0xDFFF ) ) ) {
            return false;
        }
        i += j;
    }
    return true;
}

// "#!/usr/bin/env python3" and "#!/bin/sh" both name their interpreter.
[[nodiscard]] Sniffed script( std::span<const std::byte> head ) noexcept
{
    const std::string_view line( reinterpret_cast<const char *>( head.data() ),
                                 std::min( head.size(), std::size_t{ 128 } ) );
    std::string_view command = line.substr( 2, line.find( '\n' ) - 2 );
    command.remove_prefix( std::min( command.find_first_not_of( ' ' ), command.size() ) );
    std::string_view word = command.substr( 0, command.find( ' ' ) );
    if( word.ends_with( "/env" ) ) {
        command.remove_prefix( std::min( word.size(), command.size() ) );
        command.remove_prefix( std::min( command.find_first_not_of( ' ' ), command.size() ) );
        word = command.substr( 0, command.find( ' ' ) );
    }
    word = word.substr( word.rfind( '/' ) + 1 );
    // clang-format off
    constexpr std::array<std::pair<std::string_view, Sniffed>, 7> known = { {
        { "sh", { "shell script", "text/x-shellscript", 0, 2 } },
        { "bash", { "Bash script", "text/x-shellscript", 0, 2 } },
        { "zsh", { "Zsh script", "text/x-shellscript", 0, 2 } },
        { "python3", { "Python script", "text/x-python", 0, 2 } },
        { "python", { "Python script", "text/x-python", 0, 2 } },
        { "lua", { "Lua script", "text/x-lua", 0, 2 } },
        { "perl", { "Perl script", "text/x-perl", 0, 2 } },
    } };
    // clang-format on
    for( const auto &[name, found] : known ) {
        if( word == name ) {
            return found;
        }
    }
    return { "script", "text/plain", 0, 2 };
}

} // namespace

Sniffed sniff( std::span<const std::byte> head ) noexcept
{
    if( head.size() > sniff_length ) {
        head = head.first( sniff_length );
    }
    if( head.empty() ) {
        return { "empty", "application/x-empty", 0, 0 };
    }
    if( at( head, 0,
            "\x7F"
            "ELF" ) ) {
        return elf( head );
    }
    if( at( head, 0, "RIFF" ) ) {
        return riff( head );
    }
    for( const auto &signature : signatures ) {
        if( at( head, signature.offset, signature.bytes ) ) {
            return { signature.kind, signature.mime, signature.offset,
                     static_cast<std::uint8_t>( signature.bytes.size() ) };
        }
    }
    if( text( head ) ) {
        if( at( head, 0, "#!" ) ) {
            return script( head );
        }
        return { "UTF-8 text", "text/plain", 0, 0 };
    }
    return { "binary data", "application/octet-stream", 0, 0 };
}

std::string magic_hex( std::span<const std::byte> head, std::size_t count )
{
    constexpr std::string_view digits = "0123456789ABCDEF";
    count = std::min( count, head.size() );
    std::string hex;
    hex.reserve( count * 3 );
    for( std::size_t i = 0; i < count; ++i ) {
        if( i != 0 ) {
            hex += ' ';
        }
        const auto b = std::to_integer<unsigned>( head[i] );
        hex += digits[b >> 4];
        hex += digits[b & 0xF];
    }
    return hex;
}

} // namespace sq::files
