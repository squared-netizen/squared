// sq.crypto's DSA (FIPS 186-4): checking a signature. Old OpenPGP keys have
// it; nothing here makes one.

export module sq.crypto:dsa;

import :bytes;
import std;

export namespace sq::crypto
{

/** @brief A DSA key everyone may have: its numbers as bytes, the highest first. */
struct DsaPublic
{
        Bytes p{};
        Bytes q{};
        Bytes g{};
        Bytes y{};
};

/** @brief Whether (r, s) is this key's signature over `hashed`. */
[[nodiscard]] bool dsa_verify( const DsaPublic &key, Bytes hashed, Bytes r, Bytes s );

} // namespace sq::crypto
