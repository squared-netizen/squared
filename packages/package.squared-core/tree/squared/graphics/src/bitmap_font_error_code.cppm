export module sq.graphics:src.bitmap_font_error_code;

import std;

export namespace sq::graphics
{

/** @brief The broad kind of a BMFont parse or glyph-layout failure. */
enum class BitmapFontErrorKind : std::uint8_t {
    none,
    invalid_argument,
    limit_exceeded,
    malformed,
    unsupported,
    duplicate,
    missing_required,
    invalid_utf8
};

/** @brief Exactly what failed in `BitmapFont::load` or `GlyphLayout::set_text`. */
enum class BitmapFontErrorCode : std::uint8_t {
    none,
    /** all parse limits must be positive. */
    limits_not_positive,
    /** invalid font or glyph-layout options. */
    bad_layout_options,
    /** descriptor exceeds maximum_bytes. */
    too_many_bytes,
    /** line exceeds maximum_line_bytes. */
    line_too_long,
    /** font face exceeds maximum_name_bytes. */
    face_name_too_long,
    /** page count exceeds maximum_pages. */
    too_many_pages,
    /** glyph count exceeds maximum_glyphs. */
    too_many_glyphs,
    /** glyph count is zero or exceeds maximum_glyphs. */
    glyph_count_out_of_range,
    /** kerning count exceeds maximum_kernings. */
    too_many_kernings,
    /** out of memory while parsing. */
    out_of_memory_parsing,
    /** out of memory while laying out. */
    out_of_memory_laying_out,
    /** text expands too far. */
    text_too_long,
    /** expected key=value field. */
    expected_key_value,
    /** unterminated quoted value. */
    unterminated_quote,
    /** unexpected data after quoted value. */
    data_after_quote,
    /** empty field name. */
    empty_field_name,
    /** invalid integer field. */
    not_an_integer,
    /** common metrics must be positive. */
    common_metrics_not_positive,
    /** declared page count does not match descriptor contents. */
    page_count_mismatch,
    /** page ids must be contiguous from zero. */
    page_ids_not_contiguous,
    /** page requires a nonnegative id and safe relative file. */
    bad_page,
    /** glyph references an undeclared page. */
    undeclared_page,
    /** invalid glyph scalar, page, or metrics. */
    bad_glyph,
    /** kerning count must be nonnegative or libGDX -1. */
    bad_kerning_count,
    /** kerning pair contains an invalid scalar. */
    bad_kerning_pair,
    /** descriptor could not be parsed. */
    not_parsed,
    /** text could not be laid out. */
    not_laid_out,
    /** unsupported BMFont record. */
    unsupported_record,
    /** duplicate field in record. */
    duplicate_field,
    /** duplicate info record. */
    duplicate_info,
    /** duplicate common record. */
    duplicate_common,
    /** duplicate chars record. */
    duplicate_chars,
    /** duplicate kernings record. */
    duplicate_kernings,
    /** duplicate page id. */
    duplicate_page,
    /** duplicate glyph id. */
    duplicate_glyph,
    /** duplicate kerning pair. */
    duplicate_kerning,
    /** missing required field. */
    missing_field,
    /** missing font face. */
    missing_face,
    /** descriptor is missing required records. */
    missing_records,
    /** invalid UTF-8. */
    invalid_utf8,
};

/** @brief What failed, in words: fixed text, never null. */
[[nodiscard]] constexpr const char *describe( BitmapFontErrorCode code ) noexcept
{
    switch( code ) {
        case BitmapFontErrorCode::none:
            return "no error";
        case BitmapFontErrorCode::limits_not_positive:
            return "all parse limits must be positive";
        case BitmapFontErrorCode::bad_layout_options:
            return "invalid font or glyph-layout options";
        case BitmapFontErrorCode::too_many_bytes:
            return "descriptor exceeds maximum_bytes";
        case BitmapFontErrorCode::line_too_long:
            return "line exceeds maximum_line_bytes";
        case BitmapFontErrorCode::face_name_too_long:
            return "font face exceeds maximum_name_bytes";
        case BitmapFontErrorCode::too_many_pages:
            return "page count exceeds maximum_pages";
        case BitmapFontErrorCode::too_many_glyphs:
            return "glyph count exceeds maximum_glyphs";
        case BitmapFontErrorCode::glyph_count_out_of_range:
            return "glyph count is zero or exceeds maximum_glyphs";
        case BitmapFontErrorCode::too_many_kernings:
            return "kerning count exceeds maximum_kernings";
        case BitmapFontErrorCode::out_of_memory_parsing:
            return "out of memory while parsing";
        case BitmapFontErrorCode::out_of_memory_laying_out:
            return "out of memory while laying out";
        case BitmapFontErrorCode::text_too_long:
            return "text expands too far";
        case BitmapFontErrorCode::expected_key_value:
            return "expected key=value field";
        case BitmapFontErrorCode::unterminated_quote:
            return "unterminated quoted value";
        case BitmapFontErrorCode::data_after_quote:
            return "unexpected data after quoted value";
        case BitmapFontErrorCode::empty_field_name:
            return "empty field name";
        case BitmapFontErrorCode::not_an_integer:
            return "invalid integer field";
        case BitmapFontErrorCode::common_metrics_not_positive:
            return "common metrics must be positive";
        case BitmapFontErrorCode::page_count_mismatch:
            return "declared page count does not match descriptor contents";
        case BitmapFontErrorCode::page_ids_not_contiguous:
            return "page ids must be contiguous from zero";
        case BitmapFontErrorCode::bad_page:
            return "page requires a nonnegative id and safe relative file";
        case BitmapFontErrorCode::undeclared_page:
            return "glyph references an undeclared page";
        case BitmapFontErrorCode::bad_glyph:
            return "invalid glyph scalar, page, or metrics";
        case BitmapFontErrorCode::bad_kerning_count:
            return "kerning count must be nonnegative or libGDX -1";
        case BitmapFontErrorCode::bad_kerning_pair:
            return "kerning pair contains an invalid scalar";
        case BitmapFontErrorCode::not_parsed:
            return "descriptor could not be parsed";
        case BitmapFontErrorCode::not_laid_out:
            return "text could not be laid out";
        case BitmapFontErrorCode::unsupported_record:
            return "unsupported BMFont record";
        case BitmapFontErrorCode::duplicate_field:
            return "duplicate field in record";
        case BitmapFontErrorCode::duplicate_info:
            return "duplicate info record";
        case BitmapFontErrorCode::duplicate_common:
            return "duplicate common record";
        case BitmapFontErrorCode::duplicate_chars:
            return "duplicate chars record";
        case BitmapFontErrorCode::duplicate_kernings:
            return "duplicate kernings record";
        case BitmapFontErrorCode::duplicate_page:
            return "duplicate page id";
        case BitmapFontErrorCode::duplicate_glyph:
            return "duplicate glyph id";
        case BitmapFontErrorCode::duplicate_kerning:
            return "duplicate kerning pair";
        case BitmapFontErrorCode::missing_field:
            return "missing required field";
        case BitmapFontErrorCode::missing_face:
            return "missing font face";
        case BitmapFontErrorCode::missing_records:
            return "descriptor is missing required records";
        case BitmapFontErrorCode::invalid_utf8:
            return "invalid UTF-8";
    }
    return "unknown";
}

/** @brief The broad kind `code` belongs to. */
[[nodiscard]] constexpr BitmapFontErrorKind kind( BitmapFontErrorCode code ) noexcept
{
    switch( code ) {
        case BitmapFontErrorCode::none:
            return BitmapFontErrorKind::none;
        case BitmapFontErrorCode::limits_not_positive:
        case BitmapFontErrorCode::bad_layout_options:
            return BitmapFontErrorKind::invalid_argument;
        case BitmapFontErrorCode::too_many_bytes:
        case BitmapFontErrorCode::line_too_long:
        case BitmapFontErrorCode::face_name_too_long:
        case BitmapFontErrorCode::too_many_pages:
        case BitmapFontErrorCode::too_many_glyphs:
        case BitmapFontErrorCode::glyph_count_out_of_range:
        case BitmapFontErrorCode::too_many_kernings:
        case BitmapFontErrorCode::out_of_memory_parsing:
        case BitmapFontErrorCode::out_of_memory_laying_out:
        case BitmapFontErrorCode::text_too_long:
            return BitmapFontErrorKind::limit_exceeded;
        case BitmapFontErrorCode::expected_key_value:
        case BitmapFontErrorCode::unterminated_quote:
        case BitmapFontErrorCode::data_after_quote:
        case BitmapFontErrorCode::empty_field_name:
        case BitmapFontErrorCode::not_an_integer:
        case BitmapFontErrorCode::common_metrics_not_positive:
        case BitmapFontErrorCode::page_count_mismatch:
        case BitmapFontErrorCode::page_ids_not_contiguous:
        case BitmapFontErrorCode::bad_page:
        case BitmapFontErrorCode::undeclared_page:
        case BitmapFontErrorCode::bad_glyph:
        case BitmapFontErrorCode::bad_kerning_count:
        case BitmapFontErrorCode::bad_kerning_pair:
        case BitmapFontErrorCode::not_parsed:
        case BitmapFontErrorCode::not_laid_out:
            return BitmapFontErrorKind::malformed;
        case BitmapFontErrorCode::unsupported_record:
            return BitmapFontErrorKind::unsupported;
        case BitmapFontErrorCode::duplicate_field:
        case BitmapFontErrorCode::duplicate_info:
        case BitmapFontErrorCode::duplicate_common:
        case BitmapFontErrorCode::duplicate_chars:
        case BitmapFontErrorCode::duplicate_kernings:
        case BitmapFontErrorCode::duplicate_page:
        case BitmapFontErrorCode::duplicate_glyph:
        case BitmapFontErrorCode::duplicate_kerning:
            return BitmapFontErrorKind::duplicate;
        case BitmapFontErrorCode::missing_field:
        case BitmapFontErrorCode::missing_face:
        case BitmapFontErrorCode::missing_records:
            return BitmapFontErrorKind::missing_required;
        case BitmapFontErrorCode::invalid_utf8:
            return BitmapFontErrorKind::invalid_utf8;
    }
    return BitmapFontErrorKind::malformed;
}

} // namespace sq::graphics
