# `sq.crypto`

Hashes, AES, RSA, DSA and the elliptic curves: what
[`sq.openpgp`](openpgp.md) is made of. `import sq.crypto;`, not in the
umbrella.

**Reach for `sq.openpgp` first.** These are parts. Using one alone (a cipher
with no check, a signature with no word on whose key it is) is how most
broken cryptography is made.

| File | What | Whose |
|---|---|---|
| `bytes.cppm` | `Bytes`; `Secret`, wiped when it goes; `same`, `random` | written here |
| `hash.cppm` | SHA-1, SHA-2, SHA-3; HMAC | written here |
| `aes.cppm` | AES; CFB, EAX, OCB, GCM; key wrap | written here |
| `rsa.cppm`, `dsa.cppm` | RSA signing and decrypting (PKCS#1 1.5); DSA, checking only | written here |
| `curve.cppm` | ECDSA and ECDH on the NIST and Brainpool curves and secp256k1 | written here |
| `curve25519.cppm`, `derive.cppm` | Ed25519, X25519, Argon2; HKDF here | Monocypher 4.0.3, the copy sqcart carries |

## What each promises about time

Nothing here branches on a secret or looks one up in a table.

- **AES** without the processor's help works on bits of eight blocks at once
  (bitsliced), so there is no table to watch the cache of. With ARMv8's
  instructions (any phone sqterm runs on) the processor does it.
- **The curves** use complete formulas (Renes, Costello and Batina, 2016), one
  for every case, and a table read whole at every step.
- **RSA** exponentiates in Montgomery form with every table entry read each
  time, blinded, by the two primes; a signature is checked before it leaves,
  so a fault in the machine does not give the key away.
- **ECDSA**'s nonce is RFC 6979's: no random number to get wrong.

SHA-256 has ARMv8's instructions too. That is speed alone: a passphrase is
hashed 65 million bytes long before a key opens.

The module is compiled `-O2` in a debug build as well. A debug `sqgpg` is ten
times slower without, and what keeps the timing even is tested as it ships.

## What it was checked against

`hash_test`, `aes_test` and `public_key_test` hold the standards' own
examples (FIPS 180, 197, 202; SP 800-38A; RFC 3394, 5869, 6979, 7253, 7748,
8032, 9106; EAX's and GCM's papers) and keys made with OpenSSL. On
2026-12-30 every function was also compared with OpenSSL's answer on 49,968
random inputs, with no difference.

It has not been read by a cryptographer other than its author. If that is not
enough for some use, Mbed TLS (which sqterm already builds, for curl) fits
behind the same interface: `rsa.cpp`, `curve.cpp` and `aes.cpp` are what it
would replace.
