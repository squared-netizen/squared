module sq.data;

import std;

namespace sq::data
{

namespace
{

// ---- writing ------------------------------------------------------------------------------------

void put_byte( std::string &out, unsigned value )
{
    out.push_back( static_cast<char>( static_cast<unsigned char>( value & 0xFFU ) ) );
}

/// `value`'s low `bytes` bytes, most significant first.
void put_big( std::string &out, std::uint64_t value, int bytes )
{
    for( int i = bytes - 1; i >= 0; --i ) {
        put_byte( out, static_cast<unsigned>( value >> ( 8 * i ) ) );
    }
}

void put_unsigned( std::string &out, std::uint64_t v )
{
    if( v <= 0x7FU ) {
        put_byte( out, static_cast<unsigned>( v ) );
    } else if( v <= 0xFFU ) {
        put_byte( out, 0xCCU );
        put_big( out, v, 1 );
    } else if( v <= 0xFFFFU ) {
        put_byte( out, 0xCDU );
        put_big( out, v, 2 );
    } else if( v <= 0xFFFF'FFFFU ) {
        put_byte( out, 0xCEU );
        put_big( out, v, 4 );
    } else {
        put_byte( out, 0xCFU );
        put_big( out, v, 8 );
    }
}

void put_signed( std::string &out, std::int64_t v )
{
    if( v >= 0 ) {
        put_unsigned( out, static_cast<std::uint64_t>( v ) );
        return;
    }
    const auto bits = static_cast<std::uint64_t>( v );
    if( v >= -32 ) {
        put_byte( out, static_cast<unsigned>( bits ) ); // negative fixint
    } else if( v >= std::numeric_limits<std::int8_t>::min() ) {
        put_byte( out, 0xD0U );
        put_big( out, bits, 1 );
    } else if( v >= std::numeric_limits<std::int16_t>::min() ) {
        put_byte( out, 0xD1U );
        put_big( out, bits, 2 );
    } else if( v >= std::numeric_limits<std::int32_t>::min() ) {
        put_byte( out, 0xD2U );
        put_big( out, bits, 4 );
    } else {
        put_byte( out, 0xD3U );
        put_big( out, bits, 8 );
    }
}

/// A length's header: the fix form under `fix_limit`, else 8 (when there is
/// one), 16 or 32 bits. False when it is over 32 bits.
bool put_length( std::string &out, std::size_t n, unsigned fix, std::size_t fix_limit, unsigned at8,
                 unsigned at16, unsigned at32 )
{
    if( n < fix_limit ) {
        put_byte( out, fix | static_cast<unsigned>( n ) );
    } else if( at8 != 0 && n <= 0xFFU ) {
        put_byte( out, at8 );
        put_big( out, n, 1 );
    } else if( n <= 0xFFFFU ) {
        put_byte( out, at16 );
        put_big( out, n, 2 );
    } else if( n <= 0xFFFF'FFFFU ) {
        put_byte( out, at32 );
        put_big( out, n, 4 );
    } else {
        return false;
    }
    return true;
}

bool put_string( std::string &out, std::string_view s )
{
    if( !put_length( out, s.size(), 0xA0U, 32, 0xD9U, 0xDAU, 0xDBU ) ) {
        return false;
    }
    out.append( s );
    return true;
}

bool put_value( std::string &out, const JsonValue &value )
{
    switch( value.type() ) {
        case JsonValue::Type::Null:
            put_byte( out, 0xC0U );
            return true;
        case JsonValue::Type::Boolean:
            put_byte( out, *value.boolean_if() ? 0xC3U : 0xC2U );
            return true;
        case JsonValue::Type::SignedInteger:
            put_signed( out, *value.signed_integer_if() );
            return true;
        case JsonValue::Type::UnsignedInteger:
            put_unsigned( out, *value.unsigned_integer_if() );
            return true;
        case JsonValue::Type::Real:
            put_byte( out, 0xCBU );
            put_big( out, std::bit_cast<std::uint64_t>( *value.real_if() ), 8 );
            return true;
        case JsonValue::Type::String:
            return put_string( out, *value.string_if() );
        case JsonValue::Type::Array: {
            const JsonValue::Array &array = *value.array_if();
            if( !put_length( out, array.size(), 0x90U, 16, 0, 0xDCU, 0xDDU ) ) {
                return false;
            }
            for( const JsonValue &each : array ) {
                if( !put_value( out, each ) ) {
                    return false;
                }
            }
            return true;
        }
        case JsonValue::Type::Object: {
            const JsonValue::Object &object = *value.object_if();
            if( !put_length( out, object.size(), 0x80U, 16, 0, 0xDEU, 0xDFU ) ) {
                return false;
            }
            for( const auto &[key, each] : object ) {
                if( !put_string( out, key ) || !put_value( out, each ) ) {
                    return false;
                }
            }
            return true;
        }
    }
    return false;
}

// ---- reading ------------------------------------------------------------------------------------

class Reader
{
    public:
        Reader( std::string_view bytes, const JsonParseOptions &options ) noexcept
            : bytes_( bytes.substr( 0, std::min( bytes.size(), options.maximum_bytes ) ) )
            , over_limit_( bytes.size() > options.maximum_bytes )
            , options_( options )
        {}

        bool value( JsonValue &out, std::size_t depth );

        [[nodiscard]] std::size_t at() const noexcept { return at_; }
        [[nodiscard]] JsonError error() const noexcept { return error_; }

    private:
        /** @brief The first failure, at the byte read so far; `what` says it where it is called. */
        bool fail( JsonErrorCode code, std::string_view /*what*/ ) noexcept
        {
            if( error_.code == JsonErrorCode::None ) {
                // Out of bytes because of the limit, not because more are coming.
                if( code == JsonErrorCode::Truncated && over_limit_ ) {
                    code = JsonErrorCode::InputTooLarge;
                }
                error_ = JsonError{ .code = code,
                                    .at = static_cast<std::uint32_t>( std::min<std::size_t>(
                                        at_, std::numeric_limits<std::uint32_t>::max() ) ) };
            }
            return false;
        }

        bool need( std::size_t n )
        {
            return bytes_.size() - at_ >= n ||
                   fail( JsonErrorCode::Truncated, "the bytes end inside a value" );
        }

        bool big( int n, std::uint64_t &out )
        {
            if( !need( static_cast<std::size_t>( n ) ) ) {
                return false;
            }
            out = 0;
            for( int i = 0; i < n; ++i ) {
                out = ( out << 8U ) | static_cast<unsigned char>( bytes_[at_++] );
            }
            return true;
        }

        bool text( std::size_t n, JsonValue &out )
        {
            if( !need( n ) ) {
                return false;
            }
            out = JsonValue( std::string( bytes_.substr( at_, n ) ) );
            at_ += n;
            return true;
        }

        bool array( std::size_t n, JsonValue &out, std::size_t depth );
        bool map( std::size_t n, JsonValue &out, std::size_t depth );
        bool ext( std::size_t n, JsonValue &out, std::size_t depth );

        std::string_view bytes_;
        bool over_limit_;
        const JsonParseOptions &options_;
        std::size_t at_ = 0;
        JsonError error_;
};

bool Reader::array( std::size_t n, JsonValue &out, std::size_t depth )
{
    // Each element takes a byte at least: a count past the bytes is cut short.
    if( n > bytes_.size() - at_ ) {
        return fail( JsonErrorCode::Truncated, "the bytes end inside an array" );
    }
    JsonValue::Array items;
    items.reserve( n );
    for( std::size_t i = 0; i < n; ++i ) {
        JsonValue item;
        if( !value( item, depth + 1 ) ) {
            return false;
        }
        items.push_back( std::move( item ) );
    }
    out = JsonValue( std::move( items ) );
    return true;
}

bool Reader::map( std::size_t n, JsonValue &out, std::size_t depth )
{
    if( n > ( bytes_.size() - at_ ) / 2 ) {
        return fail( JsonErrorCode::Truncated, "the bytes end inside a map" );
    }
    JsonValue::Object object;
    for( std::size_t i = 0; i < n; ++i ) {
        JsonValue key;
        const std::size_t key_at = at_;
        if( !value( key, depth + 1 ) ) {
            return false;
        }
        std::string name;
        if( const std::string *s = key.string_if() ) {
            name = *s;
        } else if( const std::int64_t *k = key.signed_integer_if() ) {
            name = std::to_string( *k );
        } else if( const std::uint64_t *u = key.unsigned_integer_if() ) {
            name = std::to_string( *u );
        } else {
            at_ = key_at;
            return fail( JsonErrorCode::InvalidValue,
                         "a map key that is not a string or an integer" );
        }
        JsonValue item;
        if( !value( item, depth + 1 ) ) {
            return false;
        }
        const auto [where, added] = object.try_emplace( std::move( name ), std::move( item ) );
        if( !added && options_.reject_duplicate_keys ) {
            at_ = key_at;
            return fail( JsonErrorCode::DuplicateKey, "a map repeats a key" );
        }
    }
    out = JsonValue( std::move( object ) );
    return true;
}

bool Reader::ext( std::size_t n, JsonValue &out, std::size_t depth )
{
    if( !need( 1 + n ) ) {
        return false;
    }
    const auto type = static_cast<std::int8_t>( static_cast<unsigned char>( bytes_[at_++] ) );
    const std::string_view data = bytes_.substr( at_, n );
    // A handle (nvim's Buffer, Window, Tabpage): an integer, msgpack inside.
    Reader inner( data, options_ );
    JsonValue handle;
    if( inner.value( handle, depth + 1 ) && inner.at() == data.size() &&
        ( handle.signed_integer_if() != nullptr || handle.unsigned_integer_if() != nullptr ) ) {
        at_ += n;
        out = std::move( handle );
        return true;
    }
    JsonValue::Object object;
    object.emplace( "ext", JsonValue( static_cast<std::int64_t>( type ) ) );
    object.emplace( "data", JsonValue( std::string( data ) ) );
    at_ += n;
    out = JsonValue( std::move( object ) );
    return true;
}

bool Reader::value( JsonValue &out, std::size_t depth )
{
    if( depth > options_.maximum_depth ) {
        return fail( JsonErrorCode::NestingTooDeep, "nested deeper than maximum_depth" );
    }
    if( !need( 1 ) ) {
        return false;
    }
    const unsigned head = static_cast<unsigned char>( bytes_[at_++] );
    std::uint64_t n = 0;
    if( head <= 0x7FU ) {
        out = JsonValue( static_cast<std::int64_t>( head ) );
        return true;
    }
    if( head >= 0xE0U ) {
        out = JsonValue( static_cast<std::int64_t>( static_cast<std::int8_t>( head ) ) );
        return true;
    }
    if( ( head & 0xE0U ) == 0xA0U ) {
        return text( head & 0x1FU, out );
    }
    if( ( head & 0xF0U ) == 0x90U ) {
        return array( head & 0x0FU, out, depth );
    }
    if( ( head & 0xF0U ) == 0x80U ) {
        return map( head & 0x0FU, out, depth );
    }
    switch( head ) {
        case 0xC0U:
            out = JsonValue( nullptr );
            return true;
        case 0xC2U:
        case 0xC3U:
            out = JsonValue( head == 0xC3U );
            return true;
        case 0xC4U: // bin 8, 16, 32: its bytes as a String
        case 0xD9U: // str 8, 16, 32
            return big( 1, n ) && text( n, out );
        case 0xC5U:
        case 0xDAU:
            return big( 2, n ) && text( n, out );
        case 0xC6U:
        case 0xDBU:
            return big( 4, n ) && text( n, out );
        case 0xC7U:
            return big( 1, n ) && ext( n, out, depth );
        case 0xC8U:
            return big( 2, n ) && ext( n, out, depth );
        case 0xC9U:
            return big( 4, n ) && ext( n, out, depth );
        case 0xCAU:
            if( !big( 4, n ) ) {
                return false;
            }
            out = JsonValue(
                static_cast<double>( std::bit_cast<float>( static_cast<std::uint32_t>( n ) ) ) );
            return true;
        case 0xCBU:
            if( !big( 8, n ) ) {
                return false;
            }
            out = JsonValue( std::bit_cast<double>( n ) );
            return true;
        case 0xCCU:
        case 0xCDU:
        case 0xCEU:
        case 0xCFU: {
            if( !big( 1 << ( head - 0xCCU ), n ) ) {
                return false;
            }
            // Small enough: a SignedInteger, as a fixint reads.
            out = n <= static_cast<std::uint64_t>( std::numeric_limits<std::int64_t>::max() )
                      ? JsonValue( static_cast<std::int64_t>( n ) )
                      : JsonValue( n );
            return true;
        }
        case 0xD0U:
            if( !big( 1, n ) ) {
                return false;
            }
            out = JsonValue( static_cast<std::int64_t>( static_cast<std::int8_t>( n ) ) );
            return true;
        case 0xD1U:
            if( !big( 2, n ) ) {
                return false;
            }
            out = JsonValue( static_cast<std::int64_t>( static_cast<std::int16_t>( n ) ) );
            return true;
        case 0xD2U:
            if( !big( 4, n ) ) {
                return false;
            }
            out = JsonValue( static_cast<std::int64_t>( static_cast<std::int32_t>( n ) ) );
            return true;
        case 0xD3U:
            if( !big( 8, n ) ) {
                return false;
            }
            out = JsonValue( static_cast<std::int64_t>( n ) );
            return true;
        case 0xD4U: // fixext 1, 2, 4, 8, 16
        case 0xD5U:
        case 0xD6U:
        case 0xD7U:
        case 0xD8U:
            return ext( std::size_t{ 1 } << ( head - 0xD4U ), out, depth );
        case 0xDCU:
            return big( 2, n ) && array( n, out, depth );
        case 0xDDU:
            return big( 4, n ) && array( n, out, depth );
        case 0xDEU:
            return big( 2, n ) && map( n, out, depth );
        case 0xDFU:
            return big( 4, n ) && map( n, out, depth );
        default: // 0xC1: never used
            --at_;
            return fail( JsonErrorCode::Syntax, "a byte that begins no msgpack value" );
    }
}

} // namespace

JsonWriteResult write_msgpack( const JsonValue &value )
{
    std::string bytes;
    if( !put_value( bytes, value ) ) {
        // A string, array or map longer than msgpack's 32-bit lengths.
        return std::unexpected( JsonError{ .code = JsonErrorCode::InputTooLarge } );
    }
    return bytes;
}

MsgpackReadResult read_msgpack( std::string_view bytes, const JsonParseOptions &options )
{
    Reader reader( bytes, options );
    MsgpackValue read;
    if( !reader.value( read.value, 0 ) ) {
        return std::unexpected( reader.error() );
    }
    read.used = reader.at();
    return read;
}

} // namespace sq::data
