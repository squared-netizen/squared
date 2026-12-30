export module sq.gui:src.resource_error;

export import sq.errors;
import std;

export namespace sq::gui
{

/** @brief What a font or a picture read from a file can be wrong in. */
enum class ResourceErrorCode : std::uint8_t {
    None,
    /// Empty, absolute, or leaving its folder (`..`).
    BadFontPath,
    /// The font has no metrics: its descriptor did not load.
    FontNotLoaded,
    /// A scale that is 0, negative or not a number.
    BadFontScale,
    /// Not one picture for each page the descriptor names.
    WrongFontPages,
    /// An atlas region with no nine-patch splits.
    NoSplits,
    /// Splits below 0, or that meet past the region's own size.
    SplitsPastRegion
};

/** @brief Fixed text for `code` (what `ResourceError::what()` gives). */
[[nodiscard]] constexpr const char *describe( ResourceErrorCode code ) noexcept
{
    switch( code ) {
        case ResourceErrorCode::None:
            return "no error";
        case ResourceErrorCode::BadFontPath:
            return "the font's path is empty or leaves its folder";
        case ResourceErrorCode::FontNotLoaded:
            return "the font has no metrics loaded";
        case ResourceErrorCode::BadFontScale:
            return "the font's scale is not above 0";
        case ResourceErrorCode::WrongFontPages:
            return "the font needs one picture for each of its pages";
        case ResourceErrorCode::NoSplits:
            return "the atlas region has no nine-patch splits";
        case ResourceErrorCode::SplitsPastRegion:
            return "the nine-patch splits do not fit the region";
    }
    return "unknown resource error";
}

/** @brief Why a font or a picture was refused: sq.errors' shape. */
using ResourceError = errors::Error<ResourceErrorCode>;

/** @brief A `T`, or why the file it came from cannot make one. */
template<class T>
using ResourceResult = errors::Result<T, ResourceErrorCode>;

} // namespace sq::gui
