# The first look: reference screenshots

Two screenshots of opensourcedex.com on a phone, the user's reference for
squared's first look pack (the sqIDE rebuild's Sprint 7). They are kept here
until that look pack is done; then they can go. Ignore the non-English text in
them: only the style is the reference.

![A card chosen, its left edge lit](reference-cards.png)
![A list of cards under a heading](reference-list.png)

## What they show

- **Background:** near black, a faint teal grid behind everything.
- **Cards:** a thin teal border; the chosen one a deeper navy fill and a
  brighter cyan left edge.
- **Colours:** cyan for names and links; lime green for the numbers that
  matter (+4.8K, a star); muted teal-green for body text; white for titles.
- **Type:** small upper-case monospace labels (TOTAL STARS, CATEGORY,
  LICENSE) beside monospace values; a sans-serif for titles and body text;
  a numbered list (01, 02) in monospace.
- **Header:** a bracketed wordmark, `[opensourcedex]`, cyan brackets; a row
  of plain-word links; a square search button with a teal border.
- **Foot:** a thin bordered strip for a notice (SPONSORED, in lime, spaced).

## The look pack (to make)

A sqcart `.sq` of kind `look`: tokens (the colours above), a skin for every
widget drawn from them (`gui::Tokens`, `apply_tokens`), a sans-serif and a
monospace `.ttf` with `.fnt` bitmap fonts made from them (more than ASCII),
and, optionally, short sounds (a tap, a toggle, an error). Settings lists the
looks installed.
