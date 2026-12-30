module;

#include <assert.h>

module sq.gui;

import sq.graphics;
import std;

namespace sq::gui
{

// The helpers below were an anonymous namespace in the
// original single translation unit; they are shared now.
using namespace detail;

Skin::Skin()
{
    const auto panel = std::make_shared<ColorDrawable>( surface );
    const auto tooltip =
        std::make_shared<ColorDrawable>( graphics::Color::from_rgba8( 24, 27, 34, 245 ) );
    const auto normal = std::make_shared<ColorDrawable>( control, Size{ 0.0F, minimum_touch_size },
                                                         Insets{ 12, 8, 12, 8 } );
    const auto hover = std::make_shared<ColorDrawable>(
        control_hover, Size{ 0.0F, minimum_touch_size }, Insets{ 12, 8, 12, 8 } );
    const auto active = std::make_shared<ColorDrawable>( accent, Size{ 0.0F, minimum_touch_size },
                                                         Insets{ 12, 8, 12, 8 } );
    const auto disabled =
        std::make_shared<ColorDrawable>( graphics::Color::from_rgba8( 45, 48, 56 ),
                                         Size{ 0.0F, minimum_touch_size }, Insets{ 12, 8, 12, 8 } );

    add_drawable( "panel", panel );
    add_drawable( "tooltip", tooltip );
    add_drawable( "control", normal );
    add_drawable( "control.hover", hover );
    add_drawable( "control.active", active );
    add_drawable( "control.disabled", disabled );
    add_panel_style( "default", { panel } );
    add_panel_style( "tooltip", { tooltip } );
    add_label_style( "default", {} );
    add_button_style( "default", { normal, hover, active, disabled, text, muted_text,
                                   minimum_touch_size, 12.0F, nullptr } );
    add_text_field_style( "default",
                          { normal, active, text, accent, minimum_touch_size, 10.0F, nullptr } );
    add_check_box_style( "default",
                         { normal, active, disabled, text, 8.0F, minimum_touch_size, nullptr } );
    add_slider_style( "default", { normal, active, active, 120.0F, minimum_touch_size } );
    add_touchpad_style( "default", { normal, active, 120.0F } );
    add_progress_bar_style( "default", { normal, active, 120.0F, 12.0F } );
    add_window_style( "default",
                      { panel, normal, normal, hover, active, text, text,
                        graphics::Color::from_rgba8( 0, 0, 0, 140 ),
                        Insets{ 8.0F, 8.0F, 8.0F, 8.0F }, 36.0F, 28.0F, 8.0F, nullptr } );
    ChoiceStyle choice;
    choice.normal = normal;
    choice.open = hover;
    choice.disabled = disabled;
    choice.list = panel;
    choice.selected = active;
    choice.highlighted = hover;
    choice.text = text;
    choice.muted_text = muted_text;
    choice.selected_text = text;
    choice.arrow = muted_text;
    choice.minimum_height = minimum_touch_size;
    choice.item_height = minimum_touch_size;
    add_choice_style( "default", choice );
    NumberFieldStyle number;
    number.normal = normal;
    number.active = active;
    number.disabled = disabled;
    number.step = normal;
    number.step_pressed = hover;
    number.text = text;
    number.muted_text = muted_text;
    number.step_text = text;
    number.cursor = accent;
    number.minimum_height = minimum_touch_size;
    number.step_width = minimum_touch_size;
    add_number_field_style( "default", number );
    HelpMarkerStyle help;
    help.marker = normal;
    help.marker_open = active;
    help.marker_text = text;
    help.card = tooltip;
    help.card_text = text;
    add_help_marker_style( "default", help );
    TabbedPaneStyle tabs;
    tabs.strip = panel;
    tabs.tab = normal;
    tabs.tab_selected = active;
    tabs.tab_pressed = hover;
    tabs.text = text;
    tabs.selected_text = text;
    tabs.tab_height = minimum_touch_size;
    add_tabbed_pane_style( "default", tabs );
    // "quiet": thin, as neovim's are: words in a 24-unit band, the shown one
    // lit and lined, no boxes; touched in the whole strip; none for one tab.
    TabbedPaneStyle quiet;
    quiet.tab_pressed = hover;
    quiet.text = muted_text;
    quiet.selected_text = text;
    quiet.indicator = accent;
    quiet.tab_height = minimum_touch_size;
    quiet.drawn_height = 24.0F;
    quiet.spacing = 0.0F;
    quiet.hide_single = true;
    add_tabbed_pane_style( "quiet", quiet );
    DrawerStyle drawer;
    drawer.panel = panel;
    // The tag, closed, is see-through: it sits over the work at the edge
    // and shouldn't hide it. Held, it is solid.
    graphics::Color faint = control;
    faint.alpha = 0.45F;
    drawer.tag = std::make_shared<ColorDrawable>( faint );
    drawer.tag_pressed = hover;
    drawer.arrow = text;
    drawer.arrow.alpha = 0.7F;
    add_drawer_style( "default", drawer );
    CardStyle card;
    card.normal = panel;
    card.pressed = hover;
    card.title = text;
    card.text = muted_text;
    add_card_style( "default", card );
    CodeStyle code;
    code.background = surface;
    code.gutter = surface;
    code.text = text;
    code.current_number = text;
    code.line_number = muted_text;
    code.caret = accent;
    code.selection = accent;
    code.selection.alpha = 0.35F;
    add_code_style( "default", code );
    // Trees: a phone's rows are touch-high; "dense", a keyboard's, are not.
    TreeStyle tree;
    tree.selected = active;
    tree.pressed = hover;
    tree.text = text;
    tree.selected_text = text;
    tree.mark = muted_text;
    tree.row_height = minimum_touch_size;
    add_tree_style( "default", tree );
    TreeStyle dense = tree;
    dense.row_height = 24.0F;
    dense.indent = 12.0F;
    dense.padding = 4.0F;
    dense.spacing = 4.0F;
    dense.guide = border;
    add_tree_style( "dense", dense );
    // Context menus: on a panel, the item held or reached with keys lit as a
    // button is under a finger; "dense" in a keyboard's smaller items.
    MenuStyle menu;
    menu.background = panel;
    menu.highlighted = hover;
    menu.text = text;
    menu.muted_text = muted_text;
    menu.hint_text = muted_text;
    menu.highlighted_text = text;
    menu.separator = border;
    menu.item_height = minimum_touch_size;
    add_menu_style( "default", menu );
    MenuStyle dense_menu = menu;
    dense_menu.item_height = 28.0F;
    dense_menu.title_height = 24.0F;
    dense_menu.separator_height = 5.0F;
    dense_menu.padding = 8.0F;
    dense_menu.minimum_width = 120.0F;
    add_menu_style( "dense", dense_menu );
}

void Skin::add_drawable( std::string name, DrawablePtr drawable )
{
    assert( !name.empty() && drawable && "a drawable, and its name" );
    drawables_[std::move( name )] = std::move( drawable );
}

void Skin::add_region_drawable( std::string name, const graphics::TextureRegion &region,
                                Insets insets )
{
    add_drawable( std::move( name ), std::make_shared<RegionDrawable>( region, insets ) );
}

ResourceResult<void> Skin::add_nine_patch_drawable( std::string name,
                                                    const graphics::TextureRegion &region,
                                                    NinePatchSplits splits,
                                                    std::optional<Insets> content_insets )
{
    ResourceResult<DrawablePtr> made = NinePatchDrawable::make( region, splits, content_insets );
    if( !made.has_value() ) {
        return std::unexpected( made.error() );
    }
    add_drawable( std::move( name ), std::move( *made ) );
    return {};
}

ResourceResult<void> Skin::add_nine_patch_drawable( std::string name,
                                                    const graphics::AtlasRegion &region )
{
    const auto &splits = region.splits();
    if( !splits ) {
        return std::unexpected( ResourceError{ .code = ResourceErrorCode::NoSplits } );
    }
    const auto &split = *splits;
    std::optional<Insets> insets;
    if( const auto &pads = region.pads() ) {
        const auto &pad = *pads;
        insets = Insets{ static_cast<float>( pad[0] ), static_cast<float>( pad[2] ),
                         static_cast<float>( pad[1] ), static_cast<float>( pad[3] ) };
    }
    return add_nine_patch_drawable( std::move( name ), region.region(),
                                    NinePatchSplits{ split[0], split[2], split[1], split[3] },
                                    insets );
}

DrawablePtr Skin::drawable( std::string_view name ) const noexcept
{
    const auto found = drawables_.find( std::string( name ) );
    return found == drawables_.end() ? DrawablePtr{} : found->second;
}

void Skin::add_font( std::string name, FontPtr font )
{
    assert( !name.empty() && font && "a font, and its name" );
    fonts_[std::move( name )] = std::move( font );
}

FontPtr Skin::font( std::string_view name ) const noexcept
{
    const auto found = fonts_.find( std::string( name ) );
    return found == fonts_.end() ? FontPtr{} : found->second;
}

void Skin::add_panel_style( std::string name, PanelStyle style )
{
    panel_styles_[std::move( name )] = std::move( style );
}

void Skin::add_label_style( std::string name, LabelStyle style )
{
    label_styles_[std::move( name )] = std::move( style );
}

void Skin::add_button_style( std::string name, ButtonStyle style )
{
    button_styles_[std::move( name )] = std::move( style );
}

void Skin::add_choice_style( std::string name, ChoiceStyle style )
{
    choice_styles_[std::move( name )] = std::move( style );
}

const ChoiceStyle &Skin::choice_style( std::string_view name ) const
{
    return style_or_default( choice_styles_, name );
}

void Skin::add_number_field_style( std::string name, NumberFieldStyle style )
{
    number_field_styles_[std::move( name )] = std::move( style );
}

const NumberFieldStyle &Skin::number_field_style( std::string_view name ) const
{
    return style_or_default( number_field_styles_, name );
}

void Skin::add_help_marker_style( std::string name, HelpMarkerStyle style )
{
    help_marker_styles_[std::move( name )] = std::move( style );
}

const HelpMarkerStyle &Skin::help_marker_style( std::string_view name ) const
{
    return style_or_default( help_marker_styles_, name );
}

void Skin::add_tabbed_pane_style( std::string name, TabbedPaneStyle style )
{
    tabbed_pane_styles_[std::move( name )] = std::move( style );
}

const TabbedPaneStyle &Skin::tabbed_pane_style( std::string_view name ) const
{
    return style_or_default( tabbed_pane_styles_, name );
}

void Skin::add_drawer_style( std::string name, DrawerStyle style )
{
    drawer_styles_[std::move( name )] = std::move( style );
}

const DrawerStyle &Skin::drawer_style( std::string_view name ) const
{
    return style_or_default( drawer_styles_, name );
}

void Skin::add_card_style( std::string name, CardStyle style )
{
    card_styles_[std::move( name )] = std::move( style );
}

const CardStyle &Skin::card_style( std::string_view name ) const
{
    return style_or_default( card_styles_, name );
}

void Skin::add_code_style( std::string name, CodeStyle style )
{
    code_styles_[std::move( name )] = style;
}

const CodeStyle &Skin::code_style( std::string_view name ) const
{
    return style_or_default( code_styles_, name );
}

void Skin::add_tree_style( std::string name, TreeStyle style )
{
    tree_styles_[std::move( name )] = std::move( style );
}

const TreeStyle &Skin::tree_style( std::string_view name ) const
{
    return style_or_default( tree_styles_, name );
}

void Skin::add_menu_style( std::string name, MenuStyle style )
{
    menu_styles_[std::move( name )] = std::move( style );
}

const MenuStyle &Skin::menu_style( std::string_view name ) const
{
    return style_or_default( menu_styles_, name );
}

void Skin::add_text_field_style( std::string name, TextFieldStyle style )
{
    text_field_styles_[std::move( name )] = std::move( style );
}

void Skin::add_check_box_style( std::string name, CheckBoxStyle style )
{
    check_box_styles_[std::move( name )] = std::move( style );
}

void Skin::add_touchpad_style( std::string name, TouchpadStyle style )
{
    touchpad_styles_[std::move( name )] = std::move( style );
}

void Skin::add_slider_style( std::string name, SliderStyle style )
{
    slider_styles_[std::move( name )] = std::move( style );
}

void Skin::add_progress_bar_style( std::string name, ProgressBarStyle style )
{
    progress_bar_styles_[std::move( name )] = std::move( style );
}

void Skin::add_window_style( std::string name, WindowStyle style )
{
    window_styles_[std::move( name )] = std::move( style );
}

const PanelStyle &Skin::panel_style( std::string_view name ) const
{
    return style_or_default( panel_styles_, name );
}

const LabelStyle &Skin::label_style( std::string_view name ) const
{
    return style_or_default( label_styles_, name );
}

const ButtonStyle &Skin::button_style( std::string_view name ) const
{
    return style_or_default( button_styles_, name );
}

const TextFieldStyle &Skin::text_field_style( std::string_view name ) const
{
    return style_or_default( text_field_styles_, name );
}

const CheckBoxStyle &Skin::check_box_style( std::string_view name ) const
{
    return style_or_default( check_box_styles_, name );
}

const TouchpadStyle &Skin::touchpad_style( std::string_view name ) const
{
    return style_or_default( touchpad_styles_, name );
}

const SliderStyle &Skin::slider_style( std::string_view name ) const
{
    return style_or_default( slider_styles_, name );
}

const ProgressBarStyle &Skin::progress_bar_style( std::string_view name ) const
{
    return style_or_default( progress_bar_styles_, name );
}

const WindowStyle &Skin::window_style( std::string_view name ) const
{
    return style_or_default( window_styles_, name );
}

} // namespace sq::gui
