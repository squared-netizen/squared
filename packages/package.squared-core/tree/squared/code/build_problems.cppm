export module sq.code:build_problems;

import std;

export namespace sq::code
{

/**
 * @brief A compiler's or linker's problem in a build's output (clang's,
 * lld's, gcc's): where, how bad, what.
 *
 * `severity` counts as LspDiagnostic's does (1 error, 2 warning, 3 note), so
 * a build's problems and a language server's go in one list.
 */
struct BuildProblem
{
        /** The file, as the line gives it (relative to where the build ran, or
         * absolute); empty for a tool's own ("ld.lld: error: ..."). */
        std::string path;
        /** 1-based; 0 when the line gives none. */
        std::uint32_t line = 0;
        /** 1-based; 0 when the line gives none. */
        std::uint32_t column = 0;
        std::uint8_t severity = 1;
        std::string message;
};

/**
 * @brief The problem one line of a build's output reports, or nullopt.
 *
 * Reads `FILE:LINE:COL: KIND: MESSAGE`, `FILE:LINE: KIND: MESSAGE` and a
 * tool's `TOOL: KIND: MESSAGE`, where KIND is error, fatal error, warning or
 * note; colours (ESC [ ... m) are skipped. "In file included from" and the
 * lines that show the code are not problems.
 */
[[nodiscard]] std::optional<BuildProblem> build_problem( std::string_view line );

/** @brief Every problem in a build's output, in order: build_problem on each line. */
[[nodiscard]] std::vector<BuildProblem> build_problems( std::string_view output );

} // namespace sq::code
