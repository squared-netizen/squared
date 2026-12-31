// What sqgpg shows and asks. Everything that came from a key, a message or a
// file's name goes through `shown`: a name with control characters in it can
// rewrite what the terminal says about a signature.

export module sqgpg.terminal;

import sq.openpgp;
import std;

export namespace sqgpg
{

using sq::openpgp::PgpError;
using sq::openpgp::PgpResult;
using sq::openpgp::Secret;

/** @brief `text` as a terminal can be given it: what is not a visible character is written out. */
[[nodiscard]] std::string shown( std::string_view text );
/** @brief Why, for the person: the error's text, and which cipher or errno it was. */
[[nodiscard]] std::string why( const PgpError &error );
/** @brief A line on standard error. */
void say( std::string_view line );
/** @brief A moment as this device's clock shows it. */
[[nodiscard]] std::string day( std::uint32_t when );
[[nodiscard]] std::string day_and_time( std::uint32_t when );

/** @brief A passphrase from the terminal itself, not standard input, unseen as it is typed. */
[[nodiscard]] PgpResult<Secret> ask_passphrase( std::string_view question );
/** @brief Whether the person says yes. NoPassphrase's sibling, no terminal, is a no. */
[[nodiscard]] bool ask_yes( std::string_view question );

} // namespace sqgpg
