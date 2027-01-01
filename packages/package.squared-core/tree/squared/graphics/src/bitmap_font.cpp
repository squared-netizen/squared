module sq.graphics;

import std;

namespace sq::graphics
{

// The helpers below were an anonymous namespace in the
// original single translation unit; they are shared now.
using namespace detail;

namespace
{

/// Whether `glyph` is whole on a page of that size, and moves the pen on.
[[nodiscard]] bool fits_page( const BitmapGlyph &glyph, int page_width, int page_height ) noexcept
{
    return glyph.x >= 0 && glyph.y >= 0 && glyph.width >= 0 && glyph.height >= 0 &&
           glyph.x_advance >= 0 && glyph.x <= page_width - glyph.width &&
           glyph.y <= page_height - glyph.height;
}

} // namespace

std::uint64_t BitmapFont::kerning_key( char32_t first, char32_t second ) noexcept
{
    return ( static_cast<std::uint64_t>( first ) << 32U ) | static_cast<std::uint32_t>( second );
}

BitmapFontResult BitmapFont::load( std::string_view descriptor,
                                   const BitmapFontParseLimits &limits ) noexcept
{
    BitmapFontError error;
    if( limits.maximum_bytes == 0 || limits.maximum_line_bytes == 0 || limits.maximum_pages == 0 ||
        limits.maximum_glyphs == 0 || limits.maximum_kernings == 0 ||
        limits.maximum_name_bytes == 0 ) {
        fail( error, BitmapFontErrorCode::limits_not_positive, 0 );
        return std::unexpected( error );
    }
    if( descriptor.size() > limits.maximum_bytes ) {
        fail( error, BitmapFontErrorCode::too_many_bytes, 0 );
        return std::unexpected( error );
    }

    BitmapFont candidate;
    bool saw_info = false;
    bool saw_common = false;
    bool saw_pages = false;
    bool saw_chars = false;
    bool saw_kernings = false;
    std::size_t declared_pages = 0;
    std::size_t declared_glyphs = 0;
    std::size_t declared_kernings = 0;

    std::size_t line_number = 0;
    std::size_t begin = 0;
    while( begin <= descriptor.size() ) {
        const auto newline = descriptor.find( '\n', begin );
        auto line = descriptor.substr( begin, newline == descriptor.npos ? descriptor.size() - begin
                                                                         : newline - begin );
        ++line_number;
        if( !line.empty() && line.back() == '\r' ) {
            line.remove_suffix( 1 );
        }
        if( line.size() > limits.maximum_line_bytes ) {
            fail( error, BitmapFontErrorCode::line_too_long, line_number );
            return std::unexpected( error );
        }

        Fields fields;
        std::string_view tag;
        if( !parse_record( line, tag, fields, error, line_number ) ) {
            return std::unexpected( error );
        }

        if( tag == "info" ) {
            if( saw_info ) {
                fail( error, BitmapFontErrorCode::duplicate_info, line_number );
                return std::unexpected( error );
            }
            saw_info = true;
            const auto face = fields.find( "face" );
            if( face == fields.end() || face->second.empty() ) {
                fail( error, BitmapFontErrorCode::missing_face, line_number );
                return std::unexpected( error );
            }
            if( face->second.size() > limits.maximum_name_bytes ) {
                fail( error, BitmapFontErrorCode::face_name_too_long, line_number );
                return std::unexpected( error );
            }
            candidate.info_.face = face->second;
            int bold = 0;
            int italic = 0;
            int unicode = 0;
            if( !integer_field( fields, "size", candidate.info_.size, error, line_number ) ||
                !integer_field( fields, "bold", bold, error, line_number ) ||
                !integer_field( fields, "italic", italic, error, line_number ) ||
                !integer_field( fields, "unicode", unicode, error, line_number ) ) {
                return std::unexpected( error );
            }
            candidate.info_.bold = bold != 0;
            candidate.info_.italic = italic != 0;
            candidate.info_.unicode = unicode != 0;
        } else if( tag == "common" ) {
            if( saw_common ) {
                fail( error, BitmapFontErrorCode::duplicate_common, line_number );
                return std::unexpected( error );
            }
            saw_common = true;
            int pages = 0;
            if( !integer_field( fields, "lineHeight", candidate.line_height_, error,
                                line_number ) ||
                !integer_field( fields, "base", candidate.baseline_, error, line_number ) ||
                !integer_field( fields, "scaleW", candidate.page_width_, error, line_number ) ||
                !integer_field( fields, "scaleH", candidate.page_height_, error, line_number ) ||
                !integer_field( fields, "pages", pages, error, line_number ) ) {
                return std::unexpected( error );
            }
            if( candidate.line_height_ <= 0 || candidate.baseline_ < 0 ||
                candidate.page_width_ <= 0 || candidate.page_height_ <= 0 || pages <= 0 ) {
                fail( error, BitmapFontErrorCode::common_metrics_not_positive, line_number );
                return std::unexpected( error );
            }
            declared_pages = static_cast<std::size_t>( pages );
            if( declared_pages > limits.maximum_pages ) {
                fail( error, BitmapFontErrorCode::too_many_pages, line_number );
                return std::unexpected( error );
            }
            candidate.pages_.reserve( declared_pages );
        } else if( tag == "page" ) {
            saw_pages = true;
            int id = 0;
            if( !integer_field( fields, "id", id, error, line_number ) ) {
                return std::unexpected( error );
            }
            const auto file = fields.find( "file" );
            if( id < 0 || file == fields.end() || file->second.size() > limits.maximum_name_bytes ||
                !safe_page_path( file == fields.end() ? std::string_view{} : file->second ) ) {
                fail( error, BitmapFontErrorCode::bad_page, line_number );
                return std::unexpected( error );
            }
            if( candidate.pages_.size() == limits.maximum_pages ) {
                fail( error, BitmapFontErrorCode::too_many_pages, line_number );
                return std::unexpected( error );
            }
            const auto page_id = static_cast<std::size_t>( id );
            if( std::ranges::any_of( candidate.pages_, [page_id]( const auto &page ) {
                    return page.id == page_id;
                } ) ) {
                fail( error, BitmapFontErrorCode::duplicate_page, line_number );
                return std::unexpected( error );
            }
            candidate.pages_.push_back( { page_id, std::string{ file->second } } );
        } else if( tag == "chars" ) {
            if( saw_chars ) {
                fail( error, BitmapFontErrorCode::duplicate_chars, line_number );
                return std::unexpected( error );
            }
            saw_chars = true;
            if( !integer_field( fields, "count", declared_glyphs, error, line_number ) ) {
                return std::unexpected( error );
            }
            if( declared_glyphs == 0 || declared_glyphs > limits.maximum_glyphs ) {
                fail( error, BitmapFontErrorCode::glyph_count_out_of_range, line_number );
                return std::unexpected( error );
            }
            candidate.glyphs_.reserve( declared_glyphs );
        } else if( tag == "char" ) {
            if( candidate.glyphs_.size() == limits.maximum_glyphs ) {
                fail( error, BitmapFontErrorCode::too_many_glyphs, line_number );
                return std::unexpected( error );
            }
            int id = 0;
            int page = 0;
            BitmapGlyph glyph;
            if( !integer_field( fields, "id", id, error, line_number ) ||
                !integer_field( fields, "x", glyph.x, error, line_number ) ||
                !integer_field( fields, "y", glyph.y, error, line_number ) ||
                !integer_field( fields, "width", glyph.width, error, line_number ) ||
                !integer_field( fields, "height", glyph.height, error, line_number ) ||
                !integer_field( fields, "xoffset", glyph.x_offset, error, line_number ) ||
                !integer_field( fields, "yoffset", glyph.y_offset, error, line_number ) ||
                !integer_field( fields, "xadvance", glyph.x_advance, error, line_number ) ||
                !integer_field( fields, "page", page, error, line_number ) ) {
                return std::unexpected( error );
            }
            glyph.codepoint = static_cast<char32_t>( id );
            if( id < 0 || !valid_scalar( glyph.codepoint ) || page < 0 ||
                !fits_page( glyph, candidate.page_width_, candidate.page_height_ ) ) {
                fail( error, BitmapFontErrorCode::bad_glyph, line_number );
                return std::unexpected( error );
            }
            glyph.page = static_cast<std::size_t>( page );
            if( std::ranges::any_of( candidate.glyphs_, [&glyph]( const auto &item ) {
                    return item.codepoint == glyph.codepoint;
                } ) ) {
                fail( error, BitmapFontErrorCode::duplicate_glyph, line_number );
                return std::unexpected( error );
            }
            candidate.glyphs_.push_back( glyph );
        } else if( tag == "kernings" ) {
            if( saw_kernings ) {
                fail( error, BitmapFontErrorCode::duplicate_kernings, line_number );
                return std::unexpected( error );
            }
            saw_kernings = true;
            int count = 0;
            if( !integer_field( fields, "count", count, error, line_number ) ) {
                return std::unexpected( error );
            }
            // libGDX's Hiero exporter uses -1 as a no-kerning sentinel.
            if( count < -1 ) {
                fail( error, BitmapFontErrorCode::bad_kerning_count, line_number );
                return std::unexpected( error );
            }
            declared_kernings = count < 0 ? 0 : static_cast<std::size_t>( count );
            if( declared_kernings > limits.maximum_kernings ) {
                fail( error, BitmapFontErrorCode::too_many_kernings, line_number );
                return std::unexpected( error );
            }
            candidate.kernings_.reserve( declared_kernings );
        } else if( tag == "kerning" ) {
            if( candidate.kernings_.size() == limits.maximum_kernings ) {
                fail( error, BitmapFontErrorCode::too_many_kernings, line_number );
                return std::unexpected( error );
            }
            int first = 0;
            int second = 0;
            BitmapKerning kerning;
            if( !integer_field( fields, "first", first, error, line_number ) ||
                !integer_field( fields, "second", second, error, line_number ) ||
                !integer_field( fields, "amount", kerning.amount, error, line_number ) ) {
                return std::unexpected( error );
            }
            kerning.first = static_cast<char32_t>( first );
            kerning.second = static_cast<char32_t>( second );
            if( first < 0 || second < 0 || !valid_scalar( kerning.first ) ||
                !valid_scalar( kerning.second ) ) {
                fail( error, BitmapFontErrorCode::bad_kerning_pair, line_number );
                return std::unexpected( error );
            }
            const auto key = kerning_key( kerning.first, kerning.second );
            if( std::ranges::any_of( candidate.kernings_, [key]( const auto &item ) {
                    return BitmapFont::kerning_key( item.first, item.second ) == key;
                } ) ) {
                fail( error, BitmapFontErrorCode::duplicate_kerning, line_number );
                return std::unexpected( error );
            }
            candidate.kernings_.push_back( kerning );
        } else if( !tag.empty() ) {
            fail( error, BitmapFontErrorCode::unsupported_record, line_number );
            return std::unexpected( error );
        }

        if( newline == descriptor.npos ) {
            break;
        }
        begin = newline + 1;
    }

    if( !saw_info || !saw_common || !saw_pages || !saw_chars ) {
        fail( error, BitmapFontErrorCode::missing_records, 0 );
        return std::unexpected( error );
    }
    if( candidate.pages_.size() != declared_pages ) {
        fail( error, BitmapFontErrorCode::page_count_mismatch, 0 );
        return std::unexpected( error );
    }

    std::ranges::sort( candidate.pages_, {}, &BitmapFontPage::id );
    for( std::size_t index = 0; index < candidate.pages_.size(); ++index ) {
        if( candidate.pages_[index].id != index ) {
            fail( error, BitmapFontErrorCode::page_ids_not_contiguous, 0 );
            return std::unexpected( error );
        }
    }
    for( const auto &glyph : candidate.glyphs_ ) {
        if( glyph.page >= candidate.pages_.size() ) {
            fail( error, BitmapFontErrorCode::undeclared_page, 0 );
            return std::unexpected( error );
        }
    }

    std::ranges::sort( candidate.glyphs_, {}, &BitmapGlyph::codepoint );
    std::ranges::sort( candidate.kernings_, []( const auto &left, const auto &right ) {
        return BitmapFont::kerning_key( left.first, left.second ) <
               BitmapFont::kerning_key( right.first, right.second );
    } );
    *this = std::move( candidate );
    return {};
}

BitmapFontResult BitmapFont::set( BitmapFontParts parts ) noexcept
{
    BitmapFontError error;
    if( parts.line_height <= 0 || parts.baseline < 0 || parts.page_width <= 0 ||
        parts.page_height <= 0 ) {
        fail( error, BitmapFontErrorCode::common_metrics_not_positive, 0 );
        return std::unexpected( error );
    }
    if( parts.pages.empty() || parts.glyphs.empty() ) {
        fail( error, BitmapFontErrorCode::missing_records, 0 );
        return std::unexpected( error );
    }
    for( std::size_t index = 0; index < parts.pages.size(); ++index ) {
        if( parts.pages[index].id != index ) {
            fail( error, BitmapFontErrorCode::page_ids_not_contiguous, index );
            return std::unexpected( error );
        }
    }
    for( std::size_t index = 0; index < parts.glyphs.size(); ++index ) {
        const BitmapGlyph &glyph = parts.glyphs[index];
        if( !valid_scalar( glyph.codepoint ) ||
            !fits_page( glyph, parts.page_width, parts.page_height ) ) {
            fail( error, BitmapFontErrorCode::bad_glyph, index );
            return std::unexpected( error );
        }
        if( glyph.page >= parts.pages.size() ) {
            fail( error, BitmapFontErrorCode::undeclared_page, index );
            return std::unexpected( error );
        }
    }
    std::ranges::sort( parts.glyphs, {}, &BitmapGlyph::codepoint );
    const auto twice = std::ranges::adjacent_find( parts.glyphs, {}, &BitmapGlyph::codepoint );
    if( twice != parts.glyphs.end() ) {
        fail( error, BitmapFontErrorCode::duplicate_glyph,
              static_cast<std::size_t>( twice - parts.glyphs.begin() ) );
        return std::unexpected( error );
    }
    BitmapFont made;
    made.info_ = std::move( parts.info );
    made.line_height_ = parts.line_height;
    made.baseline_ = parts.baseline;
    made.page_width_ = parts.page_width;
    made.page_height_ = parts.page_height;
    made.pages_ = std::move( parts.pages );
    made.glyphs_ = std::move( parts.glyphs );
    *this = std::move( made );
    return {};
}

void BitmapFont::clear() noexcept
{
    *this = BitmapFont{};
}

bool BitmapFont::valid() const noexcept
{
    return line_height_ > 0 && page_width_ > 0 && page_height_ > 0 && !pages_.empty() &&
           !glyphs_.empty();
}

const BitmapGlyph *BitmapFont::glyph( char32_t codepoint ) const noexcept
{
    if( glyphs_.empty() || codepoint < glyphs_.front().codepoint ) {
        return nullptr;
    }
    // A font starts with ASCII, whole and in order: such a glyph is as far
    // in as its code is from the first's. What is further on is looked for.
    const std::size_t straight = codepoint - glyphs_.front().codepoint;
    if( straight < glyphs_.size() && glyphs_[straight].codepoint == codepoint ) {
        return &glyphs_[straight];
    }
    const auto found = std::ranges::lower_bound( glyphs_, codepoint, {}, &BitmapGlyph::codepoint );
    return found != glyphs_.end() && found->codepoint == codepoint ? &*found : nullptr;
}

int BitmapFont::kerning( char32_t first, char32_t second ) const noexcept
{
    if( kernings_.empty() ) {
        return 0; // as most have none
    }
    const std::uint64_t pair = kerning_key( first, second );
    const auto found =
        std::ranges::lower_bound( kernings_, pair, {}, []( const BitmapKerning &one ) {
            return kerning_key( one.first, one.second );
        } );
    return found != kernings_.end() && kerning_key( found->first, found->second ) == pair
               ? found->amount
               : 0;
}

} // namespace sq::graphics
