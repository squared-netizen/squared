# nvim

neovim's UI as `nvim --embed` draws it, kept as sq.term's cells, so a
widget paints it as a terminal's screen is painted (1.38.0). The protocol
is sq.data's (`MsgpackRpc`, [data.md](data.md#msgpack-rpc)); this module is
what its `redraw` notifications draw. No drawing, and no process: an app
moves the bytes and paints the cells.

`import sq.nvim;` is not in the umbrella's import, nor linked with it: an
app with an nvim frontend links `squared.nvim` (its `app.libraries`).

| Type | Header | Purpose |
|---|---|---|
| `NvimGrid` | `squared/nvim/nvim_grid.cppm` | The screen: `redraw` events applied, rows of cells with their highlights, the cursor and its shape by mode |
| `CursorShape` | `squared/nvim/nvim_grid.cppm` | How the cursor is drawn in a mode: a block, a vertical bar, a horizontal one |

## NvimGrid

Attach with `ext_linegrid` (grid 1 only, no `ext_multigrid`) and hand each
`redraw` notification's params to `apply`, on the UI thread:

```cpp
rpc.request( "nvim_ui_attach", { JsonValue( 80 ), JsonValue( 24 ),
                                 JsonValue( Object{ { "ext_linegrid", JsonValue( true ) },
                                                    { "rgb", JsonValue( true ) } } ) } );
// ... each message read:
if( m.kind == RpcMessage::Kind::notification && m.method == "redraw" ) {
    grid.apply( m.params );
}
if( grid.take_flush() ) {
    // the screen is whole: paint it
}
```

It keeps `grid_resize`, `grid_line` (each cell's highlight carried to the
next, `repeat` repeated, a wide character's tail `""`), `grid_clear`,
`grid_cursor_goto`, `grid_scroll`, `hl_attr_define` (the RGB attributes:
colours, bold, italic, underline and its kinds, reverse, strikethrough),
`default_colors_set`, `mode_info_set`, `mode_change` and `flush`. Others
(`option_set`, `busy_start`, ...) are skipped quietly; an event of the
wrong shape is skipped and counted (`skipped`).

A cell whose highlight gives no colour keeps `CellFlags::default_foreground`
(or `default_background`): paint it in `default_foreground()`, which nvim
may change later without writing the cells again. `version(row)` moves on
each time a row changes, as `ScreenView`'s does.
