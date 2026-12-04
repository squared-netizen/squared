# sqedit.peg

sqedit's matching engine (`import sqedit.peg;`): parsing expression grammars
as LPeg's `re` module writes them, compiled once and run by a small
backtracking machine. This workspace parses text with it, never with
`<regex>` (every build refuses `std::regex`).

`peg.cppm` is sqedit's `src/peg.cppm`, unchanged, at commit
86bb7e9 (v0.2.0 and later) (MIT, `LICENSE`). To take a newer one, copy that file from
<https://github.com/squared-netizen/sqedit> over this one.

The syntax is at the top of `peg.cppm`; in short:

```text
"text" 'text'   that text          p q       p, then q
[a-z_] [^"]     one character      p / q     p, else q (the first wins)
p* p+ p?        repetition         &p !p     must / must not follow
{p}             a capture          {:name: p :}   a named capture
name <- p       a rule             %d %w %s  digit, word, space
```
