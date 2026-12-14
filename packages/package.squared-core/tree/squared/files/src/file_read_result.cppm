export module sq.files:src.file_read_result;

export import :src.file_error;

import std;

export namespace sq::files
{

/** @brief Bytes read from one file, or why they could not be. */
using FileReadResult = errors::Result<std::vector<std::byte>, FileErrorCode>;

} // namespace sq::files
