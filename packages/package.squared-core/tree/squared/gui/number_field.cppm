export module sq.gui:number_field;

export import :src.size;
export import :widget;
import sq.app;
import std;

export namespace sq::gui
{

class Painter;
class Skin;
struct PointerEvent;

/**
 * @brief A number you can step, drag and type: `[−] 12.5 [+]`. Dear ImGui's
 * `DragFloat` and `InputFloat` steps, for a finger.
 *
 * - **− and +** step it by `step` (1 when none is set).
 * - **A drag** along the value changes it: `drag_step` a `drag_slop` of
 *   movement (a step each 12 units by default); with a second finger down on
 *   the field, a tenth as much.
 * - **A tap** on the value types it: the soft keyboard's number kind comes
 *   up; Enter, or leaving the field, takes what was typed; Escape, or what
 *   is not a number, keeps the value it had.
 * - **Keys**: Left and Right step it (Up and Down move the focus, as for any
 *   widget).
 *
 * A value is always within the range (clamped), and on a step from the
 * minimum when there is a step (snapped).
 */
class NumberField final : public Widget
{
    public:
        static constexpr ActorInterfaceId actor_interface_id = 0x4E'55'4D'42U;

        /** @brief What `set_on_change` takes: `context`, the field, its new value. */
        using ChangeCallback = void ( * )( void *context, NumberField &field, double value );

        /** @brief How far a finger moves (logical units) for one drag step, at most. */
        static constexpr float drag_slop = 12.0F;

        /** @brief A number between `minimum` and `maximum`, `value` to start. */
        explicit NumberField( double minimum = 0.0, double maximum = 100.0, double value = 0.0 );
        ~NumberField() override = default;
        NumberField( const NumberField & ) = delete;
        NumberField &operator=( const NumberField & ) = delete;
        NumberField( NumberField && ) = delete;
        NumberField &operator=( NumberField && ) = delete;

        [[nodiscard]] void *actor_interface( ActorInterfaceId id ) noexcept override
        {
            return id == actor_interface_id ? this : Widget::actor_interface( id );
        }

        [[nodiscard]] const void *actor_interface( ActorInterfaceId id ) const noexcept override
        {
            return id == actor_interface_id ? this : Widget::actor_interface( id );
        }

        /** @brief The range (given either way round); the value is kept in it. */
        void set_range( double minimum, double maximum );

        [[nodiscard]] double minimum() const noexcept { return minimum_; }
        [[nodiscard]] double maximum() const noexcept { return maximum_; }

        /**
         * @brief What − and + add and take away, and what a value snaps to
         * (from the minimum); 0: no snapping, and − and + step by 1.
         */
        void set_step( double step );

        [[nodiscard]] double step() const noexcept { return step_; }

        /**
         * @brief How much one drag step changes it; 0 (the default): the
         * step, or a two-hundredth of the range when there is none.
         */
        void set_drag_step( double amount ) noexcept;

        /**
         * @brief The digits shown after the point; below 0 (the default):
         * as many as the step has (a step of 0.25: 2), else 2.
         */
        void set_decimals( int decimals ) noexcept;

        /**
         * @brief Set the value: clamped, snapped; the change callback is told
         * when it changes.
         */
        void set_value( double value );

        [[nodiscard]] double value() const noexcept { return value_; }

        /** @brief The value as shown: its decimals, or what is being typed. */
        [[nodiscard]] std::string text() const;

        /** @brief Tell `callback` with `context` each new value; null tells nothing. */
        void set_on_change( ChangeCallback callback, void *context ) noexcept;

        /** @brief The skin's number field style it is drawn with. */
        void set_style( std::string style );

        /** @brief Whether the value is being typed. */
        [[nodiscard]] bool editing() const noexcept { return editing_; }

        /** @brief Whether a finger is dragging the value. */
        [[nodiscard]] bool dragging() const noexcept { return dragging_; }

        [[nodiscard]] Size minimum_size( Painter &painter, const Skin &skin ) const override;
        [[nodiscard]] Size preferred_size( Painter &painter, const Skin &skin ) const override;
        void paint( Painter &painter, const Skin &skin, float x, float y ) const override;
        bool pointer_event( const PointerEvent &event ) override;
        /// A drag across its value changes it: a pane around that scrolls across leaves it.
        [[nodiscard]] bool keeps_drag( float dx, float dy ) const noexcept override;
        bool key_down( app::Key key, app::KeyModifiers modifiers = {} ) override;
        bool text_input( std::string_view text ) override;
        void focus_changed( bool focused ) override;
        [[nodiscard]] bool focusable() const noexcept override;
        /** @brief While it is typed: the Ui raises the number keyboard. */
        [[nodiscard]] bool wants_text_input() const noexcept override { return editing_; }
        /** @brief Tapped, focused: a tap on its number types into it. */
        [[nodiscard]] bool focus_on_touch() const noexcept override { return true; }
        /** @brief A tap, not the focus, starts typing: a drag raises nothing. */
        [[nodiscard]] bool keyboard_on_focus() const noexcept override { return false; }
        [[nodiscard]] app::TextInputPurpose text_input_purpose() const noexcept override
        {
            return app::TextInputPurpose::number;
        }

    private:
        enum class Part : std::uint8_t { none, minus, value, plus };
        [[nodiscard]] Part part_at( float x, float y ) const noexcept;
        [[nodiscard]] double one_step() const noexcept { return step_ > 0.0 ? step_ : 1.0; }
        [[nodiscard]] double one_drag() const noexcept;
        [[nodiscard]] double fixed( double value ) const noexcept;
        void start_editing();
        void layout( Painter &painter, const Skin &skin ) override;
        void finish_editing( bool keep );

        double minimum_ = 0.0;
        double maximum_ = 100.0;
        double value_ = 0.0;
        double step_ = 0.0;
        double drag_step_ = 0.0;
        int decimals_ = -1;
        std::string style_{ "default" };
        ChangeCallback callback_ = nullptr;
        void *context_ = nullptr;
        std::string typed_;
        /// The finger on it, where it went down, and the value then.
        std::optional<std::int64_t> finger_;
        std::optional<std::int64_t> second_finger_;
        Part pressed_ = Part::none;
        float down_x_ = 0.0F;
        float last_x_ = 0.0F;
        double drag_from_ = 0.0;
        float travelled_ = 0.0F;
        /// − and +'s width, from the style when laid out.
        float step_width_ = 44.0F;
        bool dragging_ = false;
        bool editing_ = false;
        bool focused_ = false;
};

} // namespace sq::gui
