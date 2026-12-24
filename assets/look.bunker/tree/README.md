# look.bunker

Bunker, a look cartridge (kind `look`): its tokens in `look.json`, the values
`gui::bunker_tokens()` has compiled in (a test keeps the two equal). Made for
sqgame from the colours of its first HUD, which Jesse liked ("Very CDDA ...
lots of dark colors, hard blacks, reds, maybe add some hard greens and
blues. A dark clear palate"); the plan is `docs/design/looks/bunker/` at the
repository's root.

| File | What |
|---|---|
| `look.json` | colours, code colours (code on black: `code.background`), measures (flat: `bevel` 0, `radius` 0) |

What makes it Bunker: a hard black ground and hard black edges, panels one
step up from black, light grey text and a dark grey for what is muted (as
CDDA's), a hard red for what is chosen with white text on it, amber for
danger (red is the accent), and code in hard blue, cyan, green, yellow and
red on black.

It carries no fonts: text is squared's built-in font, icons look.dark's
symbols.
