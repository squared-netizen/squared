# Research: OpenPGP, and a gpg utility for squared

Research of 2026-12-30, for the plan in
[../../plans/openpgp.md](../../plans/openpgp.md). Jesse, 2026-12-29: "Before
other priorities we need to add a gpg utility to the squared repo. It must
work with other gpg keys."

"gpg" is GnuPG's program. What it reads and writes is a published format,
**OpenPGP**, which other programs share. So "work with other gpg keys" is a
question about that format, and this page keeps the two names apart.

## 1. What squared has today

- **Nothing reads or writes OpenPGP.** No file in the ten repositories names
  it, but for the key of apt.llvm.org that CI installs. sqterm's `pkg` has
  no GnuPG package, and sqterm's git is built without one, so on the phone
  `git commit -S` and `git verify-commit` stop at "cannot run gpg".
- **Signed cartridges** are another thing. sqcart 3.0 signs a `.sq` with a
  bare Ed25519 key (`third_party/sqcart/v3/src/ed25519.cppm`), and the
  plugin plan ([extensions.md](../../plans/extensions.md)) trusts plugins by
  those keys. A cartridge's key has no name, date or expiry; an OpenPGP key
  has all of them, signed. They share one primitive, Ed25519, and nothing
  else.
- **apkpack** signs APKs with an ECDSA P-256 key of its own format (sqterm
  `SIGNING.md`).
- **Cryptography already carried:** Monocypher 4.0.3, inside the vendored
  sqcart: Ed25519, X25519, SHA-512, Argon2. SHA-256 is written twice
  (sqcart, `pkg`). There is no RSA, no NIST curve, no AES.

## 2. The format, and its two dialects

- **RFC 4880** (2007) is what every program reads: version 4 keys and
  signatures, messages encrypted in CFB mode with a SHA-1 check at the end
  (the "MDC").
- **RFC 9580** (July 2024, <https://rfc-editor.org/rfc/rfc9580.html>)
  replaces it: version 6 keys, authenticated encryption (OCB, EAX, GCM) in
  chunks, Argon2 for passwords. Sequoia, OpenPGP.js, GopenPGP and rPGP have
  it.
- **LibrePGP** is GnuPG's own branch of the same drafts, from November 2023:
  version 5 keys and another OCB packet (type 20). GnuPG does not implement
  RFC 9580's new parts, and most others do not implement LibrePGP's
  (<https://lists.gnupg.org/pipermail/gnupg-users/2024-March/066972.html>).

**It matters for ordinary keys.** Measured here, on Ubuntu's GnuPG 2.4.4: a
key made with the defaults is version 4 (Ed25519 to sign, Curve25519 to
encrypt), but it announces OCB (features 07, "pref-aead-algos: 2"), so other
GnuPGs write packet 20 to it. Debian, Arch, Fedora and others patch that
announcement out (same thread). A tool that takes over such a key and cannot
read packet 20 loses messages.

So the safe place to stand is: **write what everybody reads** (version 4
keys, and the CFB message format unless every recipient announces RFC 9580's),
and **read all of it**.

## 3. The tools

### GnuPG (`gpg`)

How it works: a program, plus `gpg-agent` (keeps the passphrase and does all
private-key work), `pinentry` (asks for it), `dirmngr` (network). Public keys
in one `pubring.kbx`, private keys a file each in the agent's own format.
Other programs drive it by its options and read `--status-fd` lines; git does
both.

What people say:

- Sequoia's interviews (2022, a small self-selected group,
  <https://sequoia-pgp.org/blog/2022/03/02/202203-sq-stakeholder-interviews/>):
  "it's complicated to learn and set up", "it's easy to make mistakes when
  using it", "it's difficult to use from other programs", trouble in
  "headless environments", and "it does not encrypt for all valid subkeys of
  the recipient, by default".
- "gpg: signing failed: Inappropriate ioctl for device" is a genre of its
  own: the agent does not know which terminal to ask on. Inside Vim the
  prompt draws over the editor
  (<https://github.com/tpope/vim-fugitive/issues/1836>).
- For it: LWN's readers credit it with being everywhere, and its developer
  answers that it is finished and secure
  (<https://lwn.net/Articles/1003243>).

Its weak places, published at 39C3 in December 2025
(<https://openwall.com/lists/oss-security/2025/12/28/2>, LWN's account:
<https://lwn.net/Articles/1054220/>). They are the most useful reading there
is for anyone writing one of these. Each is a mistake to not make:

| Finding | What squared's must do |
|---|---|
| `--verify a.sig file` accepts an `a.sig` that carries its own text, and ignores `file` | with a data file named, take signature packets only |
| several plaintexts in one message | exactly one literal packet, and nothing after it |
| cleartext signatures: text cut or changed for the hash only; `NotDashEscaped` | the text that was hashed is the text written out; unknown headers refused |
| path separators in the message's own file name | never use that name |
| malleable encryption released before its check, another error shown first | nothing is written until the check has passed; one message for every decryption failure |
| memory corruption in armor parsing; long lines cut | no fixed line buffer; a bad line is an error |
| the good-signature line can be imitated by message content | control characters escaped; verdicts on their own stream |
| SHA-1 taken for key signatures | SHA-1 never vouches for a document |
| trust packets in an imported file add subkeys | only what the key itself signed is kept |

### Sequoia (`sq`, `sqv`)

How it works: a Rust library and a program of subcommands. Keys are
"certificates", each in a file of its own named by fingerprint
(`~/.local/share/pgp.cert.d`). `sq` says "unauthenticated" until a person has
linked a key to a name; it refuses to use such a key where gpg warns and goes
on (<https://lwn.net/Articles/1003243>). `sqv` only verifies, for package
managers.

What people say: the interface "feels more conventional"; the vocabulary
confuses; "the web of trust commands are somewhat unavoidably complex". gpg
has "hundreds of options" where `sq` has subcommands, and `sq` was missed for
lacking a drop-in `gpg` (now the "Chameleon")
(<https://sequoia-pgp.org/blog/2022/05/11/202205-sq-gpg-comparison/>).

### RNP (`rnp`, `rnpkeys`)

Ribose's C++ library, in Thunderbird. gpg-like options. Used here as a second
partner in tests.

### SOP, the stateless interface

A draft (<https://datatracker.ietf.org/doc/draft-dkg-openpgp-stateless-cli/>)
of ten or so verbs with keys as files, so the same test suite can drive every
implementation. A front end on squared's module could speak it later.

### What git asks of a gpg program

`gpg.program` names it. From git's `gpg-interface.c`, and checked here with
real git:

- signing: `PROGRAM --status-fd=2 -bsau KEY`, the commit on stdin, the
  armored signature on stdout, and a line `[GNUPG:] SIG_CREATED ` on the
  status stream; without it git says signing failed;
- checking: `PROGRAM --keyid-format=long --status-fd=1 --verify FILE -`, and
  it reads `GOODSIG`, `BADSIG`, `ERRSIG`, `EXPSIG`, `EXPKEYSIG`, `REVKEYSIG`,
  `VALIDSIG` and `TRUST_*`.

GitHub takes RSA, ElGamal, DSA, ECDH, ECDSA and EdDSA keys, and shows a
commit as verified by the key it has been given
(<https://docs.github.com/en/authentication/managing-commit-signature-verification/adding-a-gpg-key-to-your-github-account>).

## 4. Which keys people have

| Key | Who has one | Here |
|---|---|---|
| Ed25519 + Curve25519, version 4 | GnuPG's default since 2.3 (2021), Sequoia, RNP | everything, and what `sqgpg` makes |
| RSA 2048 to 4096 | GnuPG's default until 2021; most older keys, many distributions' and projects' | everything but making one |
| ECDSA/ECDH on NIST P-256, 384, 521 | security keys, companies | everything but making one |
| Brainpool, secp256k1 | GnuPG users in Germany; few | everything but making one (same code) |
| Ed25519/X25519, version 6 | RFC 9580 programs | everything but making one |
| DSA (with ElGamal) | GnuPG's default until 2009 | checking signatures only |
| Ed448/X448; LibrePGP version 5; post-quantum | few yet | refused by name |

## 5. Is writing the cryptography ourselves safe?

Jesse's rule is "No third party repos. if you need it write" (2026-12-14),
and the usual advice is the opposite: do not write your own. Both can be met
better than it sounds.

- **The secret parts of a key `sqgpg` makes are handled by Monocypher**,
  which squared already carries: Ed25519 signing and X25519. (It is said to
  have been audited in 2020; that was not checked here.) Nothing new is vendored.
- **What is written here** is SHA-1/2/3, AES and its modes, inflate, and the
  arithmetic for RSA and the NIST and Brainpool curves. Checking a signature
  uses no secret at all: there the only risk is a wrong answer, which test
  vectors and other programs find.
- **A secret meets our own code** in two places: AES under a passphrase or a
  message key, and RSA or NIST private keys someone brings from elsewhere.
  The known ways to lose there are timing and faults. So: no branch and no
  table index depends on a secret (AES's S-box is computed, not looked up;
  exponents and scalars go through a fixed ladder with masked table reads;
  curve addition uses the complete formulas of Renes, Costello and Batina
  (2016), which have no special cases), RSA inputs are blinded, and every
  RSA signature is checked before it leaves.
- **What this does not give** is an outside audit. It is said plainly in the
  tool's documents, and the decision log carries the alternative.

It is a command on a person's own phone, not a server that answers strangers
at the speed they ask, which is where most of these attacks live.

## 6. What could not be read

Reddit and Stack Overflow are refused by the network settings, as before.
`rfc-editor.org` opens through the fetch tool only up to its first 120,000
characters, so Appendix A's test vectors were taken from ProtonMail's
go-crypto 1.5.2, whose tests carry them; they were checked by working.
Debian's copy of git's source stopped at a check for browsers; git's side was
confirmed by running git.
