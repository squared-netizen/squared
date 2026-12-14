export module sq.font:face_error;

export import sq.errors;
import std;

export namespace sq::font
{

/** @brief Which step with a face failed. */
enum class FaceErrorCode : std::uint8_t {
    none,
    /** FreeType itself could not start (out of memory). */
    library,
    /** The file could not be read as a font: missing, or not one FreeType reads. */
    open,
    /** A file holding several faces (a .ttc) has no face of that index. */
    no_such_face,
    /** The face cannot be set to that size (a bitmap font without it), or 0 was asked. */
    size,
    /** No face is open. */
    not_open,
    /** A `FontSet` holds as many faces as it can (`FontSet::max_faces`). */
    set_full,
};

/** @brief Fixed text for `code` (what `FaceError::what()` gives). */
[[nodiscard]] constexpr const char *describe( FaceErrorCode code ) noexcept
{
    switch( code ) {
        case FaceErrorCode::none:
            return "no error";
        case FaceErrorCode::library:
            return "FreeType could not start";
        case FaceErrorCode::open:
            return "not a font FreeType reads, or not found";
        case FaceErrorCode::no_such_face:
            return "the file has no face of that index";
        case FaceErrorCode::size:
            return "the face cannot be set to that size";
        case FaceErrorCode::not_open:
            return "no face is open";
        case FaceErrorCode::set_full:
            return "the font set holds as many faces as it can";
    }
    return "unknown";
}

/**
 * @brief Why a `Face` or `FontSet` call failed: sq.errors' shape. `system`
 * is FreeType's own error code (0 when FreeType gave none).
 */
using FaceError = errors::Error<FaceErrorCode>;

/** @brief Done (true), or the FaceError that says why not. */
using FaceResult = errors::Result<void, FaceErrorCode>;

} // namespace sq::font
