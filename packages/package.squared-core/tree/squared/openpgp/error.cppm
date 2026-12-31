// sq.openpgp's errors: why something could not be read, made or used.

export module sq.openpgp:error;

export import sq.errors;
import std;

export namespace sq::openpgp
{

/** @brief Why a call here failed; `None` when it did not. */
enum class PgpErrorCode : std::uint8_t {
    None,
    /// A file would not open, read or write: `system` holds errno.
    File,
    /// There is no OpenPGP data in it.
    NotOpenPgp,
    /// It is OpenPGP, but damaged: `at` is roughly where.
    Damaged,
    /// It ends in the middle.
    Truncated,
    /// More than this takes: a guard against data made to fill memory.
    TooLarge,
    /// It is a kind of thing the call was not asked for (a key where a message should be).
    WrongKind,
    /// Several texts in one message, or text after it: what was signed would be unclear.
    Ambiguous,
    /// A version this does not know: `system` holds it.
    UnknownVersion,
    /// A public-key algorithm this does not do: `system` holds its number.
    UnknownAlgorithm,
    /// A curve this does not do.
    UnknownCurve,
    /// A cipher this does not do: `system` holds its number.
    UnknownCipher,
    /// A hash this does not do, or no longer trusts: `system` holds its number.
    UnknownHash,
    /// A compression this does not do: `system` holds its number.
    UnknownCompression,
    /// A signature says something its maker insists on being understood, and it isn't.
    Unclear,
    /// The message has no check against changes (from before 2003).
    Unprotected,
    /// The message was changed, or the key or passphrase is not its own.
    Altered,
    /// No key here opens it.
    NoSecretKey,
    /// The key has no secret part here, only its public one (or it is on a card).
    PublicOnly,
    /// The passphrase does not open the key, or the message.
    WrongPassphrase,
    /// A passphrase is needed and there was no way to ask.
    NoPassphrase,
    /// The key may not be used for this, or not now.
    NotUsable,
    /// The cryptography refused: the key's numbers, or no random bytes.
    Crypto,
    /// Not enough memory for the message's password hash.
    OutOfMemory,
};

/** @brief Fixed text for `code`. */
[[nodiscard]] constexpr const char *describe( PgpErrorCode code ) noexcept
{
    switch( code ) {
        case PgpErrorCode::None:
            return "no error";
        case PgpErrorCode::File:
            return "the file could not be read or written";
        case PgpErrorCode::NotOpenPgp:
            return "no OpenPGP data in it";
        case PgpErrorCode::Damaged:
            return "it is damaged";
        case PgpErrorCode::Truncated:
            return "it ends too early";
        case PgpErrorCode::TooLarge:
            return "it is larger than anything of its kind should be";
        case PgpErrorCode::WrongKind:
            return "it is not what was asked for";
        case PgpErrorCode::Ambiguous:
            return "it holds more than one text, so what was signed is unclear";
        case PgpErrorCode::UnknownVersion:
            return "a version this does not know";
        case PgpErrorCode::UnknownAlgorithm:
            return "a kind of key this does not do";
        case PgpErrorCode::UnknownCurve:
            return "an elliptic curve this does not do";
        case PgpErrorCode::UnknownCipher:
            return "a cipher this does not do";
        case PgpErrorCode::UnknownHash:
            return "a hash this does not do, or no longer trusts";
        case PgpErrorCode::UnknownCompression:
            return "a compression this does not do";
        case PgpErrorCode::Unclear:
            return "it carries a condition this does not understand";
        case PgpErrorCode::Unprotected:
            return "the message has no protection against being changed, so it is not opened";
        case PgpErrorCode::Altered:
            return "the message was changed or damaged on its way";
        case PgpErrorCode::NoSecretKey:
            return "it is encrypted to keys that are not here";
        case PgpErrorCode::PublicOnly:
            return "the secret part of this key is not here";
        case PgpErrorCode::WrongPassphrase:
            return "wrong passphrase";
        case PgpErrorCode::NoPassphrase:
            return "a passphrase is needed, and there is no terminal to ask on";
        case PgpErrorCode::NotUsable:
            return "the key can't be used for this";
        case PgpErrorCode::Crypto:
            return "the key's numbers do not work";
        case PgpErrorCode::OutOfMemory:
            return "opening it takes more memory than this device has free";
    }
    return "unknown error";
}

/** @brief What went wrong: sq.errors' shape. */
using PgpError = errors::Error<PgpErrorCode>;

/** @brief A `T`, or the PgpError that says why not. */
template<class T>
using PgpResult = errors::Result<T, PgpErrorCode>;

/** @brief The failure `code`, ready to return. */
[[nodiscard]] inline std::unexpected<PgpError> failed( PgpErrorCode code, std::int64_t system = 0,
                                                       std::uint64_t at = 0 ) noexcept
{
    return std::unexpected( PgpError{ code, static_cast<std::int32_t>( system ),
                                      static_cast<std::uint32_t>( at ) } );
}

} // namespace sq::openpgp
