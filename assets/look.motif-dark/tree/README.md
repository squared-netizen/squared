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

The ground (`screen`, `surface`) is `#1d1b1f`, the gray of a dark browser's
toolbar, and what is raised its address bar's `#312f33` (0.2.0; a bluer,
lighter charcoal before). The other shades are worked out from those two:

| Token | Shade | On the ground |
|---|---|---|
| `background`, a field's | `#121113` | darker, its lower edge lit |
| `pressed` | `#151316` | darker |
| `top_shadow`, an edge's lit side | `#6e6a72` | 3.2 to 1: seen without its shade |
| `bottom_shadow` | `#050506` | almost black |
| `text` | `#e8e6ea` | 13.8 to 1 (10.7 on a button) |
| `muted_text` | `#b0acb4` | 7.6 to 1 (5.9 on a button) |

Code is drawn on black (`code.background`), the rest of the look in
gray; a completion's rest after the caret (ghost text) is
`code.ghost`, a grey half as strong as a comment and still readable.

It carries no fonts: text is squared's built-in font, icons look.dark's
symbols.
