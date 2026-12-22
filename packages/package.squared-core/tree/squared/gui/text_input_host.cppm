export module sq.gui:text_input_host;

export import :widget;
import sq.app;

export namespace sq::gui
{

class Actor;

/**
 * @brief The Ui's text input, as a widget reaches it: for a widget whose
 * wish for text changes while it has the focus (a NumberField takes text
 * once tapped, not when a drag starts on it), so the soft keyboard comes up
 * or goes then. Found with `text_input_host_of`, as popups are.
 */
class TextInputHost
{
    public:
        TextInputHost() = default;
        TextInputHost( const TextInputHost & ) = delete;
        TextInputHost &operator=( const TextInputHost & ) = delete;
        TextInputHost( TextInputHost && ) = delete;
        TextInputHost &operator=( TextInputHost && ) = delete;

        /**
         * @brief `widget.wants_text_input()` changed: when it has the focus,
         * text input starts (the keyboard up, `text_input_purpose()`'s kind)
         * or stops. Nothing for a widget without the focus.
         */
        virtual void text_input_changed( Widget &widget ) = 0;

        /**
         * @brief The soft keyboard up or away for the focused widget that
         * takes text, text input staying on: for a widget whose
         * keyboard_on_focus() is false, which brings it up itself (a tap, not
         * a scroll).
         */
        virtual void show_keyboard( bool shown ) = 0;

    protected:
        ~TextInputHost() = default;
};

/** @brief The text input of the Ui `actor` is in, or null while it is in none. */
[[nodiscard]] TextInputHost *text_input_host_of( Actor &actor ) noexcept;

/**
 * @brief The platform's clipboard, as the Ui `actor` is in was given it
 * (`Ui::set_clipboard_service`, the Stage's), or null: what a text field's
 * Copy, Cut and Paste use.
 */
[[nodiscard]] app::ClipboardService *clipboard_of( Actor &actor ) noexcept;

} // namespace sq::gui
