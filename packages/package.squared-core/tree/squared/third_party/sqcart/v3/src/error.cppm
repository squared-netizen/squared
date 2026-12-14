// SPDX-License-Identifier: MIT
//
// sq.cart:error — what can go wrong, as a value, in squared's shape
// (sq.errors): every fallible operation returns Result<T>, and its Error is
// 12 bytes that own nothing:
//
//   code    what went wrong, one code each (Code below); its Kind (kind())
//           is the coarse class callers branch on (not found, busy, ...)
//   system  errno where the system gave one; for a JSON code, sq.data's
//           JsonErrorCode; else 0
//   at      the number it concerns, where there is one: an entry's place in
//           its commit's index, a chunk's number, a byte offset, a count;
//           else 0. The entry's path is what the caller asked for, or what
//           its loop is on: not copied in.
//
//   if (auto r = cart.read(e); !r.has_value()) {
//       log(e.path, r.error().what());              // "a broken zstd frame"
//       if (kind(r.error().code) == Kind::integrity) ...
//   }
//
// what() is fixed text (describe()); nothing throws past the module's
// boundary.

export module sq.cart:error;

import std;
import sq.errors;

export namespace sq::cart {

/// The coarse class of a Code: what a caller decides on.
enum class Kind : std::uint8_t {
    none,
    io,           ///< the file system or a read failed
    malformed,    ///< the bytes are not a conforming 3.0 cartridge
    unsupported,  ///< a version, feature, codec or algorithm this reader lacks
    limit,        ///< past a limit of §3.8
    path,         ///< a path breaks §4.1
    json,         ///< JSON that is not I-JSON (§5)
    integrity,    ///< a digest does not match
    not_found,    ///< no such entry
    busy,         ///< another writer holds the cartridge's lock (§10.2)
    conflict,     ///< the cartridge is not the state a caller built on (a Drive's journal, say)
};

// One code a failure, grouped by kind. The list keeps the enum, each code's
// kind and its text in one place: a code is added by one line.
// clang-format off
#define SQ_CART_CODES(X) \
    X(none, none, "no error") \
    /* io */ \
    X(io, io, "the file system failed") \
    X(open_failed, io, "cannot open the file") \
    X(not_regular_file, io, "not a regular file") \
    X(read_failed, io, "cannot read the file") \
    X(shrank, io, "the file shrank while it was read") \
    X(write_failed, io, "cannot write the file") \
    X(create_failed, io, "cannot create the file") \
    X(already_exists, io, "the file already exists") \
    X(rename_failed, io, "cannot rename the file into place") \
    X(truncate_failed, io, "cannot truncate the file") \
    X(flush_failed, io, "cannot flush the file to storage") \
    X(folder_open_failed, io, "cannot open the folder") \
    X(folder_flush_failed, io, "cannot flush the folder to storage") \
    X(folder_create_failed, io, "cannot make the folder") \
    X(folder_read_failed, io, "cannot read the folder") \
    X(not_a_folder, io, "not a folder") \
    X(folder_not_empty, io, "the folder is not empty (merge to write into it)") \
    X(size_unreadable, io, "cannot read the file's size") \
    X(changed_since_opened, io, "the file changed since the folder was opened") \
    X(source_changed, io, "the source file changed: fewer bytes than were staged") \
    X(source_too_short, io, "the source file holds fewer bytes than the range asked for") \
    X(lock_open_failed, io, "cannot open the lock") \
    X(lock_failed, io, "cannot lock the cartridge") \
    X(lock_write_failed, io, "cannot write the lock") \
    X(lock_create_failed, io, "cannot create the lock") \
    X(lock_take_failed, io, "cannot take the lock") \
    X(out_of_memory, io, "out of memory for zstd") \
    X(compress_failed, io, "zstd could not compress the content") \
    X(journal_set_aside_failed, io, "cannot set a Drive journal aside") \
    /* malformed */ \
    X(malformed, malformed, "not a conforming 3.0 cartridge") \
    X(read_past_end, malformed, "a read past the end of the cartridge") \
    X(header_too_short, malformed, "shorter than a 3.0 header") \
    X(no_magic, malformed, "not a 3.0 cartridge (no magic)") \
    X(header_size, malformed, "a header size other than 8192") \
    X(no_valid_commit, malformed, "no superblock names a valid commit") \
    X(commit_no_magic, malformed, "a commit record with no SQCOMMIT magic") \
    X(commit_hash, malformed, "a commit record that fails its SHA-256") \
    X(index_kind, malformed, "a commit with an unknown index kind") \
    X(full_index_with_chain, malformed, "a full index with a delta chain length") \
    X(delta_without_chain, malformed, "a delta index with no chain length") \
    X(delta_without_previous, malformed, "a delta index with no previous commit") \
    X(previous_not_before, malformed, "a commit whose previous commit does not come before it") \
    X(chain_length_mismatch, malformed, "a delta chain length that does not follow its predecessor's") \
    X(index_unaddressable, malformed, "an index too large to address") \
    X(region_outside_commit, malformed, "a commit region that lies outside the commit") \
    X(regions_overlap, malformed, "two regions of a commit overlap") \
    X(string_outside_table, malformed, "a string outside its string table") \
    X(string_past_table, malformed, "a string running past its string table") \
    X(string_not_utf8, malformed, "a string that is not valid UTF-8") \
    X(entry_no_path, malformed, "an index entry with no path") \
    X(entry_unreadable_path, malformed, "an index entry with no readable path") \
    X(index_unsorted, malformed, "an index that is not sorted, or names a path twice") \
    X(reserved_flags, malformed, "an entry with reserved flag bits set") \
    X(tombstone_with_content, malformed, "a tombstone with content or metadata") \
    X(tombstone_in_full_index, malformed, "a tombstone in a full index") \
    X(empty_with_run, malformed, "an empty entry with a run") \
    X(dictionary_id_unused, malformed, "a dictionary ID on an entry that uses none") \
    X(dictionary_id_missing, malformed, "codec 2 with no dictionary ID") \
    X(stored_size_mismatch, malformed, "a stored entry whose stored size is not its size") \
    X(unchunked_too_large, malformed, "an unchunked entry past the unchunked limit: it must be chunked") \
    X(chunk_table_size, malformed, "a chunk table of the wrong size") \
    X(mappable_unaligned, malformed, "a mappable entry that is not stored at a 16384-byte boundary") \
    X(dictionary_entry_form, malformed, "a dictionary entry that is readable, or not stored or zstd") \
    X(dictionary_entry_path, malformed, "a dictionary outside SQ-INF/dictionaries/<id>.zdict") \
    X(zstd_run_too_large, malformed, "a zstd run larger than its content could need") \
    X(live_count_mismatch, malformed, "a live entry count other than the commit's") \
    X(undeclared_feature, malformed, "the state uses a feature its commit does not declare") \
    X(run_outside_regions, malformed, "a run that lies outside the data regions") \
    X(chunk_table_outside_regions, malformed, "a chunk table that lies outside the chunk-table regions") \
    X(no_manifest, malformed, "no live SQ-INF/manifest.json") \
    X(manifest_not_object, malformed, "the manifest is not a JSON object") \
    X(manifest_format, malformed, "the manifest's format is not squared-cartridge") \
    X(manifest_fields, malformed, "the manifest has no id, version or kind") \
    X(manifest_case_sensitive, malformed, "the manifest's case_sensitive is not true or false") \
    X(not_chunked, malformed, "not a chunked entry") \
    X(chunk_size, malformed, "a chunk that does not hold its size") \
    X(chunk_codec, malformed, "a chunk with an unknown codec") \
    X(chunk_dictionary, malformed, "a chunk whose dictionary ID does not fit its codec") \
    X(stored_chunk_size, malformed, "a stored chunk that is not its size") \
    X(chunk_outside_regions, malformed, "a chunk that lies outside the data regions") \
    X(dictionary_missing, malformed, "a dictionary an entry names is not in the cartridge") \
    X(dictionary_not_flagged, malformed, "a dictionary not flagged as one") \
    X(dictionary_codec, malformed, "a dictionary not stored or zstd") \
    X(dictionary_id_mismatch, malformed, "a dictionary whose own header names another dictionary ID") \
    X(signature_truncated, malformed, "a truncated signature block") \
    X(signature_trailing_bytes, malformed, "bytes after the last signature in its block") \
    X(zstd_not_frame, malformed, "not a zstd frame, or a truncated one") \
    X(zstd_skippable, malformed, "a skippable zstd frame where content belongs") \
    X(zstd_no_size, malformed, "a zstd frame that does not give its content size") \
    X(zstd_size_mismatch, malformed, "a zstd frame whose content size is not the entry's") \
    X(zstd_broken, malformed, "a broken zstd frame") \
    X(zstd_trailing_bytes, malformed, "bytes after the zstd frame in its run") \
    X(zstd_unwanted_dictionary, malformed, "a zstd frame that wants a dictionary the record does not name") \
    X(zstd_wrong_dictionary, malformed, "a zstd frame for another dictionary than the record names") \
    X(zstd_bad_dictionary, malformed, "an unusable zstd dictionary") \
    X(zstd_decode_failed, malformed, "zstd could not decode the frame") \
    X(zstd_decoded_size, malformed, "a zstd frame that decoded to another size than its own") \
    X(folder_not_cartridge, malformed, "the folder is not a cartridge: no SQ-INF/manifest.json") \
    X(entries_json_reserved, malformed, "SQ-INF/entries.json is the exploded form's, not an entry") \
    X(orphan_record, malformed, "a record in SQ-INF/entries.json for a file that is not there (§6)") \
    X(file_entry_edit, malformed, "a range or resize of an entry put from a file: commit it first") \
    X(flags_not_writable, malformed, "flags a writer may not set") \
    X(signing_needs_manifest, malformed, "signing needs a manifest with an id and a version") \
    X(empty_chunked, malformed, "an empty entry cannot be chunked") \
    X(nothing_staged, malformed, "nothing staged to commit") \
    X(manifest_required, malformed, "a cartridge needs SQ-INF/manifest.json (§4.1)") \
    X(staged_before_compact, malformed, "commit or discard what is staged before compacting") \
    X(too_few_samples, malformed, "too few samples to train a dictionary on (8 at least; hundreds is better)") \
    X(training_failed, malformed, "zstd could not train a dictionary") \
    X(trained_wrong_id, malformed, "zstd trained a dictionary with another ID") \
    X(journal_not_journal, malformed, "not a Drive journal") \
    X(journal_header_crc, malformed, "a Drive journal's header does not match its CRC") \
    /* unsupported */ \
    X(unsupported, unsupported, "something this reader lacks") \
    X(major_version, unsupported, "a format major version this reader lacks") \
    X(manifest_version, unsupported, "the manifest's format_version is not 3") \
    X(unknown_features, unsupported, "a commit that requires features this reader lacks") \
    X(window_27, unsupported, "zstd windows up to 2^27 (zstd-window-27), past this reader's") \
    X(codec_unknown, unsupported, "an entry codec this reader lacks") \
    X(zstd_window, unsupported, "a zstd window past this reader's") \
    X(read_only, unsupported, "mounted read-only, or unmounted") \
    X(not_writable, unsupported, "not writable: its entry has no w flag (§4.2)") \
    /* limit */ \
    X(limit, limit, "past a limit") \
    X(delta_chain_too_long, limit, "a delta chain past the limit") \
    X(too_many_entries, limit, "more entries in one index than the limit") \
    X(string_too_long, limit, "a string past the string limit") \
    X(entry_too_large, limit, "an entry past the entry size limit") \
    X(too_many_signatures, limit, "more signatures in one block than the limit") \
    X(signer_name_too_long, limit, "a signer name too long") \
    X(file_too_large, limit, "a file past the size limit") \
    X(unchunked_limit, limit, "past 64 MiB an entry must be chunked") \
    X(fat_4gib, limit, "the cartridge would pass 4 GiB on a FAT file system (§10.6)") \
    X(staging_full, limit, "the Drive holds as many changes as it may: commit first") \
    /* path */ \
    X(path, path, "a path that breaks §4.1") \
    X(path_empty, path, "an empty path") \
    X(path_too_long, path, "a path past the path limit") \
    X(path_not_utf8, path, "a path that is not valid UTF-8") \
    X(path_not_nfc, path, "a path not in Normalization Form C (pack converts a Mac's decomposed names)") \
    X(path_absolute, path, "an absolute path") \
    X(path_control, path, "a control character in a path") \
    X(path_reserved_character, path, "'\\' or ':' in a path") \
    X(path_segment, path, "an empty, '.' or '..' segment in a path") \
    X(case_collision, path, "two paths that are one on a case-insensitive file system") \
    X(nfc_collision, path, "two names in the folder that are one in NFC") \
    X(windows_name, path, "a name Windows cannot create (§4.1)") \
    X(symbolic_link, path, "a symbolic link: refused, not followed (§6)") \
    X(folder_unusable, path, "not a folder this can use (a link?)") \
    X(not_a_file, path, "not a regular file") \
    X(path_kept, path, "the manifest and dictionaries keep their paths (§4.1, §4.3)") \
    X(keep_dot_folder, path, "keep: only a top-level folder named with a dot (.git)") \
    X(keep_no_folder, path, "keep: no such folder at the top") \
    X(leave_out_outside, path, "leave_out: only a path in the folder, outside SQ-INF") \
    X(drive_sq_inf, path, "the Drive does not write or move files in SQ-INF/") \
    /* json */ \
    X(json, json, "JSON that is not I-JSON") \
    X(json_unwritable, json, "JSON that cannot be written in canonical form") \
    X(entries_not_object, json, "SQ-INF/entries.json, or a record in it, is not an object") \
    X(entries_flag, json, "an unknown flag in SQ-INF/entries.json") \
    X(entries_member, json, "a member of SQ-INF/entries.json that is not one, or not of its type") \
    X(attributes_not_canonical, json, "attributes must be stored in canonical (RFC 8785) form") \
    X(time_range, json, "a created or updated time beyond ±(2^53 − 1) ms") \
    /* integrity */ \
    X(digest_mismatch, integrity, "the content does not match its digest") \
    X(chunk_hash_mismatch, integrity, "a chunk does not match its hash") \
    X(chunk_table_digest, integrity, "the chunk table does not match the entry's digest") \
    X(compaction_digest, integrity, "compaction changed the content digest") \
    X(content_digest_mismatch, integrity, "the content digest is not the commit's") \
    X(signature_invalid, integrity, "a signature that does not verify") \
    /* not found */ \
    X(not_found, not_found, "no such entry") \
    X(deleted, not_found, "the entry is deleted") \
    X(range_past_end, not_found, "a range past the end of the entry") \
    X(not_staged, not_found, "no such entry (stage its content with put)") \
    X(no_dictionary, not_found, "no such dictionary") \
    X(no_such_file, not_found, "no such file") \
    /* busy */ \
    X(busy, busy, "the cartridge is being written by another process") \
    X(busy_other_host, busy, "the cartridge is held by a process on another host: only it can say it is gone") \
    /* conflict */ \
    X(conflict, conflict, "the cartridge is not the state the caller built on") \
    X(journal_record_unparsed, conflict, "a Drive journal record that does not parse") \
    X(journal_rename_missing, conflict, "a Drive journal renames a file that is not there") \
    X(journal_base_missing, conflict, "a Drive journal's file builds on an entry the cartridge does not hold") \
    X(journal_orphan_chunk, conflict, "a Drive journal chunk for no file") \
    X(journal_behind, conflict, "a Drive journal made on an earlier commit: another writer committed since (mount with discard_journal to set it aside)")
// clang-format on

enum class Code : std::uint16_t {
#define SQ_CART_CODE(name, kind, text) name,
    SQ_CART_CODES(SQ_CART_CODE)
#undef SQ_CART_CODE
};

/// The coarse class of `code`.
[[nodiscard]] constexpr Kind kind(Code code) noexcept {
    switch (code) {
#define SQ_CART_CODE(name, kind, text) \
    case Code::name: return Kind::kind;
        SQ_CART_CODES(SQ_CART_CODE)
#undef SQ_CART_CODE
    }
    return Kind::malformed;
}

/// Fixed text for `code`: never null, never freed (sq.errors' what()).
[[nodiscard]] constexpr const char* describe(Code code) noexcept {
    switch (code) {
#define SQ_CART_CODE(name, kind, text) \
    case Code::name: return text;
        SQ_CART_CODES(SQ_CART_CODE)
#undef SQ_CART_CODE
    }
    return "unknown";
}

/// A Kind's name ("not_found").
[[nodiscard]] constexpr std::string_view to_string(Kind k) noexcept {
    switch (k) {
        case Kind::none: return "none";
        case Kind::io: return "io";
        case Kind::malformed: return "malformed";
        case Kind::unsupported: return "unsupported";
        case Kind::limit: return "limit";
        case Kind::path: return "path";
        case Kind::json: return "json";
        case Kind::integrity: return "integrity";
        case Kind::not_found: return "not_found";
        case Kind::busy: return "busy";
        case Kind::conflict: return "conflict";
    }
    return "unknown";
}

/// The name of `code`'s kind.
[[nodiscard]] constexpr std::string_view to_string(Code code) noexcept { return to_string(kind(code)); }

using Error = sq::errors::Error<Code>;

template <class T>
using Result = sq::errors::Result<T, Code>;

/// An error, ready to return from a function returning Result<T>: `at` the
/// number it concerns (past 32 bits, the most 32 bits hold), `system` errno
/// or 0.
[[nodiscard]] inline std::unexpected<Error> fail(Code code, std::uint64_t at = 0, int system = 0) noexcept {
    const auto at32 = static_cast<std::uint32_t>(std::min<std::uint64_t>(at, 0xffffffffu));
    return std::unexpected(Error{code, system, at32});
}

/// `e` again, for a caller's Result of another type.
[[nodiscard]] inline std::unexpected<Error> fail(const Error& e) noexcept { return std::unexpected(e); }

}  // namespace sq::cart
