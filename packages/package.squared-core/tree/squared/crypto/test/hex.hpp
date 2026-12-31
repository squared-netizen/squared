// The crypto tests' bytes as hexadecimal text, as the standards print them.
#pragma once

import std;
import sq.crypto;

namespace test
{

inline std::vector<std::uint8_t> bytes( std::string_view hex )
{
    std::vector<std::uint8_t> out;
    int half = -1;
    for( const char c : hex ) {
        const int digit = c >= '0' && c <= '9'   ? c - '0'
                          : c >= 'a' && c <= 'f' ? c - 'a' + 10
                          : c >= 'A' && c <= 'F' ? c - 'A' + 10
                                                 : -1;
        if( digit < 0 ) {
            continue;
        }
        if( half < 0 ) {
            half = digit;
        } else {
            out.push_back( static_cast<std::uint8_t>( ( half << 4 ) | digit ) );
            half = -1;
        }
    }
    return out;
}

inline std::string hex( sq::crypto::Bytes in )
{
    std::string out;
    for( const std::uint8_t b : in ) {
        out += std::format( "{:02x}", b );
    }
    return out;
}

inline sq::crypto::Bytes text( std::string_view s )
{
    return { reinterpret_cast<const std::uint8_t *>( s.data() ), s.size() };
}

} // namespace test
