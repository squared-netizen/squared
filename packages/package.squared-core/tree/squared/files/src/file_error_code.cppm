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

} // namespace sq::files
