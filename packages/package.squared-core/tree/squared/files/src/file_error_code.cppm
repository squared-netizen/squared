export module sq.files:src.file_error_code;

import std;

export namespace sq::files
{

/** @brief Stable error categories produced by file system operations. */
enum class FileErrorCode : std::uint8_t {
    None,
    NotFound,
    NotADirectory,
    IsADirectory,
    PermissionDenied,
    ReadOnly,
    TooLarge,
    AlreadyExists,
    InvalidPath,
    NotSupported,
    IoFailure,
    /// The file was cut short while mapped: some bytes read as zeros (MappedFile::cut_short).
    CutShort
};

/** @brief Fixed text for `code` (what `FileError::what()` gives). */
[[nodiscard]] constexpr const char *describe( FileErrorCode code ) noexcept
{
    switch( code ) {
        case FileErrorCode::None:
            return "no error";
        case FileErrorCode::NotFound:
            return "no such file or directory";
        case FileErrorCode::NotADirectory:
            return "not a directory";
        case FileErrorCode::IsADirectory:
            return "is a directory";
        case FileErrorCode::PermissionDenied:
            return "permission denied";
        case FileErrorCode::ReadOnly:
            return "read-only";
        case FileErrorCode::TooLarge:
            return "too large";
        case FileErrorCode::AlreadyExists:
            return "already exists";
        case FileErrorCode::InvalidPath:
            return "invalid path";
        case FileErrorCode::NotSupported:
            return "not supported here (no root for this file type, or the path leaves it)";
        case FileErrorCode::IoFailure:
            return "input or output failed";
        case FileErrorCode::CutShort:
            return "cut short while mapped: read it again";
    }
    return "unknown file error";
}

} // namespace sq::files
