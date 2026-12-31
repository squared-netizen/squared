// What the tests of sq.openpgp read.
//
// The version 6 keys and messages are RFC 9580's own, Appendix A, which its
// authors made for this. Two messages at the end were made with ProtonMail's
// go-crypto 1.5.2, for the modes the appendix has no whole message of.
// Every key here is published: none guards anything.

#pragma once

#include <string_view>

namespace test
{

/// A.3: a version 6 certificate, Ed25519 and X25519.
inline constexpr std::string_view v6_public = R"PGP(-----BEGIN PGP PUBLIC KEY BLOCK-----

xioGY4d/4xsAAAAg+U2nu0jWCmHlZ3BqZYfQMxmZu52JGggkLq2EVD34laPCsQYf
GwoAAABCBYJjh3/jAwsJBwUVCg4IDAIWAAKbAwIeCSIhBssYbE8GCaaX5NUt+mxy
KwwfHifBilZwj2Ul7Ce62azJBScJAgcCAAAAAK0oIBA+LX0ifsDm185Ecds2v8lw
gyU2kCcUmKfvBXbAf6rhRYWzuQOwEn7E/aLwIwRaLsdry0+VcallHhSu4RN6HWaE
QsiPlR4zxP/TP7mhfVEe7XWPxtnMUMtf15OyA51YBM4qBmOHf+MZAAAAIIaTJINn
+eUBXbki+PSAld2nhJh/LVmFsS+60WyvXkQ1wpsGGBsKAAAALAWCY4d/4wKbDCIh
BssYbE8GCaaX5NUt+mxyKwwfHifBilZwj2Ul7Ce62azJAAAAAAQBIKbpGG2dWTX8
j+VjFM21J0hqWlEg+bdiojWnKfA5AQpWUWtnNwDEM0g12vYxoWM8Y81W+bHBw805
I8kWVkXU6vFOi+HWvv/ira7ofJu16NnoUkhclkUrk0mXubZvyl4GBg==
-----END PGP PUBLIC KEY BLOCK-----
)PGP";

/// A.4: its secret keys, not locked.
inline constexpr std::string_view v6_secret = R"PGP(-----BEGIN PGP PRIVATE KEY BLOCK-----

xUsGY4d/4xsAAAAg+U2nu0jWCmHlZ3BqZYfQMxmZu52JGggkLq2EVD34laMAGXKB
exK+cH6NX1hs5hNhIB00TrJmosgv3mg1ditlsLfCsQYfGwoAAABCBYJjh3/jAwsJ
BwUVCg4IDAIWAAKbAwIeCSIhBssYbE8GCaaX5NUt+mxyKwwfHifBilZwj2Ul7Ce6
2azJBScJAgcCAAAAAK0oIBA+LX0ifsDm185Ecds2v8lwgyU2kCcUmKfvBXbAf6rh
RYWzuQOwEn7E/aLwIwRaLsdry0+VcallHhSu4RN6HWaEQsiPlR4zxP/TP7mhfVEe
7XWPxtnMUMtf15OyA51YBMdLBmOHf+MZAAAAIIaTJINn+eUBXbki+PSAld2nhJh/
LVmFsS+60WyvXkQ1AE1gCk95TUR3XFeibg/u/tVY6a//1q0NWC1X+yui3O24wpsG
GBsKAAAALAWCY4d/4wKbDCIhBssYbE8GCaaX5NUt+mxyKwwfHifBilZwj2Ul7Ce6
2azJAAAAAAQBIKbpGG2dWTX8j+VjFM21J0hqWlEg+bdiojWnKfA5AQpWUWtnNwDE
M0g12vYxoWM8Y81W+bHBw805I8kWVkXU6vFOi+HWvv/ira7ofJu16NnoUkhclkUr
k0mXubZvyl4GBg==
-----END PGP PRIVATE KEY BLOCK-----
)PGP";

/// A.5: the same, locked with "correct horse battery staple" by Argon2 and OCB.
inline constexpr std::string_view v6_locked = R"PGP(-----BEGIN PGP PRIVATE KEY BLOCK-----

xYIGY4d/4xsAAAAg+U2nu0jWCmHlZ3BqZYfQMxmZu52JGggkLq2EVD34laP9JgkC
FARdb9ccngltHraRe25uHuyuAQQVtKipJ0+r5jL4dacGWSAheCWPpITYiyfyIOPS
3gIDyg8f7strd1OB4+LZsUhcIjOMpVHgmiY/IutJkulneoBYwrEGHxsKAAAAQgWC
Y4d/4wMLCQcFFQoOCAwCFgACmwMCHgkiIQbLGGxPBgmml+TVLfpscisMHx4nwYpW
cI9lJewnutmsyQUnCQIHAgAAAACtKCAQPi19In7A5tfORHHbNr/JcIMlNpAnFJin
7wV2wH+q4UWFs7kDsBJ+xP2i8CMEWi7Ha8tPlXGpZR4UruETeh1mhELIj5UeM8T/
0z+5oX1RHu11j8bZzFDLX9eTsgOdWATHggZjh3/jGQAAACCGkySDZ/nlAV25Ivj0
gJXdp4SYfy1ZhbEvutFsr15ENf0mCQIUBA5hhGgp2oaavg6mFUXcFMwBBBUuE8qf
9Ock+xwusd+GAglBr5LVyr/lup3xxQvHXFSjjA2haXfoN6xUGRdDEHI6+uevKjVR
v5oAxgu7eJpaXNjCmwYYGwoAAAAsBYJjh3/jApsMIiEGyxhsTwYJppfk1S36bHIr
DB8eJ8GKVnCPZSXsJ7rZrMkAAAAABAEgpukYbZ1ZNfyP5WMUzbUnSGpaUSD5t2Ki
Nacp8DkBClZRa2c3AMQzSDXa9jGhYzxjzVb5scHDzTkjyRZWRdTq8U6L4da+/+Kt
ruh8m7Xo2ehSSFyWRSuTSZe5tm/KXgYG
-----END PGP PRIVATE KEY BLOCK-----
)PGP";

/// A.6: a text signed as it stands.
inline constexpr std::string_view v6_clear_signed = R"PGP(-----BEGIN PGP SIGNED MESSAGE-----

What we need from the grocery store:

- - tofu
- - vegetables
- - noodles

-----BEGIN PGP SIGNATURE-----

wpgGARsKAAAAKQWCY5ijYyIhBssYbE8GCaaX5NUt+mxyKwwfHifBilZwj2Ul7Ce6
2azJAAAAAGk2IHZJX1AhiJD39eLuPBgiUU9wUA9VHYblySHkBONKU/usJ9BvuAqo
/FvLFuGWMbKAdA+epq7V4HOtAPlBWmU8QOd6aud+aSunHQaaEJ+iTFjP2OMW0KBr
NK2ay45cX1IVAQ==
-----END PGP SIGNATURE-----
)PGP";

/// A.7: the same text, signed in one piece.
inline constexpr std::string_view v6_signed = R"PGP(-----BEGIN PGP MESSAGE-----

xEYGAQobIHZJX1AhiJD39eLuPBgiUU9wUA9VHYblySHkBONKU/usyxhsTwYJppfk
1S36bHIrDB8eJ8GKVnCPZSXsJ7rZrMkBy0p1AAAAAABXaGF0IHdlIG5lZWQgZnJv
bSB0aGUgZ3JvY2VyeSBzdG9yZToKCi0gdG9mdQotIHZlZ2V0YWJsZXMKLSBub29k
bGVzCsKYBgEbCgAAACkFgmOYo2MiIQbLGGxPBgmml+TVLfpscisMHx4nwYpWcI9l
JewnutmsyQAAAABpNiB2SV9QIYiQ9/Xi7jwYIlFPcFAPVR2G5ckh5ATjSlP7rCfQ
b7gKqPxbyxbhljGygHQPnqau1eBzrQD5QVplPEDnemrnfmkrpx0GmhCfokxYz9jj
FtCgazStmsuOXF9SFQE=
-----END PGP MESSAGE-----
)PGP";

/// A.8: "Hello, world!" for that key: X25519, AEAD-OCB.
inline constexpr std::string_view v6_encrypted = R"PGP(-----BEGIN PGP MESSAGE-----

wV0GIQYSyD8ecG9jCP4VGkF3Q6HwM3kOk+mXhIjR2zeNqZMIhRmHzxjV8bU/gXzO
WgBM85PMiVi93AZfJfhK9QmxfdNnZBjeo1VDeVZheQHgaVf7yopqR6W1FT6NOrfS
aQIHAgZhZBZTW+CwcW1g4FKlbExAf56zaw76/prQoN+bAzxpohup69LA7JW/Vp0l
yZnuSj3hcFj0DfqLTGgr4/u717J+sPWbtQBfgMfG9AOIwwrUBqsFE9zW+f1zdlYo
bhF30A+IitsxxA==
-----END PGP MESSAGE-----
)PGP";

/// A.9: "Hello, world!" for the password "password": EAX.
inline constexpr std::string_view eax_password =
    "c340061e07010b0308a5ae579d1fc5d82bff69224f919993b3506fa3b59a6a73cff8c5efc5f41c57fb54e1c2"
    "26815d7828f5f92c454eb65ebe00ab5986c68e6e7c55d269020701069ff90e3b321964f3a42913c8dcc66193"
    "25015227efb7eaeaa49f04c2e674175d4a3d226ed6afcb9ca9ac122c1470e11c63d4c0ab241c6a938ad48bf9"
    "9a5a99b90bba8325de61047540258ab7959a95ad051dda96eb15431dfef5f5e2255ca78261546e339a";

/// go-crypto: the numbers to 40, "password", Argon2, AES-128, OCB in chunks of 64 bytes.
inline constexpr std::string_view ocb_argon2 =
    "c348062607021404e523d3192ae7262feb4e39f9eddf1d04030410f1dcae60fa5b89980bd8042681b52c5780"
    "fe04a5fcc8cdaf2b3b677b325379be732d23a2c7b96c4c0ff12df57d842fd2c00b02070200292a0af7ad569b"
    "805482639f46f938562e0b9682dcd5a62793c47ce2ca1c1d5ccd6265755377e0051a29083b74c8096f0e1920"
    "f321749d956677c7a61a4dbce0973cbc95acff36bc525b997313845d3cc7f2d57b03ec6774b9d0a814ff0271"
    "2ce722df4f09bf3b01f09963efaa0bda974a7671fab66ddbab90da60a6630aad8f7e70656792f14ff33c9865"
    "f674356b40c265fb9c4eb8a6449b5a106fa582e6c64784b1c9c155c53181d4edee64e7b90a4b75f3bf8fdaec"
    "fb95c6f4539dac661f426b8d58ca5fa5";

/// go-crypto: the same, AES-256, GCM.
inline constexpr std::string_view gcm_argon2 =
    "c3550623090314047f92a7aba7ca79d92da887383acbf67103041063265b1771ccb8ed37c12ec15660a90411"
    "b30572c53274b49cdb86a2b4d3dcd2f359d54f7aeb6e6b3bc684430f170693c307a94dd6bebc8118365e18d2"
    "c00b020903007fad9628b0b2bdf9e2934e1e25a874b7880166f45cc9d8d7272c4c73f7c84fb52a7d88e22bfd"
    "99a46c79306713a2d93ef766f9f3a254d7366b236faeadc4c7cdc8d421ec14b853938169c7ab8a510bf2ab77"
    "cf1ce6efe72ad54f8a6a8861d59b5520e73da4e74d2a3799226d8b7bbd784347bd6b5def6cd1363cbd558f53"
    "b19444e68bc238a1612fecbf6aff9d3c53f2ca61e637b131aeab4f25f274e1d5d3da5fccbb3261300d385559"
    "f6964f77a19bc1d7849e69c1ef6ae274ca7bfa000cb3b92623253897fc";

} // namespace test
