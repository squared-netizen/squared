export module sq.files:src.file_error;

export import :src.file_error_code;
export import sq.errors;

import std;

export namespace sq::files
{

/**
 * @brief Why a file operation failed: sq.errors' shape, as every module's
 * error is. `system` is the errno the system gave, when it gave one; `at`
 * is unused. The path is the caller's: it is not copied in.
 */
using FileError = errors::Error<FileErrorCode>;

/** @brief What an operation that gives nothing back returns: done, or why not. */
using FileResult = errors::Result<void, FileErrorCode>;

} // namespace sq::files
