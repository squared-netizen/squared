export module sq.nvim:nvim_keys;

import sq.keys;
import std;

export namespace sq::nvim
{

/**
 * @brief A named key as `nvim_input` reads it: `<Esc>`, `<CR>`, `<C-Left>`,
 * `<S-Tab>`, `<M-BS>`, `<F5>`; Shift, Ctrl and Alt as `S-`, `C-`, `M-`,
 * Meta as `D-`. Empty for `unknown`. Space is `<Space>` (a space typed is
 * text: `text_keys`).
 */
[[nodiscard]] std::string key_keys( app::Key key, app::KeyModifiers modifiers );

/**
 * @brief Typed text as `nvim_input` reads it: as it is, but `<` written
 * `<lt>` (nvim would read it as the start of a key's name). With Ctrl,
 * Alt or Meta held, one character typed is that key held: `<C-w>`, `<M-x>`,
 * `<C-lt>`; longer text with them is sent as it is (`<lt>` still escaped).
 * Shift is the text's own (`A`, not `<S-a>`).
 */
[[nodiscard]] std::string text_keys( std::string_view text, app::KeyModifiers modifiers = {} );

} // namespace sq::nvim
