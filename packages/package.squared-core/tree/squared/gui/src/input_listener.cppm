export module sq.gui:src.input_listener;

import sq.function;
import std;

export namespace sq::gui
{

class InputEvent;

/** @brief Callback invoked for each phase during input dispatch. */
using InputListener = sq::Callback<void( InputEvent & )>;

} // namespace sq::gui
