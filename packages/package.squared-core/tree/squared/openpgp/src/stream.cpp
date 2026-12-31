module;

#include <unistd.h>

#include <cerrno>

module sq.openpgp;

import sq.crypto;
import std;

namespace sq::openpgp
{

PgpResult<std::size_t> MemorySource::read( MutableBytes out )
{
    const std::size_t size = std::min( out.size(), left_.size() );
    std::ranges::copy( left_.first( size ), out.begin() );
    left_ = left_.subspan( size );
    return size;
}

PgpResult<std::size_t> FileSource::read( MutableBytes out )
{
    for( ;; ) {
        const auto got = ::read( descriptor_, out.data(), out.size() );
        if( got >= 0 ) {
            return static_cast<std::size_t>( got );
        }
        if( errno != EINTR ) {
            return failed( PgpErrorCode::File, errno );
        }
    }
}

PgpResult<void> FileSink::write( Bytes bytes )
{
    while( !bytes.empty() ) {
        const auto put = ::write( descriptor_, bytes.data(), bytes.size() );
        if( put < 0 ) {
            if( errno == EINTR ) {
                continue;
            }
            return failed( PgpErrorCode::File, errno );
        }
        bytes = bytes.subspan( static_cast<std::size_t>( put ) );
    }
    return {};
}

PgpResult<std::vector<std::uint8_t>> read_all( Source &source, std::size_t limit )
{
    std::vector<std::uint8_t> out;
    std::size_t used = 0;
    for( ;; ) {
        if( used > limit ) {
            return failed( PgpErrorCode::TooLarge );
        }
        out.resize( std::min( limit + 1, std::max<std::size_t>( used * 2, 4096 ) ) );
        const auto got = source.read( MutableBytes( out ).subspan( used ) );
        if( !got.has_value() ) {
            return std::unexpected( got.error() );
        }
        if( *got == 0 ) {
            out.resize( used );
            return out;
        }
        used += *got;
    }
}

} // namespace sq::openpgp
