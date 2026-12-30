export module sq.gui:widget;

export import :group;
export import :src.rectangle;
export import :src.size;
export import :src.size_hints;
import sq.app;
import std;

export namespace sq::gui
{
class InputEvent;
} // namespace sq::gui

export namespace sq::gui
{

class Painter;
class Skin;
struct PinchEvent;
struct PointerEvent;

namespace detail
{
struct MadeAs;
}

/**
 * @brief Base class for every GUI node. Widgets may own other widgets.
 *
 * Widget inherits the composite ownership model: children owned via
 * Group. Widgets carry layout, painting, and input behavior.
 */
class Widget : public Group
{
    public:
        /** @brief Factory creating one fresh tooltip widget subtree on demand. */
        using TooltipFactory = std::function<std::unique_ptr<Widget>()>;

        /** @brief Identifier published for actor_cast<Widget>(). */
        static constexpr ActorInterfaceId actor_interface_id = 0x57'44'47'54U;

        /**
         * @brief How far a finger moves, in logical units, before it drags:
         * nearer, a lift is a tap (intercept_pointer(), keeps_drag()).
         */
        static constexpr float touch_slop = 8.0F;

        ~Widget() override = default;

        /**
     * @brief Publish the Widget interface to actor_cast().
     * @param id Identifier of the requested interface.
     * @return This widget for the Widget identifier, otherwise the Group
     * answer, so actor_cast<Group>() still resolves.
     */
        [[nodiscard]] void *actor_interface( ActorInterfaceId id ) noexcept override
        {
            return id == actor_interface_id ? this : Group::actor_interface( id );
        }

        /**
     * @brief Publish the Widget interface to actor_cast(), read-only.
     * @param id Identifier of the requested interface.
     * @return This widget for the Widget identifier, otherwise the Group
     * answer.
     */
        [[nodiscard]] const void *actor_interface( ActorInterfaceId id ) const noexcept override
        {
            return id == actor_interface_id ? this : Group::actor_interface( id );
        }

        /**
     * @brief Report the smallest acceptable size.
     * @param painter Active painter used for measurement.
     * @param skin Skin providing style and spacing values.
     * @return Minimum extent in logical units.
     */
        [[nodiscard]] virtual Size minimum_size( Painter &painter, const Skin &skin ) const;

        /**
     * @brief Report the preferred size.
     * @param painter Active painter used for measurement.
     * @param skin Skin providing style, font, and spacing values.
     * @return Preferred extent in logical units.
     */
        [[nodiscard]] virtual Size preferred_size( Painter &painter, const Skin &skin ) const;

        /**
     * @brief Its height when laid out `width` wide. What wraps to its width
     * (a Card's lines, a Flow's widgets, a Table or a column of them) is
     * taller narrower: a container asks this once it knows a child's width,
     * and lays the child out at that, in the same pass.
     * @param width The width it will have, in logical units.
     * @return Its preferred height at that width; by default the preferred
     * height, for a widget whose height does not depend on its width.
     */
        [[nodiscard]] virtual float height_for_width( Painter &painter, const Skin &skin,
                                                      float width ) const;

        /**
     * @brief Report the largest acceptable size.
     * @param painter Active painter used for measurement.
     * @param skin Skin providing style and spacing values.
     * @return Maximum extent in logical units.
     */
        [[nodiscard]] virtual Size maximum_size( Painter &painter, const Skin &skin ) const;

        /**
     * @brief Compute the full size-hint set.
     * @param painter Active painter used for measurement.
     * @param skin Skin providing style and spacing values.
     * @return Minimum, preferred, and maximum sizes.
     */
        [[nodiscard]] SizeHints size_hints( Painter &painter, const Skin &skin ) const;

        /**
     * @brief Invalidate cached layout so it is recomputed next pass.
     */
        void invalidate_layout() noexcept;

        /**
     * @brief Invalidate this widget's layout and every widget's inside it.
     *
     * For what every widget's layout reads but none of them owns: the skin
     * after it is changed, or the layout classes. A size change needs no
     * call: a widget whose size changes is laid out again.
     */
        void invalidate_tree() noexcept;

        /**
     * @brief Recompute layout if currently invalid.
     * @param painter Active painter used for measurement.
     * @param skin Skin providing style and spacing values.
     */
        void validate_layout( Painter &painter, const Skin &skin );

        /**
     * @brief Check whether cached layout is current.
     * @return true while the layout is valid.
     */
        [[nodiscard]] bool layout_valid() const noexcept { return layout_valid_; }

        /**
     * @brief Position and size this widget, then lay out children.
     * @param painter Active painter used for measurement.
     * @param skin Skin providing style and spacing values.
     */
        virtual void layout( Painter &painter, const Skin &skin );

        /**
     * @brief Paint this widget and, typically, its children.
     * @param painter Active painter; valid for the call.
     * @param skin Skin providing style resources.
     * @param stage_x Stage-space origin associated with this widget.
     * @param stage_y Stage-space origin associated with this widget.
     */
        virtual void paint( Painter &painter, const Skin &skin, float stage_x,
                            float stage_y ) const;

        /**
     * @brief Handle a pointer event.
     * @param event Pointer payload in widget-local coordinates.
     * @return true when the event was handled and should stop propagating.
     */
        virtual bool pointer_event( const PointerEvent &event );

        /**
     * @brief See a pointer on its way to a widget inside this one, before
     * that widget sees it, and take it if it is this one's: a scroll pane
     * takes a finger that drags along it from a button, so the drag scrolls
     * and the button never clicks.
     *
     * Offered every pointer event of a pointer that goes to a widget inside
     * this one. Once it has moved more than `touch_slop` from where it went
     * down, a move that a widget inside keeps (that widget, or one between it
     * and this: keeps_drag()) comes as a `PointerAction::cancel` instead:
     * the pointer is not this one's. Allocates nothing; the base takes
     * nothing.
     * @param event Pointer payload, in this widget's local coordinates.
     * @return true to take the pointer: the widget it was going to is sent a
     * `PointerAction::cancel` (it lets go, unclicked), and this pointer's
     * later events, to its up, come to this widget's pointer_event().
     */
        virtual bool intercept_pointer( const PointerEvent &event );

        /**
     * @brief Whether a drag on this widget, or on one inside it, stays its
     * own: no widget around it takes the pointer (intercept_pointer()). True
     * for what a finger drags itself (a joystick, a pad, a text area); a
     * scroll pane keeps the drags along what it scrolls. The base says no.
     * @param dx How far the pointer has gone across since it went down, in
     * logical units (more than `touch_slop` this way or `dy`).
     * @param dy How far it has gone down since.
     */
        [[nodiscard]] virtual bool keeps_drag( float dx, float dy ) const noexcept;

        /**
     * @brief Take a two-finger pinch that starts over this widget, instead of
     * the UI's zoom: a terminal scales its font, a map its view.
     *
     * The Stage offers `begin` to the widget under the fingers' middle, then
     * to its parents, until one returns true; that one gets the pinch's
     * `change`s and its `end`. When none takes it, the whole UI zooms
     * (`Stage::zoom`). Both fingers' pointer events stop while it lasts, and
     * the first finger's press is cancelled (`PointerAction::cancel`).
     * @param event The pinch, its middle in widget-local logical units.
     * @return At `begin`: true to take it (false, the default, to leave it).
     * Ignored after.
     */
        virtual bool pinch( const PinchEvent &event );

        /**
     * @brief Whether a finger down at (`local_x`, `local_y`) keeps a second
     * finger from making a pinch: true, and the second finger comes to the
     * widgets as a press of its own (two joysticks, two pads held at once).
     * The Ui asks the widget under the first finger, then its parents. The
     * base says no: two fingers pinch.
     */
        [[nodiscard]] virtual bool keeps_fingers( float local_x, float local_y ) const;

        /**
     * @brief Handle a key-down event.
     * @param key Portable key name.
     * @param modifiers Modifier state at the time of the event.
     * @return true when the key was handled.
     */
        virtual bool key_down( app::Key key, app::KeyModifiers modifiers = {} );

        /**
     * @brief Handle committed UTF-8 text input.
     * @param text Committed text to insert.
     * @return true when the text was handled.
     */
        virtual bool text_input( std::string_view text );

        /**
     * @brief Handle what a key typed with Ctrl, Alt or Meta held: `c` with
     * Ctrl for Ctrl-C. Text fields leave it (false, the default), as a
     * desktop's do; a terminal makes control characters of it.
     * @param text The character the key types without those modifiers.
     * @param modifiers Which were held: at least one of control, alt, meta.
     * @return true when the key was handled.
     */
        virtual bool key_text( std::string_view text, app::KeyModifiers modifiers );

        /**
     * @brief Handle composition-edit updates.
     * @note Arguments are the current composition text, its start offset, and
     * its length, matching the virtual signature.
     * @return true when the composition was handled.
     */
        virtual bool text_editing( std::string_view, int, int );

        /**
     * @brief Notify the widget of a focus change.
     * @param focused true when the widget gained focus.
     */
        virtual void focus_changed( bool focused );

        /**
     * @brief Report whether this widget can take keyboard focus.
     * @return true when the widget is focusable.
     */
        [[nodiscard]] virtual bool focusable() const noexcept;

        /**
     * @brief Report whether focusing this widget should raise the platform
     * text-input service.
     * @return false by default; text-entry widgets override it.
     * @note The Ui starts, moves, and stops the platform soft keyboard from
     * this answer. A custom text-entry widget opts in by overriding it, which
     * the previous TextField-specific check did not allow.
     */
        [[nodiscard]] virtual bool wants_text_input() const noexcept;

        /**
         * @brief Whether focusing this widget (or tapping it again) brings
         * the soft keyboard up. The same as wants_text_input() by default; a
         * widget that takes text but is touched for other things (a terminal
         * scrolled with a finger) says false and asks for the keyboard
         * itself, through Ui::show_keyboard.
         */
        [[nodiscard]] virtual bool keyboard_on_focus() const noexcept;

        /**
         * @brief Whether a tap on this widget gives it the focus. The same as
         * wants_text_input() by default: as Android's touch mode, a tap
         * focuses what takes text (a field, a terminal) and nothing else; a
         * button, a card, a slider tapped does what it does and leaves the
         * focus where it was (the field still typed into, its keyboard still
         * up). Keys still move the focus to any focusable widget.
         */
        [[nodiscard]] virtual bool focus_on_touch() const noexcept;

        /**
         * @brief What kind of text it takes, for the soft keyboard: normal by
         * default; a number field's is `number` (digits, a point, a sign).
         */
        [[nodiscard]] virtual app::TextInputPurpose text_input_purpose() const noexcept
        {
            return app::TextInputPurpose::normal;
        }

        /**
     * @brief Control the enabled state.
     * @param enabled false disables interaction and dims rendering.
     */
        void set_enabled( bool enabled ) noexcept { enabled_ = enabled; }

        /**
     * @brief Read the enabled state.
     * @return true while the widget is enabled.
     */
        [[nodiscard]] bool enabled() const noexcept { return enabled_; }

        /**
     * @brief Attach a plain-text tooltip composed from standard GUI widgets.
     * @param text UTF-8 tooltip text. An empty string clears the tooltip.
     * @post A fresh Stack/Panel/MarginContainer/Label subtree is created each
     * time the tooltip is shown.
     */
        void set_tooltip( std::string text );

        /**
     * @brief Attach a custom tooltip widget factory.
     * @param factory Copyable callback returning a fresh unparented widget
     * subtree. An empty callback clears the tooltip.
     * @note The Ui temporarily owns each returned subtree while it is shown.
     */
        void set_tooltip_factory( TooltipFactory factory );

        /** @brief Remove the tooltip declaration from this widget. */
        void clear_tooltip() noexcept;

        /** @brief Return true when this widget declares tooltip content. */
        [[nodiscard]] bool has_tooltip() const noexcept
        {
            return static_cast<bool>( tooltip_factory_ );
        }

        /**
     * @brief Ask for the next frame: the screen is drawn only when something
     * changed, and the app sleeps between, so a widget that changes with
     * time (an animation, a timer) asks for each frame it needs, from act().
     *
     * What a widget changes on input or from act() and then draws
     * differently is found by itself (the Ui compares what each widget
     * draws, frame to frame), and one more frame comes after any that drew
     * something: an act() that moves a little each frame needs no call. A
     * widget that is hidden (its own or a parent's set_visible(false): a tab
     * not chosen), or was not on the screen at the last frame, asks for
     * nothing. Allocates nothing.
     */
        void request_frame() noexcept { request_frame_in( 0.0 ); }

        /**
     * @brief Ask for a frame `seconds` from now, or sooner if one is asked
     * for already: a timer (a long press, a caret's blink). The frame's
     * act() asks again if it wants more. As request_frame(), a hidden widget
     * asks for nothing.
     * @param seconds How long from now; 0 or less, the next frame.
     */
        void request_frame_in( double seconds ) noexcept;

        /**
     * @brief Draw this widget again at the next frame even if it draws as it
     * did: for a change the Ui cannot see in what it draws (the pixels of a
     * texture it draws, changed in place). Allocates nothing.
     */
        void repaint() noexcept { repaint_ = true; }

        /**
     * @brief When what it draws changed but it neither moved nor resized:
     * the part of it that changed, in its own coordinates, so only that is
     * drawn again (1.66.0). Nothing (the default): all of it. A widget that
     * draws many parts (a tree's rows) keeps its own record of them.
     *
     * Asked each frame its drawing differs from the last's, moved or not, so
     * its record is of the last frame drawn; answered only for what its
     * paint() draws differently. Allocates nothing, by default.
     */
        [[nodiscard]] virtual std::optional<Rectangle> changed_part() { return std::nullopt; }

    private:
        friend class Ui;
        bool layout_valid_{ false };
        bool enabled_{ true };
        /// Drawn at the last frame (Ui::sign): on the screen, its area `shown_`.
        bool painted_{ false };
        /// repaint() was called: drawn again at the next frame.
        bool repaint_{ false };
        friend struct detail::MadeAs;
        /// Which of the app's custom types made it, from 1 (`Stage::custom`); 0: none.
        std::uint8_t made_as_{ 0 };
        TooltipFactory tooltip_factory_;
        /// What it drew at the last frame, as a hash of its painter calls.
        std::uint64_t signature_{ 0 };
        /// Where on the screen it drew, in whole logical units: left, top,
        /// right, bottom, clipped to its parents.
        std::array<std::int16_t, 4> shown_{};

    protected:
        /** @brief Lay out again: the size changed. */
        void resized() noexcept override;

        /**
     * @brief Bridge actor dispatch into widget input handlers.
     * @param event GUI input event to adapt.
     */
        void input_event( InputEvent &event ) override;

        /**
     * @brief Offer a pointer on its way to a widget inside this one to
     * intercept_pointer(), and claim it when that takes it.
     * @param event GUI input event in its capture phase.
     */
        void input_capture( InputEvent &event ) override;
};

namespace detail
{

/** @brief Which custom type made a widget: the Stage's to write and read. */
struct MadeAs final
{
        static void set( Widget &widget, std::uint8_t type ) noexcept { widget.made_as_ = type; }
        [[nodiscard]] static std::uint8_t of( const Widget &widget ) noexcept
        {
            return widget.made_as_;
        }
};

} // namespace detail

/**
 * @brief Paint `actor` and what is inside it, as the Ui paints its tree:
 * each visible widget clipped to its bounds, then its children over it.
 * `parent_x` and `parent_y` are where `actor`'s parent is. For a widget that
 * paints widgets it keeps outside the tree, through a painter of its own
 * (`LayoutView`, through a `ScaledPainter`).
 */
void paint_tree( const Actor &actor, Painter &painter, const Skin &skin, float parent_x,
                 float parent_y );

} // namespace sq::gui
