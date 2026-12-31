module sq.openpgp;

import sq.crypto;
import std;
import :src.packet;

namespace sq::openpgp::detail
{

PgpResult<int> Buffered::peek()
{
    if( at_ == end_ ) {
        const auto got = under_.read( held_ );
        if( !got.has_value() ) {
            return std::unexpected( got.error() );
        }
        at_ = 0;
        end_ = *got;
        if( end_ == 0 ) {
            return -1;
        }
    }
    return held_[at_];
}

PgpResult<int> Buffered::get()
{
    auto c = peek();
    if( c.has_value() && *c >= 0 ) {
        ++at_;
        ++taken_;
    }
    return c;
}

PgpResult<std::size_t> Buffered::read( MutableBytes out )
{
    if( at_ == end_ ) {
        if( out.size() >= held_.size() ) {
            auto got = under_.read( out );
            taken_ += got.has_value() ? *got : 0;
            return got;
        }
        if( const auto c = peek(); !c.has_value() ) {
            return std::unexpected( c.error() );
        }
    }
    const std::size_t size = std::min( out.size(), end_ - at_ );
    std::copy_n( held_.begin() + static_cast<std::ptrdiff_t>( at_ ), size, out.begin() );
    at_ += size;
    taken_ += size;
    return size;
}

PgpResult<void> PacketReader::length( int first )
{
    more_parts_ = false;
    const auto bytes = [this]( int count, std::uint64_t start ) -> PgpResult<std::uint64_t> {
        std::uint64_t out = start;
        for( int i = 0; i < count; ++i ) {
            const auto c = in_.get();
            if( !c.has_value() ) {
                return std::unexpected( c.error() );
            }
            if( *c < 0 ) {
                return failed( PgpErrorCode::Truncated, 0, in_.taken() );
            }
            out = ( out << 8U ) | static_cast<std::uint64_t>( *c );
        }
        return out;
    };
    if( first < 0 ) {
        return failed( PgpErrorCode::Truncated, 0, in_.taken() );
    }
    if( first < 192 ) {
        left_ = static_cast<std::uint64_t>( first );
        return {};
    }
    if( first < 224 ) {
        const auto low = bytes( 1, 0 );
        if( !low.has_value() ) {
            return std::unexpected( low.error() );
        }
        left_ = ( static_cast<std::uint64_t>( first - 192 ) << 8U ) + *low + 192;
        return {};
    }
    if( first < 255 ) {
        // A part of a body whose size was not known when it was written.
        left_ = std::uint64_t{ 1 } << ( static_cast<unsigned>( first ) & 31U );
        more_parts_ = true;
        return {};
    }
    const auto size = bytes( 4, 0 );
    if( !size.has_value() ) {
        return std::unexpected( size.error() );
    }
    left_ = *size;
    return {};
}

PgpResult<Tag> PacketReader::next()
{
    if( tag_ != Tag::None ) {
        std::array<std::uint8_t, 4096> skipped{};
        for( ;; ) {
            const auto got = read( skipped );
            if( !got.has_value() ) {
                return std::unexpected( got.error() );
            }
            if( *got == 0 ) {
                break;
            }
        }
    }
    tag_ = Tag::None;
    endless_ = false;
    const auto first = in_.get();
    if( !first.has_value() ) {
        return std::unexpected( first.error() );
    }
    if( *first < 0 ) {
        return Tag::None;
    }
    const auto head = static_cast<unsigned>( *first );
    if( ( head & 0x80U ) == 0 ) {
        return failed( PgpErrorCode::Damaged, 0, in_.taken() );
    }
    if( ( head & 0x40U ) != 0 ) {
        tag_ = static_cast<Tag>( head & 0x3fU );
        const auto c = in_.get();
        if( !c.has_value() ) {
            return std::unexpected( c.error() );
        }
        if( auto r = length( *c ); !r.has_value() ) {
            return std::unexpected( r.error() );
        }
        // Only what holds data may come in parts, the first of them no small one.
        const bool data = tag_ == Tag::Compressed || tag_ == Tag::Unprotected ||
                          tag_ == Tag::Literal || tag_ == Tag::Protected ||
                          tag_ == Tag::LibreProtected;
        if( more_parts_ && ( !data || left_ < 512 ) ) {
            return failed( PgpErrorCode::Damaged, 0, in_.taken() );
        }
        return tag_ == Tag::None ? failed( PgpErrorCode::Damaged, 0, in_.taken() )
                                 : PgpResult<Tag>( tag_ );
    }
    tag_ = static_cast<Tag>( ( head >> 2U ) & 15U );
    if( tag_ == Tag::None ) {
        return failed( PgpErrorCode::Damaged, 0, in_.taken() );
    }
    more_parts_ = false;
    left_ = 0;
    if( ( head & 3U ) == 3 ) {
        endless_ = true;
        return tag_;
    }
    for( unsigned i = 0; i < 1U << ( head & 3U ); ++i ) {
        const auto c = in_.get();
        if( !c.has_value() ) {
            return std::unexpected( c.error() );
        }
        if( *c < 0 ) {
            return failed( PgpErrorCode::Truncated, 0, in_.taken() );
        }
        left_ = ( left_ << 8U ) | static_cast<std::uint64_t>( *c );
    }
    return tag_;
}

PgpResult<std::size_t> PacketReader::read( MutableBytes out )
{
    if( endless_ ) {
        return in_.read( out );
    }
    while( left_ == 0 ) {
        if( !more_parts_ ) {
            return 0U;
        }
        const auto c = in_.get();
        if( !c.has_value() ) {
            return std::unexpected( c.error() );
        }
        if( auto r = length( *c ); !r.has_value() ) {
            return std::unexpected( r.error() );
        }
    }
    const auto got = in_.read(
        out.first( static_cast<std::size_t>( std::min<std::uint64_t>( out.size(), left_ ) ) ) );
    if( !got.has_value() ) {
        return got;
    }
    if( *got == 0 && !out.empty() ) {
        return failed( PgpErrorCode::Truncated, 0, in_.taken() );
    }
    left_ -= *got;
    return got;
}

PgpResult<std::vector<std::uint8_t>> PacketReader::body( std::size_t limit )
{
    return read_all( *this, limit );
}

void put_number( std::vector<std::uint8_t> &out, std::uint64_t value, std::size_t size )
{
    for( std::size_t i = size; i > 0; --i ) {
        out.push_back( static_cast<std::uint8_t>( value >> ( 8 * ( i - 1 ) ) ) );
    }
}

void put_bytes( std::vector<std::uint8_t> &out, Bytes bytes )
{
    out.insert( out.end(), bytes.begin(), bytes.end() );
}

void put_integer( std::vector<std::uint8_t> &out, Bytes number )
{
    const std::size_t bits = crypto::bit_size( number );
    put_number( out, bits, 2 );
    put_bytes( out, number.last( ( bits + 7 ) / 8 ) );
}

void put_integer( Secret &out, Bytes number )
{
    const std::size_t bits = crypto::bit_size( number );
    const std::array<std::uint8_t, 2> size{ static_cast<std::uint8_t>( bits >> 8U ),
                                            static_cast<std::uint8_t>( bits ) };
    out.append( size );
    out.append( number.last( ( bits + 7 ) / 8 ) );
}

namespace
{

void put_length( std::vector<std::uint8_t> &out, std::size_t size )
{
    if( size < 192 ) {
        put_number( out, size, 1 );
    } else if( size < 8384 ) {
        put_number( out, size - 192 + ( std::size_t{ 192 } << 8U ), 2 );
    } else {
        put_number( out, 255, 1 );
        put_number( out, size, 4 );
    }
}

} // namespace

std::vector<std::uint8_t> packet( Tag tag, Bytes body )
{
    std::vector<std::uint8_t> out;
    out.reserve( body.size() + 6 );
    out.push_back( static_cast<std::uint8_t>( 0xc0U | static_cast<unsigned>( tag ) ) );
    put_length( out, body.size() );
    put_bytes( out, body );
    return out;
}

PgpResult<void> write_packet( Sink &out, Tag tag, Bytes body )
{
    return out.write( packet( tag, body ) );
}

PgpResult<void> PartsSink::write( Bytes bytes )
{
    while( !bytes.empty() ) {
        const std::size_t size = std::min( bytes.size(), stream_buffer - held_.size() );
        put_bytes( held_, bytes.first( size ) );
        bytes = bytes.subspan( size );
        // Kept until more comes: the last part must not be one of these.
        if( held_.size() == stream_buffer && !bytes.empty() ) {
            std::vector<std::uint8_t> head;
            if( !begun_ ) {
                head.push_back(
                    static_cast<std::uint8_t>( 0xc0U | static_cast<unsigned>( tag_ ) ) );
                begun_ = true;
            }
            head.push_back( static_cast<std::uint8_t>( 224 + std::countr_zero( stream_buffer ) ) );
            if( auto r = under_.write( head ); !r.has_value() ) {
                return r;
            }
            if( auto r = under_.write( held_ ); !r.has_value() ) {
                return r;
            }
            held_.clear();
        }
    }
    return {};
}

PgpResult<void> PartsSink::finish()
{
    std::vector<std::uint8_t> head;
    if( !begun_ ) {
        head.push_back( static_cast<std::uint8_t>( 0xc0U | static_cast<unsigned>( tag_ ) ) );
    }
    put_length( head, held_.size() );
    if( auto r = under_.write( head ); !r.has_value() ) {
        return r;
    }
    return under_.write( held_ );
}

} // namespace sq::openpgp::detail
