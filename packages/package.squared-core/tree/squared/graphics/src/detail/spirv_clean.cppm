// Internal to the squared build: SPIR-V from clang 23 made fit for any
// Vulkan 1.3 phone, while squared compiles (docs/plans/vulkan-drawing.md,
// Sprint 1; Jesse's pick of 2026-12-23, "Strip it in the build").
//
// clang 23's HLSL front end keeps each texture's and sampler's name as a
// string: a function-local array of 8-bit integers that nothing reads. The
// array's type alone makes the module declare the Int8 capability, which a
// GPU has to support for the pipeline to be made, and not every phone's
// does. LLVM's main branch (24) no longer emits the strings. Until sqterm's
// clang has that fix, clean_spirv takes them out: the 8-bit integer type,
// what is built only from it (arrays, pointers, constants, the Function
// variables holding them), their names, and the capability.
//
// It never guesses. Anything still naming a removed id after the cut, or an
// 8-bit variable outside a function, stops it: `failed` is set, and
// clean_spirv_or_stop turns that into a compile error. Once clang is fixed
// the module holds no 8-bit type and comes back unchanged; then this file
// can go.

export module sq.graphics:src.detail.spirv_clean;

import std;

export namespace sq::graphics::detail
{

/// A SPIR-V module of at most `Words` words, `count` of them in use.
template<std::size_t Words>
struct SpirvWords final
{
        std::array<std::uint32_t, Words> words{};
        std::size_t count{ 0 };
        /// Why the module could not be cleaned; null when it was.
        const char *failed{ nullptr };

        [[nodiscard]] constexpr std::span<const std::uint32_t> view() const noexcept
        {
            return { words.data(), count };
        }
};

namespace spirv
{

// Opcodes and operands (the SPIR-V specification, 1.6).
inline constexpr std::uint32_t k_magic = 0x07230203;
inline constexpr std::size_t k_header_words = 5;
inline constexpr std::uint32_t k_op_source = 3;
inline constexpr std::uint32_t k_op_source_extension = 4;
inline constexpr std::uint32_t k_op_name = 5;
inline constexpr std::uint32_t k_op_member_name = 6;
inline constexpr std::uint32_t k_op_string = 7;
inline constexpr std::uint32_t k_op_extension = 10;
inline constexpr std::uint32_t k_op_ext_inst_import = 11;
inline constexpr std::uint32_t k_op_ext_inst = 12;
inline constexpr std::uint32_t k_op_memory_model = 14;
inline constexpr std::uint32_t k_op_entry_point = 15;
inline constexpr std::uint32_t k_op_execution_mode = 16;
inline constexpr std::uint32_t k_op_capability = 17;
inline constexpr std::uint32_t k_op_type_int = 21;
inline constexpr std::uint32_t k_op_type_float = 22;
inline constexpr std::uint32_t k_op_type_vector = 23;
inline constexpr std::uint32_t k_op_type_matrix = 24;
inline constexpr std::uint32_t k_op_type_image = 25;
inline constexpr std::uint32_t k_op_function = 54;
inline constexpr std::uint32_t k_op_vector_shuffle = 79;
inline constexpr std::uint32_t k_op_composite_extract = 81;
inline constexpr std::uint32_t k_op_composite_insert = 82;
inline constexpr std::uint32_t k_op_type_array = 28;
inline constexpr std::uint32_t k_op_type_runtime_array = 29;
inline constexpr std::uint32_t k_op_type_pointer = 32;
inline constexpr std::uint32_t k_op_constant = 43;
inline constexpr std::uint32_t k_op_constant_composite = 44;
inline constexpr std::uint32_t k_op_variable = 59;
inline constexpr std::uint32_t k_op_decorate = 71;
inline constexpr std::uint32_t k_op_member_decorate = 72;
inline constexpr std::uint32_t k_op_module_processed = 330;
inline constexpr std::uint32_t k_capability_int8 = 39;
inline constexpr std::uint32_t k_storage_function = 7;

/// Whether an instruction's operands after word 0 hold literal strings,
/// whose words are characters, not ids.
[[nodiscard]] constexpr bool has_strings( std::uint32_t op ) noexcept
{
    return op == k_op_source || op == k_op_source_extension || op == k_op_name ||
           op == k_op_member_name || op == k_op_string || op == k_op_extension ||
           op == k_op_ext_inst_import || op == k_op_module_processed;
}

/// Where an instruction's literal numbers start: words from there on are
/// not ids. An instruction this does not know is taken as ids throughout,
/// which can only stop the build, never cut what is used.
[[nodiscard]] constexpr std::size_t literals_from( std::span<const std::uint32_t> at ) noexcept
{
    switch( at[0] & 0xFFFFU ) {
        case k_op_memory_model:
        case k_op_capability:
            return 1;
        case k_op_type_int:
        case k_op_type_float:
        case k_op_execution_mode:
        case k_op_decorate:
        case k_op_member_decorate:
        case k_op_type_pointer:
            return 2;
        case k_op_type_vector:
        case k_op_type_matrix:
        case k_op_type_image:
        case k_op_constant:
            return 3;
        case k_op_composite_extract:
            return 4;
        case k_op_vector_shuffle:
        case k_op_composite_insert:
            return 5;
        default:
            return at.size();
    }
}

/// Whether word `w` of an instruction is an id.
[[nodiscard]] constexpr bool is_id( std::span<const std::uint32_t> at, std::size_t w ) noexcept
{
    const std::uint32_t op = at[0] & 0xFFFFU;
    if( has_strings( op ) ) {
        return false;
    }
    switch( op ) {
        case k_op_ext_inst:
            // type, result, set, instruction number, operands
            return w != 4;
        case k_op_variable:
        case k_op_function:
            // type, result, then a literal (storage class; control), then
            // an id (initialiser; function type)
            return w != 3;
        case k_op_entry_point: {
            // execution model, function, name, interface ids
            if( w <= 2 ) {
                return w == 2;
            }
            std::size_t after = 3;
            while( after < at.size() && ( at[after] >> 24U ) != 0 ) {
                ++after;
            }
            return w > after;
        }
        default:
            return w < literals_from( at );
    }
}

/// The id an instruction removed with the 8-bit type defines, or 0 when it
/// is not one: what is built only from a removed id (`gone`).
template<typename Gone>
[[nodiscard]] constexpr std::uint32_t built_from( std::span<const std::uint32_t> at,
                                                  const Gone &gone ) noexcept
{
    const std::uint32_t op = at[0] & 0xFFFFU;
    const std::size_t size = at.size();
    switch( op ) {
        case k_op_type_array:
        case k_op_type_runtime_array:
            // result, element type
            return size >= 3 && gone( at[2] ) ? at[1] : 0;
        case k_op_type_pointer:
            // result, storage class, pointee
            return size >= 4 && gone( at[3] ) ? at[1] : 0;
        case k_op_constant:
        case k_op_constant_composite:
            // result type, result
            return size >= 3 && gone( at[1] ) ? at[2] : 0;
        case k_op_variable:
            // result type, result, storage class: only a function's own
            // variable; another is read from outside and is not ours to cut
            return size >= 4 && gone( at[1] ) && at[3] == k_storage_function ? at[2] : 0;
        default:
            return 0;
    }
}

} // namespace spirv

/**
 * @brief Take clang 23's unused 8-bit name strings out of a SPIR-V module.
 * @param bytes The module as clang wrote it, little-endian words.
 * @return The module without them, or with `failed` set and nothing cut.
 */
template<std::size_t Bytes>
[[nodiscard]] constexpr SpirvWords<Bytes / 4>
clean_spirv( const unsigned char ( &bytes )[Bytes] ) noexcept
{
    namespace op = spirv;
    SpirvWords<Bytes / 4> out;
    if( Bytes % 4 != 0 || Bytes < op::k_header_words * 4 ) {
        out.failed = "not a SPIR-V module: its size is not whole words";
        return out;
    }
    std::array<std::uint32_t, Bytes / 4> in{};
    for( std::size_t i = 0; i < in.size(); ++i ) {
        in[i] = std::uint32_t{ bytes[i * 4] } | std::uint32_t{ bytes[i * 4 + 1] } << 8U |
                std::uint32_t{ bytes[i * 4 + 2] } << 16U | std::uint32_t{ bytes[i * 4 + 3] } << 24U;
    }
    if( in[0] != op::k_magic ) {
        out.failed = "not a SPIR-V module: no magic number";
        return out;
    }
    const std::uint32_t bound = in[3];

    // Each instruction's first word and length.
    std::vector<std::size_t> starts;
    for( std::size_t at = op::k_header_words; at < in.size(); ) {
        const std::size_t length = in[at] >> 16U;
        if( length == 0 || at + length > in.size() ) {
            out.failed = "not a SPIR-V module: an instruction runs past the end";
            return out;
        }
        starts.push_back( at );
        at += length;
    }
    const auto instruction = [&]( std::size_t index ) {
        const std::size_t at = starts[index];
        return std::span<const std::uint32_t>( in.data() + at, in[at] >> 16U );
    };

    // The ids to remove: the 8-bit integer types, then what is built only
    // from them, until nothing more is.
    std::vector<bool> removed( bound, false );
    const auto gone = [&]( std::uint32_t id ) { return id < bound && removed[id]; };
    for( std::size_t i = 0; i < starts.size(); ++i ) {
        const auto at = instruction( i );
        if( ( at[0] & 0xFFFFU ) == op::k_op_type_int && at.size() >= 3 && at[2] == 8 &&
            at[1] < bound ) {
            removed[at[1]] = true;
        }
    }
    for( bool grew = true; grew; ) {
        grew = false;
        for( std::size_t i = 0; i < starts.size(); ++i ) {
            const std::uint32_t id = op::built_from( instruction( i ), gone );
            if( id != 0 && id < bound && !removed[id] ) {
                removed[id] = true;
                grew = true;
            }
        }
    }

    // What stays: everything but the removed ids' own instructions, their
    // names and decorations, and the Int8 capability. Nothing that stays may
    // name a removed id.
    std::size_t count = op::k_header_words;
    for( std::size_t i = 0; i < op::k_header_words; ++i ) {
        out.words[i] = in[i];
    }
    for( std::size_t i = 0; i < starts.size(); ++i ) {
        const auto at = instruction( i );
        const std::uint32_t code = at[0] & 0xFFFFU;
        if( code == op::k_op_capability && at.size() >= 2 && at[1] == op::k_capability_int8 ) {
            continue;
        }
        if( code == op::k_op_type_int && at.size() >= 2 && gone( at[1] ) ) {
            continue;
        }
        if( op::built_from( at, gone ) != 0 ) {
            continue;
        }
        if( ( code == op::k_op_name || code == op::k_op_member_name || code == op::k_op_decorate ||
              code == op::k_op_member_decorate ) &&
            at.size() >= 2 && gone( at[1] ) ) {
            continue;
        }
        // An instruction that stays and names a removed id: the 8-bit
        // integer is in use (or an 8-bit variable is not a function's own),
        // so this is not clang's name strings.
        for( std::size_t w = 1; w < at.size(); ++w ) {
            if( op::is_id( at, w ) && gone( at[w] ) ) {
                return SpirvWords<Bytes / 4>{
                    .failed = "an 8-bit integer still in use: not clang 23's name strings"
                };
            }
        }
        for( const std::uint32_t word : at ) {
            out.words[count++] = word;
        }
    }
    out.count = count;
    return out;
}

/// Reached only at compile time, where it is an error: a module
/// clean_spirv would not cut.
void spirv_cannot_be_cleaned( const char *why ) noexcept;

/**
 * @brief clean_spirv, at compile time, stopping the build when it fails.
 * @note A function the compiler cannot run at compile time
 * (spirv_cannot_be_cleaned) is the error; its argument says why.
 */
template<std::size_t Bytes>
[[nodiscard]] consteval SpirvWords<Bytes / 4>
clean_spirv_or_stop( const unsigned char ( &bytes )[Bytes] ) noexcept
{
    SpirvWords<Bytes / 4> cleaned = clean_spirv( bytes );
    if( cleaned.failed != nullptr ) {
        spirv_cannot_be_cleaned( cleaned.failed );
    }
    return cleaned;
}

} // namespace sq::graphics::detail
