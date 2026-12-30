# Plan: OpenPGP in squared, and sqgpg

Status: **building** (2026-12-30). The choices are Claude's, each logged in
section 7, as Jesse asked for the frame memory work (2026-12-28: "instead of
questions this time answer them yourself and put a log of it in the docs").
Research:
[../design/research/openpgp.md](../design/research/openpgp.md).

## 1. The vision

Jesse, 2026-12-29:

> Before other priorities we need to add a gpg utility to the squared repo.
> It must work with other gpg keys.

Readings, to correct if wrong:

- "work with other gpg keys": both ways. A key GnuPG or another OpenPGP
  program made works in squared's tool, and one made here works in theirs.
- "in the squared repo": squared's own code, a module any squared app can
  import, with a program in front of it. Not GnuPG packaged for the phone.
- What for: he did not say. Everything he uses points at **git** first
  (commits and tags signed on the phone, which GitHub marks as verified;
  other people's checked) and files second (a download checked, a file
  encrypted for someone).

Draft vision:

> A phone with squared on it can do what a desktop does with gpg, from one
> small program with nothing running behind it. It makes a key, signs with
> it, checks what others signed, and encrypts and decrypts, with keys and
> messages every other OpenPGP program understands. git uses it as its gpg.
> It never says a signature is good unless it is, and when it can't do
> something it says what and why.

## 2. What it must do

**Must**

1. Read and use keys from GnuPG, Sequoia and RNP, public and private: RSA,
   Ed25519/Curve25519, NIST, version 4 and 6.
2. Make a key every one of them accepts.
3. Sign (detached, whole message, clear text) and check all three.
4. Encrypt to people and to a password; decrypt both.
5. Be git's `gpg.program`, unchanged git.
6. Know expired, revoked, not-yet-valid and too-weak keys and signatures, and
   refuse what it doesn't know. No unknown is ever a good signature.
7. Keep private keys locked by a passphrase, in files only the person reads.

**Should**

8. The names people know: every command answers to gpg's word for it
   (`--verify`, `-bsau KEY`), so instructions written for gpg work.
9. Files of any size in a few hundred kilobytes of memory.
10. Change a passphrase or an expiry, revoke a key.

**Could, later**

- Remember a passphrase for a while (gpg-agent's job). Today it is asked
  each time.
- `call` and `describe` ([sdk-tools.md](../../packages/package.squared-core/tree/squared/docs/developer/sdk-tools.md)),
  when a first tool wants to ask it something; a signed-commit view in
  sqIDE would be one.
- A SOP front end, to run the OpenPGP interoperability suite.
- Fetching keys (`https://github.com/NAME.gpg`, key servers). curl does it:
  `curl -s https://github.com/NAME.gpg | sqgpg import`.
- ARM's AES and SHA instructions.
- Hardware keys.

**Extension options**: none. A new algorithm is a case in one table of each
module; nobody outside squared has asked to add one.

## 3. Shape

Two modules, neither in the umbrella (`import squared;` does not bring them,
an app that never names them carries nothing), and a program:

| Part | What it is |
|---|---|
| `sq.crypto` (`crypto/`) | hashes, AES and its modes, numbers, RSA, the curves, random bytes, memory that is wiped |
| `sq.openpgp` (`openpgp/`) | armor, packets, keys, signatures, messages, the key folder |
| `sqgpg` (`openpgp/tool/sqgpg.cpp`) | the command |

`sq.data` gains `Inflate`, since zlib's format is everybody's.

Memory: a message is a stack of readers, each asked for the next bytes by the
one above (file, armor, encryption, compression, text), so a file's size
never shows in the memory used. Keys are read one file at a time.

Private bytes live in `sq::crypto::Secret`, which wipes itself.

## 4. The command

```sh
sqgpg new "Jesse <me@example.org>"     # a key; asks for a passphrase twice
sqgpg keys                             # what is in the key folder
sqgpg export me@example.org            # the public key, as text to paste
sqgpg import them.asc                  # someone's key, or your own from gpg
sqgpg trust THEM                       # you have checked it is really theirs
sqgpg detach-sign -a FILE              # FILE.asc
sqgpg verify FILE.asc FILE
sqgpg encrypt -r THEM FILE             # FILE.gpg
sqgpg decrypt FILE.gpg -o FILE
```

Keys live in `~/.local/share/sqgpg/` (`$SQGPG_HOME` moves it): `keys/` and
`secret/`, a standard OpenPGP file each, named by fingerprint. GnuPG's
`~/.gnupg` is never read or written.

## 5. Sprints

Each is done when its tests pass on this machine and in CI.

- [ ] **Sprint 1: the cryptography.** `sq.crypto` and `Inflate`, against the
  published vectors (FIPS 180/202, SP 800-38A, RFC 3394, 7253, 5869, 6979,
  9106, NIST's CAVP) and, value for value, against OpenSSL on random input.
- [ ] **Sprint 2: keys and signatures.** Armor, packets, certificates and
  their rules, signing and checking. RFC 9580 Appendix A's keys and
  signatures. Damaged, expired, revoked and future ones refused.
- [ ] **Sprint 3: messages.** Encrypt and decrypt, every container in the
  research page; Appendix A's messages; nothing written before the check.
- [ ] **Sprint 4: `sqgpg`.** The key folder, the command, git.
- [ ] **Sprint 5: other programs.** A test that drives real GnuPG both ways
  over every key type, and git. In CI, where GnuPG is required; on a machine
  without it the test says it was skipped.
- [ ] **Sprint 6: the phone.** sqterm's package, `pkg install sqgpg`.

Tasks

- [ ] `docs/programmer/openpgp.md`, `docs/developer/openpgp.md`, `crypto.md`.
- [ ] `build/modules.json`, the version.

## 6. What is left out, and what the tool says

| Left out | Why | Said |
|---|---|---|
| making RSA or NIST keys | Ed25519 does the job everywhere since 2014; a prime generator is more code to get wrong | the help |
| DSA and ElGamal private keys | gpg stopped making them in 2009; GnuPG itself calls DSA-1024 weak | by name |
| CAST5, 3DES, IDEA, Blowfish, Twofish, Camellia | nothing made in the last ten years needs them | by name, and to export again from a newer gpg |
| MD5 and RIPEMD-160 signatures; SHA-1 for documents | forgeable, or near it | "made with SHA-1, which can be forged" |
| RSA under 2048 bits | factorable, or near it | "1024-bit RSA is too short to trust" |
| Ed448, LibrePGP version 5 keys, post-quantum | few have them; each is a curve or a scheme of its own | by name |
| bzip2 | gpg writes it only when told to | by name |
| the web of trust | see the log, 9 | the documents |

## 7. Decisions

2026-12-30, Claude, unless said otherwise.

1. **It is called `sqgpg`,** as sqgui and sqedit are. It is not installed as
   `gpg`: a script that finds `gpg` expects all of GnuPG. git is told once,
   `git config --global gpg.program sqgpg`.
2. **Modules in squared-core, not a package of their own.** Checking a
   signature is something several apps may want (pkg, plugins, sqIDE's git
   view), and sqterm's recipes build a tool from the squared that sqterm
   carries, as they do sqconsole.
3. **Monocypher does Ed25519 and X25519.** It is already here, inside sqcart.
   A second copy is not vendored; squared's build compiles sqcart's.
4. **The rest is written here** ("No third party repos. if you need it
   write"), under the conditions of the research page's section 5. If Jesse
   would rather have audited code for RSA and the NIST curves too, the
   alternative is Mbed TLS, which sqterm already packages for curl; it would
   replace `crypto/src/rsa.cpp`, `curve.cpp` and `aes.cpp` behind the same
   interface.
5. **GnuPG, git and OpenSSL are test partners on the build machine only.**
   They are run, not linked or copied. This is Claude's suggestion, not
   Jesse's rule.
6. **Keys made are version 4, Ed25519 with a Curve25519 subkey for
   encryption**, in the older of the two encodings, because GnuPG does not
   read the newer. Version 6 is read.
7. **No expiry unless asked** (`--expires 2y`). gpg's newer default is three
   years. A signing key that lapses on a phone nobody is watching is a
   surprise; a revocation certificate is written beside the key when it is
   made, for the day it is lost.
8. **Messages are written in the form every recipient can read**: RFC 9580's
   only when all of them announce it, else RFC 4880's. Never LibrePGP's own
   packet, which is read. To every valid encryption subkey, not the newest
   alone (the interviews' complaint).
9. **Trust is one mark, no web.** Your own keys are trusted, another's when
   you say so (`sqgpg trust`). Until then a good signature reads "good, but
   you have not marked this key as trusted", and git shows `U`. Other
   people's signatures on keys are dropped on import: they are where keys
   get stuffed until programs choke.
10. **A name that fits two keys is an error** that lists both. gpg takes the
    first.
11. **A revoked key signs nothing good,** whatever the reason and whenever
    the signature says it was made: the date is the signer's word. A key that
    expired since still vouches for what it signed before, as gpg has it.
12. **SHA-1 only inside a key's own bindings,** where forging needs more than
    a collision and old keys have nothing else.
13. **Decrypted text goes to a file that has no name until the check has
    passed,** then where it was asked to go. gpg writes first and warns after.
14. **Nothing is compressed on the way out.** It leaks lengths, saves little
    on what people encrypt, and every reader takes uncompressed.
15. **Private keys rest in the form gpg exports** (AES-256, the passphrase
    hashed 65 million bytes long), so a key file moves to any program as it
    is. Argon2 would be stronger, and GnuPG could not read it.
16. **No agent.** The passphrase is asked for on the terminal each time,
    `/dev/tty` itself, so git and pipes do not get in the way.
