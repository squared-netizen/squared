# look.motif-dark

Motif dark, a look cartridge (kind `look`): its tokens in `look.json`, the
values `gui::motif_dark_tokens()` has compiled in (a test keeps the two
equal). squared's first look cartridges beside its default are this one and
look.motif-light.

| File | What |
|---|---|
| `look.json` | colours, code colours (code on black: `code.background`), measures (`bevel`: 2) |

What makes it Motif: square corners (`radius` 0), and a bevel two units
wide. A control is raised (its top and left edges `top_shadow`, its bottom
and right `bottom_shadow`), sinks when held, and a field (text, a number,
a check box) is sunken; a box over others (a card, a menu) is raised, not
outlined. A choice is Motif's option menu, a raised button. The rules it
keeps to are in squared's GUI guidelines (`docs/guidelines/gui.md`).

Code is drawn on black (`code.background`), the rest of the look in
charcoal; a completion's rest after the caret (ghost text) is
`code.ghost`, a grey half as strong as a comment and still readable.

It carries no fonts: text is squared's built-in font, icons look.dark's
symbols.
