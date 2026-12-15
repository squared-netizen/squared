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
| `NvimClient` | `squared/nvim/nvim_client.cppm` | `nvim --embed` driven: the process on pipes, msgpack-RPC on them, its redraws applied to an `NvimGrid`; its own threads move the bytes (1.40.0) |
| `NvimTab`, `UiOptions` | `squared/nvim/nvim_grid.cppm`, `nvim_client.cppm` | The tab pages a UI shows itself (`ext_tabline`): `attach( c, r, { .tabline = true } )`, then `grid.tabs()` (1.42.0) |
| `NvimPopup`, `NvimPopupItem` | `squared/nvim/nvim_grid.cppm` | The completion menu a UI shows itself (`ext_popupmenu`): `grid.popup()`, chosen with `select_popup_item` (1.43.0) |
| `NvimCmdline` | `squared/nvim/nvim_grid.cppm` | The command line a UI shows itself (`ext_cmdline`): `grid.cmdline()` (1.44.0) |
| `NvimMessage` | `squared/nvim/nvim_grid.cppm` | The messages a UI shows itself (`ext_messages`): `grid.messages()`, `showmode()`, `showcmd()`, `ruler()` (1.45.0) |
| `key_keys`, `text_keys` | `squared/nvim/nvim_keys.cppm` | A key event, and typed text, as `nvim_input` reads them: `<C-Left>`, `<lt>` (1.41.0) |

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

## NvimClient

`nvim --embed` driven (1.40.0): sq.term's `PipedProcess`, sq.data's
`MsgpackRpc` on its pipes, and an `NvimGrid` its redraws draw. Two threads
of its own move the bytes (one reads stdout and stderr, one writes stdin);
everything else is the UI thread's, and nothing on it waits on nvim.

```cpp
sq::nvim::NvimClient nvim;
sq::nvim::NvimClient::Options options;
options.directory = workspace;
if( const auto started = nvim.start( options ); !started.has_value() ) {
    say( started.error().what() );   // sq.term's PtyError: already_running, or which step and its errno
}
nvim.attach( columns, rows, { .tabline = true } );  // ext_linegrid, RGB; the tabs ours
// Each frame:
for( sq::data::RpcMessage &m : nvim.poll() ) {
    // responses, other notifications, nvim's own requests (respond to them)
}
if( nvim.grid().take_flush() ) {
    // paint nvim.grid()
}
nvim.input( "ihello<Esc>" );      // keys as nvim reads them
nvim.input_mouse( "left", "press", "", row, column );  // a touch at a cell
nvim.resize( columns, rows );
```

`running()` says whether it still is, `exit_status()` how it ended,
`take_errors()` what it wrote to stderr; `stop()` (and the destructor)
closes its stdin, ends it and joins the threads. Its test drives a real
`nvim --embed --clean` (squared's CI installs neovim; without one on PATH
the session is skipped).

## Keys

A widget's key events, as `nvim_input` reads them (1.41.0):

```cpp
bool key_down( sq::app::Key key, sq::app::KeyModifiers modifiers ) override {
    const std::string keys = sq::nvim::key_keys( key, modifiers );  // <Esc>, <C-Left>
    if( keys.empty() ) { return false; }
    nvim.input( keys );
    return true;
}
bool text_input( std::string_view text ) override {
    nvim.input( sq::nvim::text_keys( text ) );                      // `<` as <lt>
    return true;
}
bool key_text( std::string_view text, sq::app::KeyModifiers modifiers ) override {
    nvim.input( sq::nvim::text_keys( text, modifiers ) );           // <C-w>, <M-x>
    return true;
}
```

`key_keys` names a key with its modifiers (`S-`, `C-`, `M-`, Meta `D-`);
`unknown` gives nothing. `text_keys` keeps text as it is with `<` written
`<lt>`; with Ctrl, Alt or Meta held, one character is that key held, and
Shift is the text's own (`A`, not `<S-a>`). `input_mouse` is
`nvim_input_mouse` at a cell (button, action, modifier, row, column).

## Tabs

Attached with `{ .tabline = true }` (1.42.0), nvim draws no tab line and
sends `tabline_update` instead: `grid.tabs()` lists the tab pages in order
(`NvimTab`: its handle and name), `current_tab()` is the current one's
handle, and `tabs_version()` moves on when either changes. A tap on one is
`nvim_command( "Ntabnext" )` (N from 1), or `nvim_set_current_tabpage` with
its handle.

## Completion

Attached with `{ .popupmenu = true }` (1.43.0), nvim draws no completion
menu: `grid.popup()` is it (`NvimPopup`: `shown`, its `items`, each
`NvimPopupItem`'s word, kind, menu and info; the `selected` one, -1 for
none; and the cell it hangs from, the word's start), and `popup_version()`
moves on when it changes. A tap on an item is
`nvim.select_popup_item( index, true, true )`: put in, the menu closed.
nvim shows a menu only for more than one match, unless `completeopt` has
`menuone`.

## The command line

Attached with `{ .cmdline = true }` (1.44.0), nvim draws no command line:
`grid.cmdline()` is it (`NvimCmdline`: `shown`, the `text` typed so far and
the `cursor` in it, in bytes; `first`, the `:`, `/` or `?` it started with,
or a `prompt` for `input()`; its `indent` and `level`), the innermost one,
and `cmdline_version()` moves on when it changes. What is typed still goes
through `input`: the line only shows it.

## Messages

Attached with `{ .messages = true }` (1.45.0; it asks for the command line
too, as nvim does), nvim keeps no room for messages: `grid.messages()` are
the ones shown now, oldest first, the 20 newest at most (`NvimMessage`:
its `kind`, `emsg` an error, `wmsg` a warning, `return_prompt` a press
Enter, `confirm` a question, ...; its `text`, which may hold line breaks).
nvim clears them itself (`msg_clear`), and replaces the newest when it
says so. `:messages` shows the history in their place (`msg_history_show`),
each entry one of them, the 20 newest. `showmode()`, `showcmd()` and `ruler()` are the other three
lines nvim would draw there, empty when hidden; `messages_version()` moves
on when any of them change. A press-Enter or a question still waits for
its key: a UI shows it, and what is typed answers it.
