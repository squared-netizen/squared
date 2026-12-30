export module sq.gui:skin;

export import :src.button_style;
export import :src.check_box_style;
export import :src.drawable_ptr;
export import :src.font_ptr;
export import :src.insets;
export import :src.label_style;
export import :src.nine_patch_splits;
export import :src.panel_style;
export import :src.progress_bar_style;
export import :src.choice_style;
export import :src.number_field_style;
export import :src.help_marker_style;
export import :src.tabbed_pane_style;
export import :src.drawer_style;
export import :src.card_style;
export import :src.code_style;
export import :src.slider_style;
export import :src.touchpad_style;
export import :src.text_field_style;
export import :src.tree_style;
export import :src.menu_style;
export import :src.window_style;
import sq.graphics;
import std;

export namespace sq::gui
{

/**
 * @brief Named, reusable skin resources and widget styles.
 *
 * The skin owns named drawables and style values. Styles are plain value
 * types; drawables are shared via DrawablePtr. A skin is not thread-safe.
 */
class Skin
{
    public:
        /** @brief Construct a skin with default palette values and default styles. */
        Skin();

        /** @brief Base surface background color. */
        graphics::Color surface{ graphics::Color::from_rgba8( 28, 31, 38 ) };
        /** @brief Control background color. */
        graphics::Color control{ graphics::Color::from_rgba8( 52, 57, 68 ) };
        /** @brief Control color while hovered. */
        graphics::Color control_hover{ graphics::Color::from_rgba8( 66, 73, 87 ) };
        /** @brief Interactive accent/focus color. */
        graphics::Color accent{ graphics::Color::from_rgba8( 79, 137, 255 ) };
        /** @brief Primary text color. */
        graphics::Color text{ graphics::Color::from_rgba8( 238, 241, 247 ) };
        /** @brief Secondary/muted text color. */
        graphics::Color muted_text{ graphics::Color::from_rgba8( 174, 181, 194 ) };
        /** @brief Border color. */
        graphics::Color border{ graphics::Color::from_rgba8( 91, 99, 116 ) };
        /** @brief Default padding inside containers, in logical units. */
        float padding{ 8.0F };
        /** @brief Default spacing between children, in logical units. */
        float spacing{ 6.0F };
        /** @brief Default border thickness in logical units. */
        float border_width{ 1.0F };
        /** @brief Minimum touch target size in logical units. */
        float minimum_touch_size{ 48.0F }; // Android's figure, as the token skin's (1.22.0; was 44)
        /**
         * @brief Motion kept to what a finger moves (Settings' Reduce
         * motion, the Stage's `set_reduce_motion`): a drawer opens and
         * closes at once, and a scroll stops where the finger lifts.
         */
        bool reduce_motion{ false };

        /**
     * @brief Register a named drawable.
     * @param name Lookup name; replaces any existing drawable with the name.
     * @param drawable Drawable to store; shared ownership.
     */
        void add_drawable( std::string name, DrawablePtr drawable );

        /**
     * @brief Register a named region drawable.
     * @param name Lookup name.
     * @param region Region referenced by the new drawable; must outlive the
     * skin.
     * @param insets Content insets in logical units.
     */
        void add_region_drawable( std::string name, const graphics::TextureRegion &region,
                                  Insets insets = {} );

        /**
     * @brief Register a named nine-patch drawable.
     * @param name Lookup name.
     * @param region Region referenced by the new drawable; must outlive the
     * skin.
     * @param splits Corner scissor amounts in source pixels.
     * @param content_insets Content insets; derived from splits when empty.
     * @return `SplitsPastRegion`, and nothing registered, when they do not fit.
     */
        [[nodiscard]] ResourceResult<void>
        add_nine_patch_drawable( std::string name, const graphics::TextureRegion &region,
                                 NinePatchSplits splits,
                                 std::optional<Insets> content_insets = std::nullopt );

        /**
     * @brief Register a named nine-patch drawable from an atlas region.
     * @param name Lookup name.
     * @param region Atlas region supplying texture and splits; must outlive
     * the skin.
     * @return Nothing, or why it was not registered: `NoSplits`,
     * `SplitsPastRegion`.
     */
        [[nodiscard]] ResourceResult<void>
        add_nine_patch_drawable( std::string name, const graphics::AtlasRegion &region );

        /**
     * @brief Look up a named drawable.
     * @param name Drawable name to look up.
     * @return Shared drawable, or an empty pointer when the name is absent.
     */
        [[nodiscard]] DrawablePtr drawable( std::string_view name ) const noexcept;

        /**
     * @brief Register or replace a named immutable font resource.
     * @param name Lookup name; must be non-empty.
     * @param font Shared font resource; must be non-empty.
     * Neither may be empty (asserted).
     */
        void add_font( std::string name, FontPtr font );

        /**
     * @brief Look up a named font resource.
     * @param name Font name to look up.
     * @return Shared font, or an empty pointer when absent.
     */
        [[nodiscard]] FontPtr font( std::string_view name ) const noexcept;

        /**
     * @brief Register or replace a named panel style.
     * @param name Style name.
     * @param style Style value to store.
     */
        void add_panel_style( std::string name, PanelStyle style );

        /**
     * @brief Register or replace a named label style.
     * @param name Style name.
     * @param style Style value to store.
     */
        void add_label_style( std::string name, LabelStyle style );

        /**
     * @brief Register or replace a named button style.
     * @param name Style name.
     * @param style Style value to store.
     */
        void add_button_style( std::string name, ButtonStyle style );

        /**
     * @brief Register or replace a named text-field style.
     * @param name Style name.
     * @param style Style value to store.
     */
        void add_text_field_style( std::string name, TextFieldStyle style );

        /**
     * @brief Register or replace a named check-box style.
     * @param name Style name.
     * @param style Style value to store.
     */
        void add_check_box_style( std::string name, CheckBoxStyle style );

        /**
     * @brief Register or replace a named slider style.
     * @param name Style name.
     * @param style Style value to store.
     */
        void add_slider_style( std::string name, SliderStyle style );

        /**
     * @brief Register or replace a named touchpad style (`Joystick`, `TrackPad`).
     * @param name Style name.
     * @param style Style value to store.
     */
        void add_touchpad_style( std::string name, TouchpadStyle style );

        /**
     * @brief Register or replace a named progress-bar style.
     * @param name Style name.
     * @param style Style value to store.
     */
        void add_progress_bar_style( std::string name, ProgressBarStyle style );

        /**
     * @brief Register or replace a named window style.
     * @param name Style name.
     * @param style Style value to store.
     */
        void add_window_style( std::string name, WindowStyle style );

        /**
     * @brief Register a choice style.
     * @param name Style name; replaces an existing one.
     * @param style Style copied into the skin.
     */
        void add_choice_style( std::string name, ChoiceStyle style );

        /**
     * @brief Register a number field style.
     * @param name Style name; replaces an existing one.
     * @param style Style copied into the skin.
     */
        void add_number_field_style( std::string name, NumberFieldStyle style );

        /**
     * @brief Register a help marker style.
     * @param name Style name; replaces an existing one.
     * @param style Style copied into the skin.
     */
        void add_help_marker_style( std::string name, HelpMarkerStyle style );

        /**
     * @brief Register a tabbed pane style.
     * @param name Style name; replaces an existing one.
     * @param style Style copied into the skin.
     */
        void add_tabbed_pane_style( std::string name, TabbedPaneStyle style );

        /**
     * @brief Register a drawer style.
     * @param name Style name; replaces an existing one.
     * @param style Style copied into the skin.
     */
        void add_drawer_style( std::string name, DrawerStyle style );

        /**
     * @brief Register a card style.
     * @param name Style name; replaces an existing one.
     * @param style Style copied into the skin.
     */
        void add_card_style( std::string name, CardStyle style );

        /**
     * @brief Register a code style (sq.code's CodeView).
     * @param name Style name; replaces an existing one.
     * @param style Style copied into the skin.
     */
        void add_code_style( std::string name, CodeStyle style );

        /**
     * @brief Register a tree style (1.66.0).
     * @param name Style name; replaces an existing one.
     * @param style Style copied into the skin.
     */
        void add_tree_style( std::string name, TreeStyle style );

        /**
     * @brief Register a context menu style (1.67.0).
     * @param name Style name; replaces an existing one.
     * @param style Style copied into the skin.
     */
        void add_menu_style( std::string name, MenuStyle style );

        /**
     * @brief Look up a panel style.
     * @param name Style name to look up.
     * @return Named style, or `default` when the name is absent.
     * When `default` is also absent: the style as it is made, with nothing set.
     */
        [[nodiscard]] const PanelStyle &panel_style( std::string_view name ) const;

        /**
     * @brief Look up a label style.
     * @param name Style name to look up.
     * @return Named style, or `default` when the name is absent.
     * When `default` is also absent: the style as it is made, with nothing set.
     */
        [[nodiscard]] const LabelStyle &label_style( std::string_view name ) const;

        /**
     * @brief Look up a button style.
     * @param name Style name to look up.
     * @return Named style, or `default` when the name is absent.
     * When `default` is also absent: the style as it is made, with nothing set.
     */
        [[nodiscard]] const ButtonStyle &button_style( std::string_view name ) const;

        /**
     * @brief Look up a text-field style.
     * @param name Style name to look up.
     * @return Named style, or `default` when the name is absent.
     * When `default` is also absent: the style as it is made, with nothing set.
     */
        [[nodiscard]] const TextFieldStyle &text_field_style( std::string_view name ) const;

        /**
     * @brief Look up a check-box style.
     * @param name Style name to look up.
     * @return Named style, or `default` when the name is absent.
     * When `default` is also absent: the style as it is made, with nothing set.
     */
        [[nodiscard]] const CheckBoxStyle &check_box_style( std::string_view name ) const;

        /**
     * @brief Look up a slider style.
     * @param name Style name to look up.
     * @return Named style, or `default` when the name is absent.
     * When `default` is also absent: the style as it is made, with nothing set.
     */
        [[nodiscard]] const SliderStyle &slider_style( std::string_view name ) const;

        /**
     * @brief Look up a touchpad style.
     * @param name Style name to look up.
     * @return Named style, or `default` when the name is absent.
     * When `default` is also absent: the style as it is made, with nothing set.
     */
        [[nodiscard]] const TouchpadStyle &touchpad_style( std::string_view name ) const;

        /**
     * @brief Look up a progress-bar style.
     * @param name Style name to look up.
     * @return Named style, or `default` when the name is absent.
     * When `default` is also absent: the style as it is made, with nothing set.
     */
        [[nodiscard]] const ProgressBarStyle &progress_bar_style( std::string_view name ) const;

        /**
     * @brief Look up a window style.
     * @param name Style name to look up.
     * @return Named style, or `default` when the name is absent.
     * When `default` is also absent: the style as it is made, with nothing set.
     */
        [[nodiscard]] const WindowStyle &window_style( std::string_view name ) const;

        /**
     * @brief Find a choice style.
     * @param name Style name; one the skin lacks is its `default`.
     * @return The style.
     */
        [[nodiscard]] const ChoiceStyle &choice_style( std::string_view name ) const;

        /**
     * @brief Find a number field style.
     * @param name Style name; one the skin lacks is its `default`.
     * @return The style.
     */
        [[nodiscard]] const NumberFieldStyle &number_field_style( std::string_view name ) const;

        /**
     * @brief Find a help marker style.
     * @param name Style name; one the skin lacks is its `default`.
     * @return The style.
     */
        [[nodiscard]] const HelpMarkerStyle &help_marker_style( std::string_view name ) const;

        /**
     * @brief Find a tabbed pane style.
     * @param name Style name; one the skin lacks is its `default`.
     * @return The style.
     */
        [[nodiscard]] const TabbedPaneStyle &tabbed_pane_style( std::string_view name ) const;

        /**
     * @brief Find a drawer style.
     * @param name Style name; one the skin lacks is its `default`.
     * @return The style.
     */
        [[nodiscard]] const DrawerStyle &drawer_style( std::string_view name ) const;

        /**
     * @brief Find a card style.
     * @param name Style name; one the skin lacks is its `default`.
     * @return The style.
     */
        [[nodiscard]] const CardStyle &card_style( std::string_view name ) const;

        /**
     * @brief Find a code style.
     * @param name Style name; one the skin lacks is its `default`.
     * @return The style.
     */
        [[nodiscard]] const CodeStyle &code_style( std::string_view name ) const;

        /**
     * @brief Find a tree style: "default" (touch-high rows) and "dense"
     * (a keyboard's) are the skin's own.
     * @param name Style name; one the skin lacks is its `default`.
     * @return The style.
     */
        [[nodiscard]] const TreeStyle &tree_style( std::string_view name ) const;

        /**
     * @brief Find a context menu style: "default" (touch-high items) and
     * "dense" (a keyboard's) are the skin's own (1.67.0).
     * @param name Style name; one the skin lacks is its `default`.
     * @return The style.
     */
        [[nodiscard]] const MenuStyle &menu_style( std::string_view name ) const;

    private:
        std::unordered_map<std::string, DrawablePtr> drawables_;
        std::unordered_map<std::string, FontPtr> fonts_;
        std::unordered_map<std::string, PanelStyle> panel_styles_;
        std::unordered_map<std::string, LabelStyle> label_styles_;
        std::unordered_map<std::string, ButtonStyle> button_styles_;
        std::unordered_map<std::string, TextFieldStyle> text_field_styles_;
        std::unordered_map<std::string, CheckBoxStyle> check_box_styles_;
        std::unordered_map<std::string, SliderStyle> slider_styles_;
        std::unordered_map<std::string, TouchpadStyle> touchpad_styles_;
        std::unordered_map<std::string, ProgressBarStyle> progress_bar_styles_;
        std::unordered_map<std::string, WindowStyle> window_styles_;
        std::unordered_map<std::string, ChoiceStyle> choice_styles_;
        std::unordered_map<std::string, NumberFieldStyle> number_field_styles_;
        std::unordered_map<std::string, HelpMarkerStyle> help_marker_styles_;
        std::unordered_map<std::string, TabbedPaneStyle> tabbed_pane_styles_;
        std::unordered_map<std::string, DrawerStyle> drawer_styles_;
        std::unordered_map<std::string, CardStyle> card_styles_;
        std::unordered_map<std::string, CodeStyle> code_styles_;
        std::unordered_map<std::string, TreeStyle> tree_styles_;
        std::unordered_map<std::string, MenuStyle> menu_styles_;
};

} // namespace sq::gui
