// Every public type in sq::nvim: neovim's UI, as `nvim --embed` draws it
// (`ext_linegrid`), kept as sq.term's cells, so a widget paints it as a
// terminal's screen is painted. The protocol is sq.data's (MsgpackRpc);
// this is what its `redraw` notifications draw. No drawing here either.
//
//   NvimGrid   the screen: redraw events applied, rows of cells with their
//              highlights, the cursor and its shape in the current mode
//   NvimClient nvim --embed driven: the process on pipes, msgpack-RPC on
//              them, its redraws applied to an NvimGrid; threads of its own
//              move the bytes, so the UI never waits on nvim
//   key_keys   a key, and typed text (text_keys), as nvim_input reads them
//   help_entry a tag's entry in a Vim help file, for a card (help_file_of:
//              which file holds it, as a tags file says)

export module sq.nvim;

export import :nvim_client;
export import :nvim_grid;
export import :nvim_help;
export import :nvim_keys;
