# sqgpg: keys, signatures and encrypted files

`sqgpg` does what people use `gpg` for, with the keys they already have.
A signature it makes checks in gpg, Sequoia or on GitHub; a file encrypted
there opens here; a key moves either way. It is one program with nothing
running beside it, and `git` takes it as it is.

    pkg install sqgpg

[Your first key](#your-first-key) · [git and GitHub](#git-and-github) ·
[Moving from gpg](#moving-a-key-from-gpg-and-back) · [Files](#files) ·
[Other people's keys](#other-peoples-keys) · [When a key is lost](#when-a-key-is-lost) ·
[What works with what](#what-works-with-what) · [In a program](#in-a-program-sqopenpgp)

## Your first key

```sh
sqgpg new "Jesse <me@example.org>"
```

It asks for a passphrase twice and makes an Ed25519 key to sign with and a
Curve25519 one to be written to. It does not expire unless you say so
(`--expires 2y`). `sqgpg keys` lists what you have.

Two copies are worth making now, somewhere the phone is not:

```sh
sqgpg export-secret-keys -a me@example.org -o my-key.asc   # the key, locked by your passphrase
```

and the revocation file whose name `new` printed: with it you can tell the
world the key is dead even when the key itself is gone.

## git and GitHub

```sh
git config --global gpg.program sqgpg
git config --global user.signingkey me@example.org
git config --global commit.gpgsign true      # every commit; or git commit -S for one
sqgpg export -a me@example.org               # paste this into GitHub: Settings, SSH and GPG keys
```

`git log --show-signature`, `git verify-commit` and `git tag -s` work as they
do with gpg. git's own word for a good signature by a key you have not marked
as trusted is `U`; by one you have, `G`.

The passphrase is asked for at each commit, on the terminal. There is no
agent that remembers it.

## Moving a key from gpg, and back

```sh
gpg --export-secret-keys -a you@example.org | sqgpg import
sqgpg trust you@example.org         # it is yours

sqgpg export-secret-keys -a me@example.org | gpg --import
```

The passphrase stays what it was. `~/.gnupg` is not read or written: the two
programs keep their keys apart, in `~/.local/share/sqgpg` here
(`$SQGPG_HOME` or `--homedir` moves it).

## Files

```sh
sqgpg detach-sign -a release.sq             # release.sq.asc beside it
sqgpg verify release.sq.asc release.sq

sqgpg encrypt -r them@example.org notes.txt      # notes.txt.gpg
sqgpg encrypt -s -r them@example.org notes.txt   # and signed by you
sqgpg decrypt notes.txt.gpg -o notes.txt

sqgpg symmetric backup.sq                   # by a password alone
sqgpg clear-sign note.txt                   # a text that stays readable
```

Without a file it reads standard input and writes standard output. `-a`
writes text to paste, which is also what it does when the output is a
terminal; `--no-armor` keeps it binary. Nothing is written over unless you
say `--yes`.

**What `decrypt` gives you was checked first.** A file appears under its name
only once the whole message has proved unchanged; standard output waits for
that too. If a signature inside is bad, no text comes out at all.

**What `verify` says** begins with GOOD, BAD, NOT GOOD or NOT CHECKED, and the
exit status is 0 for GOOD alone:

| It says | Because |
|---|---|
| `GOOD signature by …` | that key made it, over exactly this file. If you have not marked the key as trusted, it says so: anyone can make a key with any name |
| `BAD signature` | the file or the signature was changed |
| `NOT GOOD` | the key was revoked, or had expired when it signed, or is not one for signing |
| `NOT CHECKED` | the key is not here, or it is a kind this does not do |

A signature kept in a file of its own needs the file it signs named. A
message that carries its own text is never taken for one.

## Other people's keys

```sh
sqgpg import them.asc
sqgpg keys them@example.org      # compare the fingerprint with them, by another way
sqgpg trust them@example.org
```

`trust` is the one mark there is: you have checked that this key is theirs.
Without it, signatures are still checked and files can still be encrypted to
them; you are told each time. A name that fits two keys is an error that
lists both. A key's own name is what the key itself has signed; a name
somebody else added to it is not found, shown or trusted.

`WHO` anywhere is a mail address, part of a name, a fingerprint, or its
sixteen digits.

## When a key is lost

```sh
sqgpg revoke me@example.org --reason stolen --note "left on a train"
sqgpg export -a me@example.org     # send this to whoever has it, and GitHub
```

Without the key, import the revocation file made with it. Once revoked,
nothing the key ever signed is good here, whenever it says it was made: a
thief can write any date.

`sqgpg expire WHO 2y` (or `never`) moves the day it ends, `sqgpg passwd WHO`
changes the passphrase, and `sqgpg help` lists the rest.

## What works with what

Every row is tested in both directions against GnuPG 2.4 with each change to
squared: signed here and checked there, signed there and checked here,
encrypted both ways, the key itself moved.

| Kind of key | Sign | Check | Encrypt to | Decrypt |
|---|---|---|---|---|
| Ed25519 and Curve25519 (gpg's default, and what `new` makes) | yes | yes | yes | yes |
| RSA, 2048 bits and up | yes | yes | yes | yes |
| NIST P-256, P-384, P-521 | yes | yes | yes | yes |
| Brainpool P-256, P-384, P-512; secp256k1 | yes | yes | yes | yes |
| Version 6 keys (RFC 9580), Ed25519 and X25519 | yes | yes | yes | yes |
| DSA, 2048 bits and up | no | yes | | |

Encrypted files: AES at every size, in gpg's older form, its newer one (OCB)
and RFC 9580's; passphrases hashed gpg's way or with Argon2.

Not done, and said by name when met: Ed448 and X448, post-quantum keys,
GnuPG's own version 5 keys, ElGamal, DSA signing, RSA and DSA under 2048 bits,
CAST5, 3DES, Twofish, Camellia and the other old ciphers, bzip2, key servers,
smart cards. A signature made with SHA-1 or MD5 is never good. A message with
no protection against changes, from before 2003, is not opened.

It does not make RSA keys. gpg can, and they work here once imported.

## For scripts

`--batch` asks nothing; `--passphrase-file FILE` or `--passphrase-fd N` give
the passphrase; `--status-fd N` writes gpg's `[GNUPG:]` lines. Exit status: 0
good, 1 not good, 2 asked wrongly. gpg's names for commands and options work,
with their dashes, for everything in `sqgpg help`. An option it does not know
is an error, never passed over.

## In a program: `sq.openpgp`

```cpp
import sq.openpgp;
```

Not in `import squared;`. A terminal or a screen app may use it. Everything
answers with a `PgpResult`, and data goes through a `Source` and a `Sink`, so
a file of any size takes a few buffers.

```cpp
using namespace sq::openpgp;

// Is `file` what this key signed?
PgpResult<bool> signed_by( const Certificate &author, Source &signature, Source &file,
                           std::uint32_t now )
{
    const auto find = [&]( const Signature & ) {
        std::vector<Certificate> known;
        known.push_back( author.copy() );
        return known;
    };
    const auto reports = verify_beside( signature, file, find, now );
    return reports.has_value() ? PgpResult<bool>( all_good( *reports ) )
                               : std::unexpected( reports.error() );
}
```

| To | Call |
|---|---|
| read keys, armored or not | `read_certificates( source, each )` |
| check a signature beside a file | `verify_beside( signatures, file, find, now )`, then `all_good` |
| open a message | `open_message( source, OpenWith, sink )` |
| make one | `seal_message`, `sign_beside`, `sign_text` |
| make a key | `make_certificate( NewKey, passphrase )` |
| keep keys in a folder | `KeyFolder` |

**Ask `all_good`, not one report.** And use nothing `open_message` wrote
before it returned without an error: a changed message is known only at its
end.
