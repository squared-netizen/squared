// Every public type in sq::nvim: neovim's UI, as `nvim --embed` draws it
// (`ext_linegrid`), kept as sq.term's cells, so a widget paints it as a
// terminal's screen is painted. The protocol is sq.data's (MsgpackRpc);
// this is what its `redraw` notifications draw. No drawing here either.
//
//   NvimGrid   the screen: redraw events applied, rows of cells with their
//              highlights, the cursor and its shape in the current mode

export module sq.nvim;

export import :nvim_grid;
