module sq.gui;

import sq.graphics;
import std;

namespace sq::gui
{

namespace
{

/// A colour channel's part in the luminance: sRGB undone (WCAG 2's).
[[nodiscard]] float linear( float channel ) noexcept
{
    const float c = std::clamp( channel, 0.0F, 1.0F );
    return c <= 0.04045F ? c / 12.92F : std::pow( ( c + 0.055F ) / 1.055F, 2.4F );
}

[[nodiscard]] float luminance( graphics::Color c ) noexcept
{
    return ( 0.2126F * linear( c.red ) ) + ( 0.7152F * linear( c.green ) ) +
           ( 0.0722F * linear( c.blue ) );
}

/// Whether a node of this type is something to tap.
[[nodiscard]] bool tapped( NodeType type ) noexcept
{
    switch( type ) {
        case NodeType::button:
        case NodeType::check_box:
        case NodeType::choice:
        case NodeType::number_field:
        case NodeType::text_field:
        case NodeType::slider:
        case NodeType::help:
        case NodeType::toggle:
        case NodeType::radio:
        case NodeType::search_bar:
        case NodeType::card:
        case NodeType::swipe_key:
        case NodeType::joystick:
        case NodeType::track_pad:
            return true;
        default:
            return false;
    }
}

/// Where `widget` is in its tree's root's units, and whether it and every
/// parent are shown.
[[nodiscard]] std::pair<Rectangle, bool> placed( const Widget &widget ) noexcept
{
    Rectangle at{ widget.x(), widget.y(), widget.width(), widget.height() };
    bool shown = widget.visible();
    for( const Group *p = widget.parent(); p != nullptr; p = p->parent() ) {
        at.x += p->x();
        at.y += p->y();
        shown = shown && p->visible();
    }
    return { at, shown };
}

/// Whether a scroll pane or a list holds `widget`: its foot may be below.
[[nodiscard]] bool scrolled( const Widget &widget ) noexcept
{
    for( const Group *p = widget.parent(); p != nullptr; p = p->parent() ) {
        if( actor_cast<ScrollPane>( p ) != nullptr || actor_cast<List>( p ) != nullptr ) {
            return true;
        }
    }
    return false;
}

/// Which way `widget` reaches past the screen: 1 sideways, 2 up or down.
[[nodiscard]] unsigned off( const Widget &widget, Size screen ) noexcept
{
    constexpr float forgiven = 0.5F; // a half unit of rounding
    const Rectangle at = placed( widget ).first;
    unsigned out = 0;
    if( at.x < -forgiven || at.x + at.width > screen.width + forgiven ) {
        out |= 1U;
    }
    if( ( at.y < -forgiven || at.y + at.height > screen.height + forgiven ) &&
        !scrolled( widget ) ) {
        out |= 2U;
    }
    return out;
}

/// Whether a widget holding `widget` reaches past the screen the same way.
[[nodiscard]] bool held_off( const Widget &widget, unsigned way, Size screen ) noexcept
{
    for( const Group *p = widget.parent(); p != nullptr; p = p->parent() ) {
        if( const auto *holder = actor_cast<Widget>( p );
            holder != nullptr && ( off( *holder, screen ) & way ) != 0U ) {
            return true;
        }
    }
    return false;
}

/// How a node is named in a finding: its type, and its words if it has any.
[[nodiscard]] std::string named( const Layout &layout, const LayoutNode &node )
{
    std::string out( node_type_name( node.type ) );
    const std::string_view words = layout.text( node.text );
    if( !words.empty() ) {
        out += " \"" + std::string( words ) + "\"";
    }
    return out;
}

void pair( std::vector<AuditFinding> &out, std::string_view what, graphics::Color text,
           graphics::Color ground )
{
    const float ratio = contrast_ratio( text, ground );
    if( ratio < minimum_contrast ) {
        out.push_back( { .kind = AuditKind::low_contrast,
                         .node = AuditFinding::no_node,
                         .at = {},
                         .what = std::format( "{} is {:.1f}:1; {:.1f}:1 is the least", what, ratio,
                                              minimum_contrast ) } );
    }
}

} // namespace

float contrast_ratio( graphics::Color a, graphics::Color b ) noexcept
{
    const float la = luminance( a );
    const float lb = luminance( b );
    return ( std::max( la, lb ) + 0.05F ) / ( std::min( la, lb ) + 0.05F );
}

std::vector<AuditFinding> audit_skin( const Skin &skin )
{
    std::vector<AuditFinding> out;
    pair( out, "text on the surface", skin.text, skin.surface );
    pair( out, "muted text on the surface", skin.muted_text, skin.surface );
    const LabelStyle &label = skin.label_style( "default" );
    if( label.text ) {
        pair( out, "a label's text on the surface", *label.text, skin.surface );
    }
    if( label.muted_text ) {
        pair( out, "a label's muted text on the surface", *label.muted_text, skin.surface );
    }
    pair( out, "a button's text on the control colour", skin.button_style( "default" ).text,
          skin.control );
    pair( out, "a text field's text on the control colour", skin.text_field_style( "default" ).text,
          skin.control );
    return out;
}

std::vector<AuditFinding> audit( const Layout &layout, std::span<Widget *const> widgets,
                                 const Skin &skin, Size screen, LayoutClass classes )
{
    std::vector<AuditFinding> out;
    const auto nodes = layout.nodes();
    const float least = skin.minimum_touch_size - 0.5F; // a half unit of rounding forgiven
    const bool thumbs = layout.kind() == LayoutKind::screen &&
                        classes.width == WidthClass::compact && screen.height > screen.width;
    for( std::size_t i = 0; i < nodes.size() && i < widgets.size(); ++i ) {
        const Widget *widget = widgets[i];
        const LayoutNode &node = nodes[i];
        if( widget == nullptr ) {
            continue;
        }
        const auto [at, shown] = placed( *widget );
        if( !shown ) {
            continue;
        }
        if( const unsigned way = off( *widget, screen );
            way != 0U && !held_off( *widget, way, screen ) ) {
            out.push_back( { .kind = AuditKind::off_screen,
                             .node = i,
                             .at = at,
                             .what = std::format(
                                 "the {} reaches past the screen's {}: it is {:.0f} "
                                 "by {:.0f} at {:.0f}, {:.0f} on a {:.0f} by {:.0f} "
                                 "screen",
                                 named( layout, node ), ( way & 1U ) != 0U ? "side" : "top or foot",
                                 at.width, at.height, at.x, at.y, screen.width, screen.height ) } );
        }
        if( !tapped( node.type ) ) {
            continue;
        }
        if( at.width < least || at.height < least ) {
            out.push_back( { .kind = AuditKind::small_target,
                             .node = i,
                             .at = at,
                             .what = std::format( "the {} is {:.0f} by {:.0f}; {:.0f} is the least",
                                                  named( layout, node ), at.width, at.height,
                                                  skin.minimum_touch_size ) } );
        }
        const TapKind kind = read_tap( layout.text( node.tap ) ).kind;
        const bool exit = kind == TapKind::back || kind == TapKind::close || kind == TapKind::quit;
        if( thumbs && exit && at.y + ( at.height * 0.5F ) < screen.height / 3.0F ) {
            out.push_back( { .kind = AuditKind::exit_out_of_reach,
                             .node = i,
                             .at = at,
                             .what = std::format( "the {} is in the top third, out of a thumb's "
                                                  "reach: exits go at the bottom",
                                                  named( layout, node ) ) } );
        }
    }
    return out;
}

std::vector<AuditFinding> audit_layout( const Layout &layout, const Skin &skin, Painter &painter,
                                        Size screen, LayoutClass classes )
{
    // Laid out as on a window of these classes: the scope is what
    // layout_class_of reads at the top of the tree (LayoutView's way).
    detail::ClassScope scope;
    scope.layout_class = classes;
    Table &root = static_cast<Table &>( scope.add_actor( std::make_unique<Table>() ) );
    std::vector<Widget *> made( layout.nodes().size(), nullptr );
    LayoutHooks hooks;
    hooks.context = &made;
    hooks.made = []( void *context, const Layout & /*layout*/, std::size_t node,
                     Widget &widget ) noexcept {
        auto &all = *static_cast<std::vector<Widget *> *>( context );
        if( node < all.size() ) {
            all[node] = &widget;
        }
    };
    // An app's own widgets (custom nodes) are not built here: an empty place
    // in each, with its cell's keys, so the rest lays out as it would.
    hooks.custom = []( void * /*context*/, std::string_view /*name*/ ) -> std::unique_ptr<Widget> {
        return std::make_unique<Space>();
    };
    if( !instantiate( layout, root, skin, hooks ).ok() ) {
        return {};
    }
    root.set_bounds( 0.0F, 0.0F, screen.width, screen.height );
    root.invalidate_layout();
    root.validate_layout( painter, skin );
    return audit( layout, made, skin, screen, classes );
}

} // namespace sq::gui
