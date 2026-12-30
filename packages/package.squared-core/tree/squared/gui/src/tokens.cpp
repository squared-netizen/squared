module sq.gui;

namespace sq::gui
{

namespace
{

[[nodiscard]] graphics::Color times( graphics::Color a, graphics::Color b ) noexcept
{
    return { .red = a.red * b.red,
             .green = a.green * b.green,
             .blue = a.blue * b.blue,
             .alpha = a.alpha * b.alpha };
}

/// How much of the pixel at (x, y) (its middle) a rounded square covers:
/// `size` across, corners `radius`, `inset` in from the edge. 0 to 1, by the
/// distance to its edge, so its edge is smooth.
[[nodiscard]] float coverage( int x, int y, int size, float radius, float inset ) noexcept
{
    const float half = ( static_cast<float>( size ) * 0.5F ) - inset;
    const float r = std::max( 0.0F, radius - inset );
    const float px =
        std::abs( ( static_cast<float>( x ) + 0.5F ) - ( static_cast<float>( size ) * 0.5F ) );
    const float py =
        std::abs( ( static_cast<float>( y ) + 0.5F ) - ( static_cast<float>( size ) * 0.5F ) );
    const float qx = std::max( px - ( half - r ), 0.0F );
    const float qy = std::max( py - ( half - r ), 0.0F );
    const float outside = std::hypot( qx, qy ) +
                          std::min( std::max( px - ( half - r ), py - ( half - r ) ), 0.0F ) - r;
    return std::clamp( 0.5F - outside, 0.0F, 1.0F );
}

/// A shape into the image at `at`: white, its alpha the coverage (a line:
/// the outer's less the inner's).
void draw_shape( TokenArt &art, const TokenArt::Piece &at, float radius, float stroke, bool line )
{
    for( int y = 0; y < at.height; ++y ) {
        for( int x = 0; x < at.width; ++x ) {
            float a = coverage( x, y, at.width, radius, 0.0F );
            if( line ) {
                a = std::max( 0.0F, a - coverage( x, y, at.width, radius, stroke ) );
            }
            const auto i = static_cast<std::size_t>( ( ( at.y + y ) * art.width ) + at.x + x ) * 4U;
            art.pixels[i + 0] = 255;
            art.pixels[i + 1] = 255;
            art.pixels[i + 2] = 255;
            art.pixels[i + 3] = static_cast<std::uint8_t>( std::lround( a * 255.0F ) );
        }
    }
}

/// A bevel's side into the image at `at` (a square, `width` pixels deep at
/// each edge): `top` its top and left edges, else its bottom and right, the
/// two meeting on the diagonal from its top right to its bottom left, as
/// Motif mitres them (the diagonal's pixels the top's). White, solid.
void draw_bevel( TokenArt &art, const TokenArt::Piece &at, int width, bool top )
{
    const int s = at.width;
    for( int y = 0; y < at.height; ++y ) {
        for( int x = 0; x < at.width; ++x ) {
            const bool edge = x < width || y < width || x >= s - width || y >= s - width;
            const bool upper = x + y <= s - 1;
            const bool lit = edge && ( top == upper );
            const auto i = static_cast<std::size_t>( ( ( at.y + y ) * art.width ) + at.x + x ) * 4U;
            art.pixels[i + 0] = 255;
            art.pixels[i + 1] = 255;
            art.pixels[i + 2] = 255;
            art.pixels[i + 3] = lit ? 255 : 0;
        }
    }
}

} // namespace

Tokens dark_tokens() noexcept
{
    return Tokens{};
}

TokenArt make_token_art( const Tokens &tokens )
{
    TokenArt art;
    // A corner is the radius, at least 2 pixels; each piece is two corners
    // and a middle pixel or two across, a pixel apart from the next.
    const int corner = std::max( 2, static_cast<int>( std::ceil( tokens.radius ) ) );
    const int size = ( corner * 2 ) + 2;
    const float stroke = std::max( 1.0F, tokens.stroke );
    art.corner = corner;
    art.white = { 1, 1, 4, 4 };
    art.round_fill = { 6, 1, size, size };
    art.round_line = { 6 + size + 1, 1, size, size };
    art.circle_fill = { 6 + ( ( size + 1 ) * 2 ), 1, size, size };
    art.circle_line = { 6 + ( ( size + 1 ) * 3 ), 1, size, size };
    // The bevel's sides: its width at each corner, two pixels between.
    const int bevel = std::max( 1, static_cast<int>( std::ceil( tokens.bevel ) ) );
    const int bevel_size = ( bevel * 2 ) + 2;
    art.bevel = bevel;
    art.bevel_top = { art.circle_line.x + size + 1, 1, bevel_size, bevel_size };
    art.bevel_bottom = { art.bevel_top.x + bevel_size + 1, 1, bevel_size, bevel_size };
    art.width = art.bevel_bottom.x + bevel_size + 1;
    art.height = std::max( size, bevel_size ) + 2;
    art.pixels.assign( static_cast<std::size_t>( art.width * art.height ) * 4U, 0 );
    for( int y = art.white.y; y < art.white.y + art.white.height; ++y ) {
        for( int x = art.white.x; x < art.white.x + art.white.width; ++x ) {
            const auto i = static_cast<std::size_t>( ( y * art.width ) + x ) * 4U;
            std::fill_n( art.pixels.begin() + static_cast<std::ptrdiff_t>( i ), 4,
                         std::uint8_t{ 255 } );
        }
    }
    const float r = static_cast<float>( corner );
    draw_shape( art, art.round_fill, r, stroke, false );
    draw_shape( art, art.round_line, r, stroke, true );
    draw_shape( art, art.circle_fill, static_cast<float>( size ) * 0.5F, stroke, false );
    draw_shape( art, art.circle_line, static_cast<float>( size ) * 0.5F, stroke, true );
    draw_bevel( art, art.bevel_top, bevel, true );
    draw_bevel( art, art.bevel_bottom, bevel, false );
    return art;
}

// ---- drawables ----------------------------------------------------------------------------------

TintedDrawable::TintedDrawable( DrawablePtr base, graphics::Color color ) noexcept
    : base_( std::move( base ) )
    , color_( color )
{}

Size TintedDrawable::minimum_size() const noexcept
{
    return base_ ? base_->minimum_size() : Size{};
}

Insets TintedDrawable::content_insets() const noexcept
{
    return base_ ? base_->content_insets() : Insets{};
}

void TintedDrawable::draw( Painter &painter, const Rectangle &rectangle,
                           graphics::Color tint ) const
{
    if( base_ ) {
        base_->draw( painter, rectangle, times( color_, tint ) );
    }
}

LayeredDrawable::LayeredDrawable( std::vector<DrawablePtr> layers ) noexcept
    : layers_( std::move( layers ) )
{}

Size LayeredDrawable::minimum_size() const noexcept
{
    Size most;
    for( const DrawablePtr &layer : layers_ ) {
        if( layer ) {
            const Size s = layer->minimum_size();
            most = { std::max( most.width, s.width ), std::max( most.height, s.height ) };
        }
    }
    return most;
}

Insets LayeredDrawable::content_insets() const noexcept
{
    return !layers_.empty() && layers_.front() ? layers_.front()->content_insets() : Insets{};
}

void LayeredDrawable::draw( Painter &painter, const Rectangle &rectangle,
                            graphics::Color tint ) const
{
    for( const DrawablePtr &layer : layers_ ) {
        if( layer ) {
            layer->draw( painter, rectangle, tint );
        }
    }
}

// ---- the skin -----------------------------------------------------------------------------------

void apply_tokens( Skin &skin, const Tokens &t, const TokenRegions &regions )
{
    skin.surface = t.surface;
    skin.control = t.raised;
    skin.control_hover = t.pressed;
    skin.accent = t.accent;
    skin.text = t.text;
    skin.muted_text = t.muted_text;
    skin.border = t.border;
    skin.padding = t.padding;
    skin.spacing = t.spacing;
    skin.border_width = t.stroke;
    skin.minimum_touch_size = t.touch;

    const int c = regions.corner;
    const NinePatchSplits splits{ c, c, c, c };
    const Insets inside{ t.padding, t.padding * 0.5F, t.padding, t.padding * 0.5F };
    const auto shape = [&]( const graphics::TextureRegion &region ) -> DrawablePtr {
        return std::make_shared<NinePatchDrawable>( region, splits, inside );
    };
    const DrawablePtr round_fill = shape( regions.round_fill );
    const DrawablePtr round_line = shape( regions.round_line );
    const DrawablePtr pill_fill = shape( regions.circle_fill );
    const DrawablePtr circle_fill =
        std::make_shared<NinePatchDrawable>( regions.circle_fill, splits );
    const auto tinted = []( const DrawablePtr &base, graphics::Color color ) -> DrawablePtr {
        return std::make_shared<TintedDrawable>( base, color );
    };
    const auto fill = [&]( graphics::Color color ) { return tinted( round_fill, color ); };
    const auto line = [&]( graphics::Color color ) { return tinted( round_line, color ); };
    const auto boxed = [&]( graphics::Color inside_color, graphics::Color edge ) -> DrawablePtr {
        return std::make_shared<LayeredDrawable>(
            std::vector<DrawablePtr>{ fill( inside_color ), line( edge ) } );
    };

    // A bevel (Motif's): a face with its four edges lit on two sides and
    // shaded on the other two. Raised, the top and left are lit; sunken, the
    // bottom and right. Without one (0), every helper below is the flat
    // drawable it was before 1.68.0, so a flat look is drawn as it was.
    const bool bevelled = t.bevel > 0.0F;
    const int bevel_px = regions.bevel;
    const NinePatchSplits bevel_splits{ bevel_px, bevel_px, bevel_px, bevel_px };
    const DrawablePtr bevel_top =
        std::make_shared<NinePatchDrawable>( regions.bevel_top, bevel_splits );
    const DrawablePtr bevel_bottom =
        std::make_shared<NinePatchDrawable>( regions.bevel_bottom, bevel_splits );
    const auto bevel = [&]( graphics::Color face, bool raised ) -> DrawablePtr {
        return std::make_shared<LayeredDrawable>( std::vector<DrawablePtr>{
            fill( face ), tinted( bevel_top, raised ? t.top_shadow : t.bottom_shadow ),
            tinted( bevel_bottom, raised ? t.bottom_shadow : t.top_shadow ) } );
    };
    // A control at rest: raised, or flat.
    const auto control = [&]( graphics::Color face ) -> DrawablePtr {
        return bevelled ? bevel( face, true ) : fill( face );
    };
    // A control held down: sunken, or flat.
    const auto held = [&]( graphics::Color face ) -> DrawablePtr {
        return bevelled ? bevel( face, false ) : fill( face );
    };
    // A field (text, a number, a check box): sunken, ringed in `ring` when
    // it has the focus; flat, its inside edged in `edge`.
    const auto field_box = [&]( graphics::Color inside_color, graphics::Color edge,
                                bool focused ) -> DrawablePtr {
        if( !bevelled ) {
            return boxed( inside_color, edge );
        }
        if( !focused ) {
            return bevel( inside_color, false );
        }
        return std::make_shared<LayeredDrawable>(
            std::vector<DrawablePtr>{ bevel( inside_color, false ), line( edge ) } );
    };
    // A box over others (a card, a menu, a help card): raised, or edged.
    const auto framed = [&]( graphics::Color inside_color, graphics::Color edge ) -> DrawablePtr {
        return bevelled ? bevel( inside_color, true ) : boxed( inside_color, edge );
    };

    // The drawables by name, for layouts and skins that name them.
    skin.add_drawable( "white", std::make_shared<RegionDrawable>( regions.white ) );
    skin.add_drawable( "surface", fill( t.surface ) );
    skin.add_drawable( "raised", control( t.raised ) );
    skin.add_drawable( "sunken", field_box( t.surface, t.border, false ) );
    skin.add_drawable( "accent", fill( t.accent ) );
    skin.add_drawable( "outline", line( t.border ) );

    PanelStyle panel = skin.panel_style( "default" );
    panel.background = fill( t.surface );
    skin.add_panel_style( "default", panel );
    PanelStyle raised_panel = panel;
    raised_panel.background = control( t.raised );
    skin.add_panel_style( "raised", raised_panel );
    // A tooltip's words are a label's, in the look's text: its ground is the look's too.
    PanelStyle tooltip = skin.panel_style( "tooltip" );
    tooltip.background = framed( t.surface, t.border );
    skin.add_panel_style( "tooltip", tooltip );

    LabelStyle label = skin.label_style( "default" );
    label.text = t.text;
    label.muted_text = t.muted_text;
    skin.add_label_style( "default", label );
    // Words that warn: a game's pool at a third ("Red for danger", Jesse,
    // 2026-12-23), a count of warnings.
    LabelStyle danger_label = label;
    danger_label.text = t.danger;
    skin.add_label_style( "danger", danger_label );
    LabelStyle warning_label = label;
    warning_label.text = t.warning;
    skin.add_label_style( "warning", warning_label );

    const ButtonStyle given_button = skin.button_style( "default" );
    const auto button = [&]( graphics::Color normal, graphics::Color down, graphics::Color text ) {
        ButtonStyle b = given_button;
        b.normal = control( normal );
        b.hovered = held( down );
        b.pressed = held( down );
        b.disabled = fill( t.surface );
        b.text = text;
        b.disabled_text = t.muted_text;
        b.minimum_height = t.touch;
        b.horizontal_padding = t.padding;
        return b;
    };
    skin.add_button_style( "default", button( t.raised, t.pressed, t.text ) );
    skin.add_button_style( "accent", button( t.accent, t.pressed, t.accent_text ) );
    skin.add_button_style( "danger", button( t.danger, t.pressed, t.text ) );
    // Warning's words: whichever of the text and the ground reads on its
    // orange (a light look's is deep, a dark look's bright).
    skin.add_button_style( "warning", button( t.warning, t.pressed,
                                              contrast_ratio( t.text, t.warning ) >=
                                                      contrast_ratio( t.background, t.warning )
                                                  ? t.text
                                                  : t.background ) );
    ButtonStyle plain = button( t.surface, t.pressed, t.text );
    plain.normal = nullptr; // text alone, until pressed
    skin.add_button_style( "plain", plain );

    TextFieldStyle field = skin.text_field_style( "default" );
    field.normal = field_box( t.background, t.border, false );
    field.focused = field_box( t.background, t.accent, true );
    field.text = t.text;
    field.cursor = t.accent;
    field.minimum_height = t.touch;
    field.horizontal_padding = t.padding;
    skin.add_text_field_style( "default", field );

    CheckBoxStyle check = skin.check_box_style( "default" );
    check.unchecked = field_box( t.background, t.border, false );
    check.checked = bevelled ? bevel( t.accent, false ) : boxed( t.accent, t.accent );
    check.disabled = line( t.muted_text );
    check.text = t.text;
    check.spacing = t.spacing;
    check.minimum_touch_size = t.touch;
    skin.add_check_box_style( "default", check );

    SliderStyle slider = skin.slider_style( "default" );
    // Bevelled: a sunken trough, the filled part flat in it, a raised knob.
    slider.track = bevelled ? bevel( t.pressed, false ) : tinted( pill_fill, t.raised );
    slider.filled_track = bevelled ? fill( t.accent ) : tinted( pill_fill, t.accent );
    slider.knob = bevelled ? bevel( t.raised, true ) : tinted( circle_fill, t.text );
    slider.minimum_touch_size = t.touch;
    skin.add_slider_style( "default", slider );

    ProgressBarStyle bar = skin.progress_bar_style( "default" );
    bar.track = bevelled ? bevel( t.pressed, false ) : tinted( pill_fill, t.raised );
    bar.fill = bevelled ? fill( t.accent ) : tinted( pill_fill, t.accent );
    skin.add_progress_bar_style( "default", bar );

    TouchpadStyle pad = skin.touchpad_style( "default" );
    pad.background = tinted( circle_fill, t.surface );
    pad.knob = tinted( circle_fill, t.accent );
    skin.add_touchpad_style( "default", pad );

    ChoiceStyle choice = skin.choice_style( "default" );
    // Bevelled, a choice is Motif's option menu: a raised button.
    choice.normal = bevelled ? bevel( t.raised, true ) : boxed( t.background, t.border );
    choice.open = bevelled ? bevel( t.pressed, false ) : boxed( t.background, t.accent );
    choice.disabled = line( t.muted_text );
    choice.list = framed( t.surface, t.border );
    choice.selected = fill( t.accent );
    choice.highlighted = fill( t.raised );
    choice.text = t.text;
    choice.muted_text = t.muted_text;
    choice.selected_text = t.accent_text;
    choice.arrow = t.muted_text;
    choice.minimum_height = t.touch;
    choice.horizontal_padding = t.padding;
    choice.item_height = t.touch;
    skin.add_choice_style( "default", choice );

    NumberFieldStyle number = skin.number_field_style( "default" );
    number.normal = field_box( t.background, t.border, false );
    number.active = field_box( t.background, t.accent, true );
    number.disabled = line( t.muted_text );
    number.step = control( t.raised );
    number.step_pressed = held( t.pressed );
    number.text = t.text;
    number.muted_text = t.muted_text;
    number.step_text = t.text;
    number.cursor = t.accent;
    number.minimum_height = t.touch;
    number.step_width = t.touch;
    skin.add_number_field_style( "default", number );

    HelpMarkerStyle help = skin.help_marker_style( "default" );
    help.marker = tinted( circle_fill, t.raised );
    help.marker_open = tinted( circle_fill, t.accent );
    help.marker_text = t.text;
    help.card = framed( t.surface, t.border );
    help.card_text = t.text;
    help.padding = t.padding;
    skin.add_help_marker_style( "default", help );

    TabbedPaneStyle tabs = skin.tabbed_pane_style( "default" );
    tabs.strip = fill( t.surface );
    tabs.tab = control( t.raised );
    tabs.tab_selected = control( t.accent );
    tabs.tab_pressed = held( t.pressed );
    tabs.text = t.text;
    tabs.selected_text = t.accent_text;
    tabs.tab_height = t.touch;
    tabs.padding = t.padding;
    skin.add_tabbed_pane_style( "default", tabs );

    TabbedPaneStyle quiet = skin.tabbed_pane_style( "quiet" );
    quiet.strip = nullptr;
    quiet.tab = nullptr;
    quiet.tab_selected = nullptr;
    quiet.tab_pressed = fill( t.pressed );
    quiet.text = t.muted_text;
    quiet.selected_text = t.text;
    quiet.indicator = t.accent;
    quiet.tab_height = t.touch;
    quiet.padding = t.padding;
    quiet.drawn_height = 24.0F;
    quiet.spacing = 0.0F;
    quiet.hide_single = true;
    skin.add_tabbed_pane_style( "quiet", quiet );

    DrawerStyle drawer = skin.drawer_style( "default" );
    drawer.panel = control( t.surface );
    // The tag closed, see-through: over an editor's text, the text shows
    // through it. Held, solid.
    drawer.tag =
        fill( times( t.raised, { .red = 1.0F, .green = 1.0F, .blue = 1.0F, .alpha = 0.45F } ) );
    drawer.tag_pressed = fill( t.pressed );
    drawer.arrow = t.muted_text;
    skin.add_drawer_style( "default", drawer );

    CardStyle card = skin.card_style( "default" );
    card.normal = framed( t.raised, t.border );
    card.pressed = bevelled ? bevel( t.pressed, false ) : boxed( t.pressed, t.border );
    card.title = t.text;
    card.text = t.muted_text;
    card.padding = t.padding;
    skin.add_card_style( "default", card );
    // Chosen (a file widget's card): edged in the accent, and never by its
    // colour alone: a chosen card also shows more lines (its path, its type).
    CardStyle chosen = card;
    chosen.normal = boxed( t.raised, t.accent );
    skin.add_card_style( "chosen", chosen );

    // Code: on a field's ground, the gutter the screen's, the current line a faint
    // band of the text's colour, the guides fainter still.
    CodeStyle code = skin.code_style( "default" );
    code.background = t.code_background.value_or( t.surface );
    code.gutter = t.background;
    code.text = t.text;
    code.line_number = t.muted_text;
    code.current_number = t.text;
    code.current_line =
        times( t.text, { .red = 1.0F, .green = 1.0F, .blue = 1.0F, .alpha = 0.06F } );
    code.indent_guide =
        times( t.text, { .red = 1.0F, .green = 1.0F, .blue = 1.0F, .alpha = 0.10F } );
    code.selection =
        times( t.accent, { .red = 1.0F, .green = 1.0F, .blue = 1.0F, .alpha = 0.35F } );
    code.caret = t.accent;
    code.keyword = t.code_keyword;
    code.type = t.code_type;
    code.string = t.code_string;
    code.number = t.code_number;
    code.comment = t.code_comment;
    if( t.code_ghost ) {
        code.ghost = *t.code_ghost;
    } else {
        code.ghost = t.code_comment;
        code.ghost.alpha *= 0.6F;
    }
    code.preprocessor = t.code_preprocessor;
    code.function = t.code_function;
    code.error = t.danger;
    code.warning = t.code_number;
    code.note = t.accent;
    code.breakpoint = t.danger;
    code.execution_line =
        times( t.code_number, { .red = 1.0F, .green = 1.0F, .blue = 1.0F, .alpha = 0.18F } );
    skin.add_code_style( "default", code );

    // Trees: the chosen row lit as a choice's item is, a held one pressed;
    // "dense" as "default", in a keyboard's smaller rows, with guides.
    TreeStyle tree = skin.tree_style( "default" );
    tree.background = nullptr;
    tree.selected = fill( t.accent );
    tree.pressed = fill( t.pressed );
    tree.text = t.text;
    tree.selected_text = t.accent_text;
    tree.mark = t.muted_text;
    tree.guide = graphics::Color::from_rgba8( 0, 0, 0, 0 );
    tree.row_height = t.touch;
    tree.padding = t.padding;
    tree.spacing = t.spacing;
    skin.add_tree_style( "default", tree );

    TreeStyle dense = tree;
    dense.row_height = std::max( 24.0F, t.touch * 0.5F );
    dense.indent = 12.0F;
    dense.padding = t.spacing;
    dense.spacing = std::max( 2.0F, t.spacing * 0.5F );
    dense.guide = times( t.text, { .red = 1.0F, .green = 1.0F, .blue = 1.0F, .alpha = 0.10F } );
    skin.add_tree_style( "dense", dense );

    // Context menus: a raised card, edged, its lit item pressed; the danger
    // colour for what destroys; "dense" in a keyboard's smaller items.
    MenuStyle menu = skin.menu_style( "default" );
    menu.background = framed( t.raised, t.border );
    menu.highlighted = fill( t.pressed );
    menu.text = t.text;
    menu.muted_text = t.muted_text;
    menu.danger_text = t.danger;
    menu.hint_text = t.muted_text;
    menu.highlighted_text = t.text;
    menu.separator = times( t.text, { .red = 1.0F, .green = 1.0F, .blue = 1.0F, .alpha = 0.10F } );
    menu.item_height = t.touch;
    menu.padding = t.padding;
    menu.spacing = std::max( 24.0F, t.padding * 2.0F );
    skin.add_menu_style( "default", menu );

    MenuStyle dense_menu = menu;
    dense_menu.item_height = std::max( 24.0F, ( t.touch * 0.5F ) + 4.0F );
    dense_menu.title_height = std::max( 20.0F, t.touch * 0.5F );
    dense_menu.separator_height = 5.0F;
    dense_menu.padding = t.spacing;
    dense_menu.minimum_width = 120.0F;
    skin.add_menu_style( "dense", dense_menu );

    WindowStyle window = skin.window_style( "default" );
    window.background = control( t.surface );
    window.title_background = control( t.raised );
    window.close_normal = control( t.raised );
    window.close_hovered = held( t.pressed );
    window.close_pressed = held( t.danger );
    window.title_text = t.text;
    window.close_text = t.text;
    window.modal_overlay = t.shade;
    window.content_insets = { t.padding, t.padding, t.padding, t.padding };
    window.title_height = t.touch;
    window.close_size = t.touch - t.spacing;
    skin.add_window_style( "default", window );
}

TokenRegions token_regions( const graphics::Texture &texture, const TokenArt &art )
{
    const auto cut = [&]( const TokenArt::Piece &p ) {
        return graphics::TextureRegion( texture, p.x, p.y, p.width, p.height );
    };
    return { cut( art.white ),       cut( art.round_fill ),   cut( art.round_line ),
             cut( art.circle_fill ), cut( art.circle_line ),  art.corner,
             cut( art.bevel_top ),   cut( art.bevel_bottom ), art.bevel };
}

} // namespace sq::gui
