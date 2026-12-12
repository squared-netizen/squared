# look.motif-light

Motif light, a look cartridge (kind `look`): its tokens in `look.json`, the
values `gui::motif_light_tokens()` has compiled in (a test keeps the two
equal). squared's first look cartridges beside its default are this one and
look.motif-dark.

| File | What |
|---|---|
| `look.json` | colours, code colours, measures (`bevel`: 2) |

What makes it Motif: square corners (`radius` 0), and a bevel two units
wide. A control is raised (its top and left edges `top_shadow`, its bottom
and right `bottom_shadow`), sinks when held, and a field (text, a number,
a check box) is sunken; a box over others (a card, a menu) is raised, not
outlined. A choice is Motif's option menu, a raised button. The rules it
keeps to are in squared's GUI guidelines (`docs/guidelines/gui.md`).

It carries no fonts: text is squared's built-in font, icons look.dark's
symbols.
