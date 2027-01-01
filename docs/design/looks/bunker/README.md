# Bunker: a dark, clear look (plan)

Written 2026-12-24 for squared's fourth built-in look, `look.bunker`.

## Why

Jesse, 2026-12-23, after playing sqgame's player on his phone: "I meant
the game colors you chose. i like them. Very CDDA. I was thinking we use
those. lots of dark colors, hard blacks, reds, maybe add some hard greens
and blues. A dark clear palate".

The colours he means are the ones sqgame's first HUD was drawn in: panels
near black (`#101216`), hard black edges, light grey text (`#dcdcdc`), and
the status bars' HP red (`#d23c3c`), stamina green (`#50be50`) and focus
blue (`#5a8ce6`). They read as Cataclysm: Dark Days Ahead's, whose curses
UI is plain colours on black.

The name is ours (Jesse can rename it): a bunker is dark, hard-edged and
plain.

## What others do

- **CDDA** (curses and its tiles build): text in the 16 terminal colours on
  black; red for harm and hostility, green for good, yellow for warnings,
  cyan and blue for information, light grey for most text, dark grey for
  what is out of reach. Panels are boxes drawn in grey lines; nothing is
  rounded or shaded.
- **Terminal dark themes** (sqterm's, squared's `look.dark`): a near-black
  ground with softer, lower-contrast colours. Bunker is the opposite: hard
  black and saturated colours, as Jesse asked ("hard blacks", "hard greens
  and blues").
- **Accessibility**: squared's audit wants text at 4.5:1 on every ground it
  is drawn on and muted text at 3:1. Saturated reds fail that as text on
  black easily, so red is used as a fill (chosen, accent), with white text
  on it.

## The tokens

Flat like CDDA (no bevel, square corners), with a two-unit hard black edge
around every control so panels stand apart on the near-black ground.

| Role | Colour | Why |
|---|---|---|
| `background` | `#000000` | hard black, behind everything |
| `screen`, `surface` | `#121417` | the HUD's panels, a step up from black |
| `raised` | `#1e2125` | a control on a panel |
| `pressed` | `#08090a` | a control held: back towards black |
| `accent` | `#32c832` | a hard green: what is chosen, the focus ring |
| `accent_text` | `#000000` | text on the green (9.4:1) |
| `text` | `#e0e0e0` | light grey, CDDA's text (14:1 on the panels) |
| `muted_text` | `#8c9096` | CDDA's dark grey (5.8:1 on the panels) |
| `border` | `#000000` | hard black edges |
| `danger` | `#ff5050` | red, CDDA's colour for harm (5.7:1 on the panels) |
| `shade` | `#000000c0` | behind a modal pane |
| `top_shadow`, `bottom_shadow` | `#5c626a`, `#000000` | unused while flat; kept sane for a bevel |

Code (sq.code's CodeView), on black, CDDA's hard colours:

| Role | Colour |
|---|---|
| `background` | `#000000` |
| `keyword` | `#5a96ff` (hard blue) |
| `type` | `#32c8d2` (cyan) |
| `string` | `#46d246` (hard green) |
| `number` | `#e6c832` (yellow) |
| `comment` | `#8c9096` |
| `preprocessor` | `#e65050` (red) |
| `function` | `#82b4ff` |
| `ghost` | `#6a6e74` (4.1:1, fainter than a comment) |

Measures: `radius` 0, `stroke` 2, `padding` 10, `spacing` 6, `touch` 48,
`bevel` 0.

## Answered

`accent` and `danger` couldn't both be red and stay apart. The first build
made the accent red and danger amber; Jesse, 2026-12-24: "Red for danger".
So danger is red and the accent a hard green (his "maybe add some hard
greens and blues"; the green is ours until he picks green or blue).

## Built

- `gui::bunker_tokens()` and `look.bunker` in the built-in list (Settings
  shows it), with `tokens_test` holding it to the audit's contrast rules.
- The cartridge `assets/look.bunker/` (its `look.json` the same tokens; a
  test keeps them equal).
- sqgame starts in it (`game_look`, once `set_default_look("look.bunker")`), Motif dark
  before.
