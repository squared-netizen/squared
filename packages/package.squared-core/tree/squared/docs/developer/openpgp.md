# `sq.openpgp`

OpenPGP: RFC 4880, RFC 9580, and what GnuPG 2.4 adds. For use:
[the programmer page](../programmer/openpgp.md). Why it is here, what others
do and what was decided: `docs/plans/openpgp.md` and
`docs/design/research/openpgp.md` in the repository. The mathematics is
[`sq.crypto`](crypto.md)'s.

## The parts

| Partition | What it knows |
|---|---|
| `:stream` | `Source` and `Sink`; memory and files as either |
| `:armor` | data as text, and a text signed as it stands |
| `:src.packet` | packets: a header, a length in one piece or many, the fields in one |
| `:key` | one key: its numbers, its fingerprint, its secret part locked or not |
| `:signature` | one signature: read, checked against a key, made |
| `:certificate` | a primary key with names and subkeys: which of it holds, and when |
| `:src.session`, `:src.s2k` | a message's own key: how it is wrapped, and got from a password |
| `:src.inflate` | reading zlib and deflate (only reading: nothing is compressed on the way out) |
| `:message` | messages opened and made: the layers put together |
| `:folder` | the keys a person has, a file each |
| `tools/sqgpg/` | the program: options, terminal, files, and the commands |

A message is opened by a stack of sources, each asked for bytes by the one
above: file, armor, packet, decryption, inflating, text. The largest thing in
memory is a buffer or a chunk of AEAD (4 MiB at most; the size a message may
ask for is limited), whatever the file's size.

## Rules the code keeps

Most come from other programs' mistakes (the research page has each).

- **Nothing is believed that is not signed.** Of a signature's unsigned part,
  only who made it, which is a hint for finding the key. The name and date a
  message gives its text are read and dropped.
- **A certificate is asked, never read.** `standing( which, now )` checks the
  signatures that say what a key is each time. A name counts through
  `name_holds`; an unproven one is not shown, found or matched.
- **One text in a message.** A second, or bytes after it, is `Ambiguous`. A
  detached signature's file may hold signatures and nothing else, so an
  inline message handed in its place is `WrongKind`.
- **What is hashed is what is written out,** for a text signed as it stands
  too. Its only header is `Hash:`; any other is an error.
- **A decrypted text is not the caller's until the check at its end.** Version
  1 of the protected packet can only be checked whole; `sqgpg` therefore holds
  what it decrypts (`tools/sqgpg/files.cppm`), and a caller must as well.
- **A failed unwrap looks the same whatever failed,** and with RSA goes on
  with a random key, so an error tells nothing about the padding.
- **A secret key is checked against its public part when it is opened**
  (`unlock`): signing with a pair that does not fit gives the key away.
- **What is made is checked before it is given out.**
- **Limits are errors.** Packets, signatures, recipients, nesting, armor
  lines, Argon2's memory: each has one, near where it is read.

## Adding a kind of key

`KeyAlgorithm` and, for a curve, `KeyCurve` (`key.cppm`); its numbers' order
in `read_key` and `SecretNumbers::each` (`src/key.cpp`); signing and checking
in `src/signature.cpp`; wrapping in `src/session.cpp`. Then a row in
`gnupg_test`'s `kinds`, which does everything else both ways.

## Tests

| Test | What |
|---|---|
| `openpgp_test` | RFC 9580's keys and messages (Appendix A); keys over time; every byte of a message changed, every length of it cut; random damage. `openpgp_test ROUNDS SEED` goes on with the last for as long as you like |
| `gnupg_test` | `sqgpg` and a real gpg, both ways, with every kind of key, and git. `gnupg_test KIND` for one. Skipped without a gpg; the workflow sets `SQUARED_GPG=required` |

GnuPG and git are run, never linked or copied. By hand, 2026-12-31, the same
was done with Sequoia (sq 0.33), RNP 0.17 and ProtonMail's go-crypto 1.5.2
(every AEAD mode, Argon2, versions 4 and 6), and the AArch64 build under
qemu.
