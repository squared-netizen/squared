// sqgpg and the real GnuPG, both ways: every kind of key both do, moved from
// one to the other, signed with here and checked there, encrypted there and
// opened here, and git with either. Then what must not pass: a changed file,
// a key that expired or was revoked, a kind of key this does not do.
//
// GnuPG is a partner on the build machine, run and never linked. Where there
// is no gpg the test says it was skipped; SQUARED_GPG=required (squared's
// workflow) makes that a failure.

#include <stdio.h>
#include <stdlib.h>
#include <sys/wait.h>
#include <unistd.h>

#ifndef SQGPG_PATH
#error "SQGPG_PATH: the sqgpg build.lua made"
#endif

import std;

namespace
{

int failures = 0;
int checks = 0;

struct Ran
{
        int status{ 0 };
        std::string out{};
};

/** @brief A command by the shell, with what it wrote to either output. */
Ran run( const std::string &command )
{
    Ran ran;
    FILE *pipe = ::popen( ( "{ " + command + "\n} 2>&1" ).c_str(), "r" );
    if( pipe == nullptr ) {
        ran.status = 127;
        return ran;
    }
    std::array<char, 4096> buffer{};
    for( std::size_t got = 0; ( got = std::fread( buffer.data(), 1, buffer.size(), pipe ) ) > 0; ) {
        ran.out.append( buffer.data(), got );
    }
    const int status = ::pclose( pipe );
    ran.status = WIFEXITED( status ) ? WEXITSTATUS( status ) : 128 + WTERMSIG( status );
    return ran;
}

/** @brief Runs it; it must exit with `status` and say `says`. */
Ran want( int status, const std::string &command, std::string_view says = {} )
{
    ++checks;
    Ran ran = run( command );
    if( ran.status != status || !ran.out.contains( says ) ) {
        ++failures;
        std::printf( "FAILED (%d, wanted %d%s%.*s): %s\n%s\n", ran.status, status,
                     says.empty() ? "" : " and ", static_cast<int>( says.size() ), says.data(),
                     command.c_str(), ran.out.c_str() );
    }
    return ran;
}
Ran good( const std::string &command, std::string_view says = {} )
{
    return want( 0, command, says );
}

struct Kind
{
        std::string name{};
        std::string sign{};
        std::string encrypt{};
        /// A passphrase locks it; empty for none.
        std::string passphrase{};
        /// sqgpg signs with it too, not only checks it.
        bool ours{ true };
};

const std::vector<Kind> kinds{
    { "ed25519", "ed25519", "cv25519", "a long passphrase" },
    { "rsa2048", "rsa2048", "rsa2048", "" },
    { "rsa3072", "rsa3072", "rsa3072", "pass" },
    { "rsa4096", "rsa4096", "rsa4096", "" },
    { "nistp256", "nistp256", "nistp256", "" },
    { "nistp384", "nistp384", "nistp384", "pass" },
    { "nistp521", "nistp521", "nistp521", "" },
    { "brainpoolP256r1", "brainpoolP256r1", "brainpoolP256r1", "" },
    { "brainpoolP384r1", "brainpoolP384r1", "brainpoolP384r1", "" },
    { "brainpoolP512r1", "brainpoolP512r1", "brainpoolP512r1", "pass" },
    { "secp256k1", "secp256k1", "secp256k1", "" },
    { "dsa2048", "dsa2048", "", "", false },
};

/** @brief gpg, asking nothing, its passphrase given. */
std::string gpg( std::string_view passphrase = {} )
{
    return std::format( "gpg --batch --yes --no-tty -q --pinentry-mode loopback --trust-model "
                        "always --passphrase '{}' ",
                        passphrase );
}
/** @brief sqgpg with one of the test's folders: "them" has public keys alone, "us" secret ones. */
std::string sqgpg( std::string_view home, std::string_view passphrase = {} )
{
    return std::format( "printf '%s\\n' '{}' | {} --homedir {} --batch --yes --passphrase-fd 0 ",
                        passphrase, SQGPG_PATH, home );
}

std::string mail( const Kind &kind )
{
    return kind.name + "@example.org";
}

void make_theirs( const Kind &k )
{
    good( gpg( k.passphrase ) + std::format( "--quick-gen-key 'T {} <{}>' {} sign,cert never",
                                             k.name, mail( k ), k.sign ) );
    if( !k.encrypt.empty() ) {
        good( gpg( k.passphrase ) +
              std::format( "--quick-add-key $(gpg --with-colons -k {} | awk -F: '/^fpr/{{print "
                           "$10; exit}}') {} encr never",
                           mail( k ), k.encrypt ) );
    }
}

/** @brief Signed by gpg, checked here. */
void their_signatures( const Kind &k )
{
    good( std::format( "gpg --export {0} >{0}.pub && ", k.name ) + sqgpg( "them" ) +
              std::format( "import {}.pub", k.name ),
          "new: T " + k.name );
    const std::string as = gpg( k.passphrase ) + std::format( "-u {} -o theirs ", mail( k ) );
    good( as + "-b text" );
    good( sqgpg( "them" ) + "verify theirs text", "GOOD signature by T " + k.name );
    want( 1, sqgpg( "them" ) + "verify theirs text2", "BAD signature" );
    good( as + "-a -b big" );
    good( sqgpg( "them" ) + "verify theirs big", "GOOD" );
    good( as + "-b --textmode crlf" );
    good( sqgpg( "them" ) + "verify theirs crlf", "GOOD" );
    good( as + "--clear-sign text" );
    good( sqgpg( "them" ) + "verify theirs", "GOOD" );
    good( sqgpg( "them" ) + "decrypt theirs -o back && cmp back shown", "GOOD" );
    for( const char *how : { "", "-z 0 ", "--compress-algo zlib -a " } ) {
        good( as + how + "-s big" );
        good( sqgpg( "them" ) + "decrypt theirs -o back && cmp back big", "GOOD" );
    }
    want( 1, sqgpg( "them" ) + "verify theirs text", "it is not a signature of another file" );
}

/** @brief The key moved here with its secret part: signed here, checked by gpg. */
void our_signatures( const Kind &k )
{
    good( gpg( k.passphrase ) + std::format( "--export-secret-keys {} >secret", mail( k ) ) );
    good( SQGPG_PATH " --homedir us import secret", "with its secret part" );
    if( !k.ours ) {
        want( 1, sqgpg( "us" ) + std::format( "-u {} -b -o ours text", mail( k ) ), "can't sign" );
        return;
    }
    const std::string as = sqgpg( "us", k.passphrase ) + std::format( "-u {} -o ours ", mail( k ) );
    good( as + "-b text" );
    good( gpg() + "--verify ours text", "Good signature from \"T " + k.name );
    want( 1, gpg() + "--verify ours text2", "BAD" );
    good( as + "-a -b big" );
    good( gpg() + "--verify ours big", "Good" );
    good( as + "--clear-sign text" );
    good( gpg() + "--verify ours", "Good" );
    good( gpg() + "-o back -d ours && cmp back shown", "Good" );
    good( as + "-s big" );
    good( gpg() + "-o back -d ours && cmp back big", "Good" );
    if( !k.passphrase.empty() ) {
        want( 1, sqgpg( "us", "wrong" ) + std::format( "-u {} -o ours -b text", mail( k ) ),
              "wrong passphrase" );
    }
}

void encryption( const Kind &k )
{
    if( k.encrypt.empty() ) {
        return;
    }
    for( const char *file : { "text", "big", "empty" } ) {
        good( sqgpg( "them" ) + std::format( "-e -r {} -o ours {}", mail( k ), file ) );
        good( gpg( k.passphrase ) + std::format( "-o back -d ours && cmp back {}", file ) );
        // GnuPG's own form for keys that say they read it, and the one before.
        for( const char *how : { "", "--rfc4880 ", "--force-ocb ", "-a -z 0 " } ) {
            good( gpg() + how + std::format( "-e -r {} -o theirs {}", mail( k ), file ) );
            good( sqgpg( "us", k.passphrase ) +
                  std::format( "-d theirs -o back && cmp back {}", file ) );
        }
    }
    // Signed and encrypted.
    good( sqgpg( "us", k.passphrase ) +
          std::format( "-s -e -r {0} -u {0} -o ours text", mail( k ) ) );
    good( gpg( k.passphrase ) + "-o back -d ours && cmp back text", "Good signature" );
    good( gpg( k.passphrase ) + std::format( "-se -r {0} -u {0} -o theirs text", mail( k ) ) );
    good( sqgpg( "us", k.passphrase ) + "-d theirs -o back && cmp back text", "GOOD" );
    good( gpg() + std::format( "-e -R {} -o theirs text", mail( k ) ) ); // whose, it does not say
    good( sqgpg( "us", k.passphrase ) + "-d theirs -o back; cmp back text" );
}

void passwords()
{
    good( sqgpg( "them", "secret word" ) + "-c big -o ours" );
    good( gpg( "secret word" ) + "-o back -d ours && cmp back big" );
    want( 2, gpg( "wrong" ) + "-o back -d ours" );
    for( const char *how :
         { "", "--cipher-algo AES", "--cipher-algo AES192 -z 0", "--s2k-mode 1", "--s2k-mode 0",
           "--s2k-digest-algo SHA512", "--rfc4880 --s2k-digest-algo SHA1 --cipher-algo AES256",
           "--force-ocb", "--force-ocb --chunk-size 6" } ) {
        good( gpg( "secret word" ) + "--s2k-count 65536 " + how + " -c -o theirs big" );
        good( sqgpg( "them", "secret word" ) + "-d theirs -o back && cmp back big" );
    }
    want( 1, "rm -f back; " + sqgpg( "them", "wrong" ) + "-d theirs -o back" );
    good( "test ! -e back" );
    good( gpg( "secret word" ) + "--cipher-algo TWOFISH -c -o theirs text" );
    want( 1, sqgpg( "them", "secret word" ) + "-d theirs", "Twofish" );
    // One byte changed, anywhere: nothing comes out.
    for( const char *how : { "--rfc4880 --cipher-algo AES256", "--force-ocb" } ) {
        good( gpg( "secret word" ) + "--s2k-count 65536 " + how + " -c -z 0 -o theirs big" );
        good( "cp theirs changed && printf X | dd of=changed bs=1 seek=300000 conv=notrunc" );
        want( 1, "rm -f back; " + sqgpg( "them", "secret word" ) + "-d changed -o back" );
        want( 1, sqgpg( "them", "secret word" ) + "-d changed | wc -c && false", "\n0" );
        good( "head -c 500000 theirs >changed" );
        want( 1, sqgpg( "them", "secret word" ) + "-d changed -o back" );
        good( "test ! -e back" );
    }
}

/** @brief A key made here, moved to gpg whole. */
void our_key()
{
    good( sqgpg( "mine", "first" ) + "new 'Ours \xc3\xa9 <ours@example.org>' --expires 2y",
          "ed25519, signs" );
    good( sqgpg( "mine", "first" ) + "-a export ours@example.org -o ours.asc" );
    good( gpg() + "--import ours.asc && gpg -k ours@example.org", "Ours \xc3\xa9" );
    good( sqgpg( "mine", "first" ) + "-b text -o ours" );
    good( gpg() + "--verify ours text", "Good" );
    good( gpg() + "-e -r ours@example.org -o theirs text" );
    good( sqgpg( "mine", "first" ) + "-d theirs -o back && cmp back text" );
    good( sqgpg( "them" ) + "import ours.asc" );
    good( sqgpg( "mine", "first" ) + "-a export-secret-keys ours@example.org -o secret.asc" );
    good( gpg( "first" ) + "--import secret.asc" );
    good( gpg( "first" ) + "-u ours@example.org -b -o theirs text" );
    good( sqgpg( "them" ) + "verify theirs text", "GOOD" );
    good( sqgpg( "them" ) + "-e -r ours@example.org -o ours text" );
    good( gpg( "first" ) + "-d -o back ours && cmp back text" );
    // Another passphrase, and other dates.
    good( "printf 'first' >p1; printf 'second' >p2" );
    good( sqgpg( "mine", "first" ) + "expire ours never", "does not expire" );
    good( sqgpg( "mine" ) + "-a export ours -o ours.asc; " + gpg() + "--import ours.asc; " +
          "test -z \"$(gpg --with-colons -k ours@example.org | awk -F: '/^pub/{print $7}')\"" );
    // Revoked with the file made when the key was.
    good( gpg() + "--import mine/revoke-*.asc; gpg -k ours@example.org", "revoked" );
    good( sqgpg( "them" ) + "import mine/revoke-*.asc", "revoked" );
    want( 1, sqgpg( "them" ) + "verify theirs text", "was revoked" );
    want( 1, sqgpg( "them" ) + "-e -r ours@example.org -o ours text", "REVOKED" );
}

void not_good_keys()
{
    // Made and used in 2020, for a month.
    const std::string then = gpg() + "--faked-system-time 20200110T000000! ";
    good( then + "--quick-gen-key 'Old <old@example.org>' ed25519 sign,cert 20200210T000000" );
    good( then + "-u old@example.org -b -o theirs text" );
    good( "gpg --export old@example.org >old.pub; " + sqgpg( "them" ) + "import old.pub",
          "EXPIRED 2020-02-10" );
    good( sqgpg( "them" ) + "verify theirs text", "the key expired" );
    good( sqgpg( "them" ) + "--status-fd 1 verify theirs text", "EXPKEYSIG" );
    good( gpg() + "--faked-system-time 20200301T000000! --ignore-time-conflict -u "
                  "old@example.org -b -o theirs text || true" );

    // Revoked by gpg.
    good( gpg() + "--quick-gen-key 'Gone <gone@example.org>' ed25519 sign,cert never" );
    good( gpg() + "-u gone@example.org -b -o theirs text" );
    good( "gpg --export gone@example.org >gone.pub; " + sqgpg( "them" ) + "import gone.pub" );
    good( sqgpg( "them" ) + "verify theirs text", "GOOD" );
    good( "f=$(gpg --with-colons -k gone@example.org | awk -F: '/^fpr/{print $10; exit}'); sed "
          "s/^:// $GNUPGHOME/openpgp-revocs.d/$f.rev >gone.rev" );
    good( sqgpg( "them" ) + "import gone.rev", "revoked" );
    want( 1, sqgpg( "them" ) + "--status-fd 1 verify theirs text", "REVKEYSIG" );

    // Made with SHA-1, and by a kind of key not done here.
    good( gpg() + "--digest-algo SHA1 --allow-weak-digest-algos -u git@example.org "
                  "--passphrase 'a long passphrase' -b -o theirs text || true" );
    if( run( "gpg --list-packets theirs" ).out.contains( "digest algo 2," ) ) {
        want( 1, sqgpg( "us" ) + "verify theirs text", "SHA-1" );
    }
    if( run( gpg() + "--quick-gen-key 'New <new@example.org>' ed448 sign,cert never" ).status ==
        0 ) {
        want( 1, "gpg --export new@example.org | " SQGPG_PATH " --homedir them --batch import",
              "left out" );
        good( gpg() + "-u new@example.org -b -o theirs text" );
        want( 1, sqgpg( "them" ) + "verify theirs text", "a version this does not know" );
    }
}

/** @brief git asks for a signature and checks one, either program on either end. */
void git()
{
    if( run( "git --version" ).status != 0 ) {
        std::printf( "gnupg: no git here, that part is left out\n" );
        return;
    }
    const std::string with =
        "git -c init.defaultBranch=main -c user.name=Git -c user.email=git@example.org "
        "-c commit.gpgSign=false ";
    const std::string ours = "-c gpg.program=$PWD/../sqgpg.sh ";
    good( "printf '#!/bin/sh\\nexec %s --homedir \"%s\" --passphrase-file \"%s\" \"$@\"\\n' "
          "'" SQGPG_PATH "' \"$PWD/us\" \"$PWD/p\" >sqgpg.sh; chmod +x sqgpg.sh; printf 'a long "
          "passphrase\\n' >p; printf '#!/bin/sh\\nexec gpg --batch --pinentry-mode loopback "
          "--passphrase-file \"%s\" \"$@\"\\n' \"$PWD/p\" >gpg.sh; chmod +x gpg.sh" );
    good( gpg( "a long passphrase" ) + "--quick-gen-key 'Git <git@example.org>' ed25519 sign,cert "
                                       "never" );
    good( gpg( "a long passphrase" ) + "--export-secret-keys git@example.org | " SQGPG_PATH
                                       " --homedir us import" );
    good( with + "init -q repo" );
    good( "cd repo && " + with + ours + "commit -q --allow-empty -S -m 'signed by sqgpg'" );
    good( "cd repo && " + with + "verify-commit HEAD", "Good signature" );
    good( "cd repo && " + with + ours + "verify-commit HEAD", "GOOD signature" );
    good( "cd repo && " + with + ours + "log -1 --format='%G? %GF %GS'", "U " );
    good( SQGPG_PATH " --homedir us --yes trust git@example.org", "trusted" );
    good( "cd repo && " + with + ours + "log -1 --format='%G? %GF %GS'", " Git <git@example.org>" );
    good( "cd repo && " + with + ours + "log -1 --format='%G?'", "G" );
    good( "cd repo && " + with + ours + "tag -s v1 -m 'a tag'" );
    good( "cd repo && " + with + "verify-tag v1", "Good signature" );
    good( "cd repo && " + with + ours + "verify-tag v1", "GOOD signature" );
    good( "cd repo && " + with +
          "-c gpg.program=$PWD/../gpg.sh commit -q --allow-empty -S -m 'by "
          "gpg'" );
    good( "cd repo && " + with + ours + "verify-commit HEAD", "GOOD signature" );
    // A commit changed after it was signed.
    want( 1,
          "cd repo && c=$(git cat-file commit HEAD | sed 's/by gpg/by me/' | git hash-object "
          "-t commit -w --stdin) && " +
              with + ours + "verify-commit $c",
          "BAD signature" );
    want( 128,
          "cd repo && " + with + ours +
              "-c user.signingkey=nobody commit -q --allow-empty -S "
              "-m x",
          "no secret key here is \"nobody\"" );
}

} // namespace

int main( int argc, char **argv )
{
    // gnupg_test [KIND]...: those kinds of key alone, to look into one.
    const std::vector<std::string_view> only( argv + 1, argv + argc );
    ::setvbuf( stdout, nullptr, _IOLBF, 0 );
    if( run( "gpg --version" ).status != 0 ) {
        const char *const must = std::getenv( "SQUARED_GPG" );
        const bool required = must != nullptr && std::string_view( must ) == "required";
        std::printf( "gnupg: %s, there is no gpg here\n", required ? "FAILED" : "skipped" );
        return required ? 1 : 0;
    }
    std::string folder = "/tmp/sqgpg-test.XXXXXX"; // short: gpg's socket is in it
    if( ::mkdtemp( folder.data() ) == nullptr || ::chdir( folder.c_str() ) != 0 ) {
        std::perror( "gnupg: a folder to work in" );
        return 1;
    }
    ::setenv( "GNUPGHOME", ( folder + "/g" ).c_str(), 1 );
    ::setenv( "LC_ALL", "C.UTF-8", 1 );
    ::setenv( "TZ", "UTC", 1 );
    ::setenv( "GIT_CONFIG_GLOBAL", "/dev/null", 1 );
    ::setenv( "GIT_CONFIG_SYSTEM", "/dev/null", 1 );
    // What a passphrase costs to try is gpg's to test: here it is little.
    good( "mkdir -m 700 g && echo 's2k-count 65536' >g/gpg-agent.conf" );
    good( "printf 'one line \\t \\n- two\\n-----BEGIN three\\n\\nfour, and no more' >text; printf "
          "'something else' >text2; printf 'a\\r\\nb\\nc\\r\\n' >crlf; : >empty; head -c 1500000 "
          "/dev/urandom >big; seq 60000 >>big" );
    // What a readable signature is over: no spaces at a line's end, and it ends in one.
    good( "{ sed 's/[ \t]*$//' text; echo; } >shown" );

    for( const Kind &k : kinds ) {
        if( !only.empty() && !std::ranges::contains( only, k.name ) ) {
            continue;
        }
#if __has_feature( address_sanitizer )
        // Four times slower: one of each family, as the code is the same.
        if( only.empty() && ( k.name == "rsa3072" || k.name == "rsa4096" || k.name == "nistp384" ||
                              k.name.starts_with( "brainpoolP3" ) || k.name == "secp256k1" ) ) {
            continue;
        }
#endif
        make_theirs( k );
        const int before = failures;
        their_signatures( k );
        our_signatures( k );
        encryption( k );
        std::printf( "gnupg: %-16s %s\n", k.name.c_str(),
                     failures == before ? "both ways" : "FAILED" );
    }
    if( only.empty() || only.front() == "rest" ) {
        passwords();
        our_key();
        git();
        not_good_keys();
    }

    run( "gpgconf --kill all" );
    if( failures == 0 ) {
        std::error_code ignored;
        std::filesystem::current_path( "/", ignored );
        std::filesystem::remove_all( folder, ignored );
        std::printf( "gnupg: %d checks passed\n", checks );
        return 0;
    }
    std::printf( "gnupg: %d of %d checks FAILED; their files are in %s\n", failures, checks,
                 folder.c_str() );
    return 1;
}
