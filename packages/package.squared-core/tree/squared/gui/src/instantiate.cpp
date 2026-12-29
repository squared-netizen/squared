module sq.gui;

import std;

namespace sq::gui
{

namespace
{

/// A custom widget nothing made: a panel with its name, quietly, at the top left.
[[nodiscard]] std::unique_ptr<Widget> placeholder( std::string_view name )
{
    auto box = std::make_unique<Stack>();
    static_cast<void>( box->add( std::make_unique<Panel>( "default" ) ) );
    auto margin = std::make_unique<MarginContainer>(
        Insets{ .left = 6.0F, .top = 4.0F, .right = 6.0F, .bottom = 4.0F } );
    auto label = std::make_unique<Label>( std::string( name ) + " (custom)" );
    label->set_muted( true );
    label->set_overflow( TextOverflow::ellipsis );
    static_cast<void>( margin->set_content( std::move( label ) ) );
    static_cast<void>( box->add( std::move( margin ) ) );
    return box;
}

/// A custom widget nothing made, as a stack's layer over others (a game's
/// overlay, filling the screen): its name and its outline only, and no touch
/// of its own, so the layers under it show and their nodes are picked.
class OverlayPlaceholder final : public Widget
{
    public:
        explicit OverlayPlaceholder( std::string_view name )
        {
            auto margin = std::make_unique<MarginContainer>(
                Insets{ .left = 6.0F, .top = 4.0F, .right = 6.0F, .bottom = 4.0F } );
            auto label = std::make_unique<Label>( std::string( name ) + " (custom, over)" );
            label->set_muted( true );
            label->set_overflow( TextOverflow::ellipsis );
            static_cast<void>( margin->set_content( std::move( label ) ) );
            margin_ = &static_cast<MarginContainer &>( add_actor( std::move( margin ) ) );
        }
        [[nodiscard]] Size preferred_size( Painter &painter, const Skin &skin ) const override
        {
            return margin_->preferred_size( painter, skin );
        }
        void layout( Painter &painter, const Skin &skin ) override
        {
            const Size label = margin_->preferred_size( painter, skin );
            margin_->set_bounds( 0.0F, 0.0F, std::min( width(), label.width ), label.height );
            margin_->validate_layout( painter, skin );
        }
        void paint( Painter &painter, const Skin &skin, float x, float y ) const override
        {
            graphics::Color edge = skin.accent;
            edge.alpha *= 0.35F;
            painter.stroke_rectangle( { x, y, width(), height() }, edge, 1.0F );
        }
        [[nodiscard]] Actor *hit( float, float, bool ) noexcept override { return nullptr; }

    private:
        MarginContainer *margin_ = nullptr;
};

} // namespace

namespace
{

/// A button's tap: the hook, and its line, copied (the layout may be gone).
struct TapCall
{
        void ( *tapped )( void *context, std::string_view line ) noexcept;
        void *context;
        std::string line;

        void operator()() const { tapped( context, line ); }
};

/// One instantiation: the layout, where widgets come from, and the first
/// thing that built short.
class Builder final
{
    public:
        Builder( const Layout &layout, const Skin &skin, const LayoutHooks &hooks ) noexcept
            : layout_( layout )
            , nodes_( layout.nodes() )
            , skin_( skin )
            , hooks_( hooks )
        {}

        /// The node after the one at `at` and everything inside it.
        [[nodiscard]] std::size_t after( std::size_t at ) const noexcept
        {
            return at + 1 + nodes_[at].inside;
        }

        /// Each node directly inside [first, end) into `table`, in its cell.
        void fill_table( Table &table, std::size_t first, std::size_t end )
        {
            for( std::size_t at = first; at < end; at = after( at ) ) {
                const LayoutNode &node = nodes_[at];
                if( node.new_row ) {
                    table.row();
                }
                Cell &cell = table.add( make( at ) );
                place( cell, node );
                classes( cell, at );
            }
        }

        /// The node's class rules (`"when"`), each a look of the cell's own:
        /// its keys, the rule's over them.
        void classes( Cell &cell, std::size_t at )
        {
            const std::span<const ClassRule> rules = layout_.rules();
            const auto first =
                std::ranges::lower_bound( rules, at, std::less<>{}, []( const ClassRule &r ) {
                    return std::size_t{ r.node };
                } );
            for( auto rule = first; rule != rules.end() && rule->node == at; ++rule ) {
                CellLook look = cell.look( rule->width );
                if( rule->sets( RuleKey::grow_x ) ) {
                    look.grow_x = rule->grow_x ? 1.0F : 0.0F;
                }
                if( rule->sets( RuleKey::grow_y ) ) {
                    look.grow_y = rule->grow_y ? 1.0F : 0.0F;
                }
                if( rule->sets( RuleKey::fill_x ) ) {
                    look.fill_x = rule->fill_x;
                }
                if( rule->sets( RuleKey::fill_y ) ) {
                    look.fill_y = rule->fill_y;
                }
                if( rule->sets( RuleKey::pad ) ) {
                    look.padding = { rule->pad, rule->pad, rule->pad, rule->pad };
                }
                if( rule->sets( RuleKey::align ) ) {
                    look.horizontal = rule->align_x;
                    look.vertical = rule->align_y;
                }
                if( rule->sets( RuleKey::hidden ) ) {
                    look.hidden = rule->hidden;
                }
                cell.when( rule->width, look );
            }
        }

        [[nodiscard]] LayoutCheck result() const noexcept { return short_; }

    private:
        static void place( Cell &cell, const LayoutNode &node ) noexcept
        {
            if( node.grow_x ) {
                cell.grow_x();
            }
            if( node.grow_y ) {
                cell.grow_y();
            }
            if( node.fill_x ) {
                cell.fill_x();
            }
            if( node.fill_y ) {
                cell.fill_y();
            }
            if( node.pad >= 0.0F ) {
                cell.pad( node.pad );
            }
            if( node.span > 1 ) {
                cell.column_span( node.span );
            }
            cell.align( node.align_x, node.align_y );
        }

        void built_short( LayoutProblem problem, std::size_t at ) noexcept
        {
            if( short_.ok() ) {
                short_ = { problem, static_cast<std::uint16_t>( at ) };
            }
        }

        /// A node's number `which`, or `otherwise` when it has none of its own.
        [[nodiscard]] float number( const LayoutNode &node, std::size_t which,
                                    float otherwise ) const
        {
            if( !node.has_numbers ) {
                return otherwise;
            }
            return layout_.numbers()[std::size_t{ node.numbers } + which];
        }

        [[nodiscard]] std::unique_ptr<Widget> make( std::size_t at )
        {
            const LayoutNode &node = nodes_[at];
            std::unique_ptr<Widget> made = make_widget( node, at );
            if( const std::string_view tip = layout_.extra( at, NodeKey::tooltip ); !tip.empty() ) {
                made->set_tooltip( std::string( tip ) );
            }
            // A list's bind is the list it shows: the list is `listed` instead.
            if( node.bind.id != 0 && node.type != NodeType::list && hooks_.bound != nullptr ) {
                hooks_.bound( hooks_.context, layout_, node, *made );
            }
            if( hooks_.made != nullptr ) {
                hooks_.made( hooks_.context, layout_, at, *made );
            }
            return made;
        }

        [[nodiscard]] std::unique_ptr<Widget> make_widget( const LayoutNode &node, std::size_t at )
        {
            const std::string text( layout_.text( node.text ) );
            const std::string style( layout_.text( node.style ) );
            const std::size_t end = after( at );
            switch( node.type ) {
                case NodeType::label: {
                    auto label = std::make_unique<Label>( text );
                    if( !style.empty() ) {
                        label->set_style( style );
                    }
                    return label;
                }
                case NodeType::button: {
                    auto button = std::make_unique<Button>( text );
                    if( !style.empty() ) {
                        button->set_style( style );
                    }
                    if( node.tap != 0 ) {
                        button->set_on_click( tap_of( layout_.text( node.tap ), node.row_uid ) );
                    }
                    if( node.icon != 0 && hooks_.icon != nullptr ) {
                        if( DrawablePtr icon =
                                hooks_.icon( hooks_.context, layout_.text( node.icon ) ) ) {
                            button->set_icon( std::move( icon ) );
                        } else {
                            built_short( LayoutProblem::unknown_icon, at );
                        }
                    }
                    return button;
                }
                case NodeType::check_box: {
                    auto box = std::make_unique<CheckBox>( text );
                    if( !style.empty() ) {
                        box->set_check_style( style );
                    }
                    return box;
                }
                case NodeType::text_field: {
                    auto field = std::make_unique<TextField>( text );
                    if( !style.empty() ) {
                        field->set_style( style );
                    }
                    return field;
                }
                case NodeType::slider: {
                    const float minimum = number( node, 0, 0.0F );
                    const float maximum = number( node, 1, 1.0F );
                    auto slider = std::make_unique<Slider>( minimum, maximum, minimum );
                    if( const float step = number( node, 2, 0.0F ); step > 0.0F ) {
                        slider->set_step( step );
                    }
                    if( !style.empty() ) {
                        slider->set_style( style );
                    }
                    return slider;
                }
                case NodeType::progress_bar: {
                    const float minimum = number( node, 0, 0.0F );
                    const float maximum = number( node, 1, 1.0F );
                    auto bar = std::make_unique<ProgressBar>( minimum, maximum, minimum );
                    if( !style.empty() ) {
                        bar->set_style( style );
                    }
                    return bar;
                }
                case NodeType::image: {
                    DrawablePtr drawable = skin_.drawable( text );
                    if( !drawable ) {
                        built_short( LayoutProblem::unknown_drawable, at );
                    }
                    return std::make_unique<Image>( std::move( drawable ) );
                }
                case NodeType::separator: {
                    Direction runs = Direction::horizontal;
                    if( node.vertical ) {
                        runs = Direction::vertical;
                    }
                    return std::make_unique<Separator>( runs );
                }
                case NodeType::table: {
                    auto table = std::make_unique<Table>();
                    fill_table( *table, at + 1, end );
                    return table;
                }
                case NodeType::scroll: {
                    auto scroll = std::make_unique<ScrollPane>();
                    if( node.inside != 0 ) {
                        scroll->set_content( make( at + 1 ) ); // check(): one at most
                    }
                    return scroll;
                }
                case NodeType::stack: {
                    auto stack = std::make_unique<Stack>();
                    for( std::size_t inner = at + 1; inner < end; inner = after( inner ) ) {
                        // A layer over others: a custom one nothing makes
                        // shows see-through (OverlayPlaceholder).
                        over_layer_ = inner != at + 1 ? inner : no_node;
                        stack->add( make( inner ) );
                    }
                    over_layer_ = no_node;
                    return stack;
                }
                case NodeType::flow: {
                    auto flow = std::make_unique<Flow>( node.vertical ? Flow::Direction::column
                                                                      : Flow::Direction::row );
                    for( std::size_t inner = at + 1; inner < end; inner = after( inner ) ) {
                        static_cast<void>( flow->add( make( inner ) ) );
                    }
                    return flow;
                }
                case NodeType::tabs: {
                    // Its pages in order, each titled by its line of the items (check(): as many).
                    auto tabs = std::make_unique<TabbedPane>();
                    if( !style.empty() ) {
                        tabs->set_style( style );
                    }
                    std::string_view rest = text;
                    for( std::size_t inner = at + 1; inner < end; inner = after( inner ) ) {
                        const std::size_t line = std::min( rest.find( '\n' ), rest.size() );
                        static_cast<void>(
                            tabs->add_tab( std::string( rest.substr( 0, line ) ), make( inner ) ) );
                        rest.remove_prefix( std::min( line + 1, rest.size() ) );
                    }
                    return tabs;
                }
                case NodeType::drawer: {
                    auto drawer = std::make_unique<Drawer>(
                        node.align_x == Alignment::end ? Drawer::Edge::right : Drawer::Edge::left );
                    if( !style.empty() ) {
                        drawer->set_style( style );
                    }
                    if( node.inside != 0 ) {
                        static_cast<void>( drawer->set_content( make( at + 1 ) ) ); // one at most
                    }
                    return drawer;
                }
                case NodeType::list: {
                    // Its row is built later, once for each row on screen.
                    auto list = std::make_unique<List>( layout_, at + 1, hooks_ );
                    if( hooks_.listed != nullptr ) {
                        hooks_.listed( hooks_.context, layout_, node, *list );
                    }
                    return list;
                }
                case NodeType::space:
                    return std::make_unique<Space>( hooks_.space );
                case NodeType::help: {
                    auto help = std::make_unique<HelpMarker>( text );
                    if( !style.empty() ) {
                        help->set_style( style );
                    }
                    return help;
                }
                case NodeType::number_field: {
                    // Without numbers of its own: 0 to 100, no step.
                    const double minimum = number( node, 0, 0.0F );
                    const double maximum = number( node, 1, 100.0F );
                    auto field = std::make_unique<NumberField>( minimum, maximum, minimum );
                    if( const float step = number( node, 2, 0.0F ); step > 0.0F ) {
                        field->set_step( step );
                    }
                    if( !style.empty() ) {
                        field->set_style( style );
                    }
                    return field;
                }
                case NodeType::choice: {
                    std::vector<std::string> items;
                    for( std::string_view rest = text; !rest.empty(); ) {
                        const std::size_t line = std::min( rest.find( '\n' ), rest.size() );
                        items.emplace_back( rest.substr( 0, line ) );
                        rest.remove_prefix( std::min( line + 1, rest.size() ) );
                    }
                    auto choice = std::make_unique<Choice>( std::move( items ) );
                    if( !style.empty() ) {
                        choice->set_style( style );
                    }
                    return choice;
                }
                case NodeType::custom:
                    break;
            }
            std::unique_ptr<Widget> custom;
            if( hooks_.custom != nullptr ) {
                custom = hooks_.custom( hooks_.context, text );
            }
            if( !custom ) {
                // Nothing here makes it (the GUI editor has none of an app's
                // hooks): a box in its place, its name in it, taking the
                // room the layout gives it, so what is around it sits where
                // the app shows it (docs/plans/search-and-files.md, Sprint 5).
                built_short( LayoutProblem::unknown_custom, at );
                if( at == over_layer_ ) {
                    custom = std::make_unique<OverlayPlaceholder>( text );
                } else {
                    custom = placeholder( text );
                }
            }
            return custom;
        }

        /// What a button does when tapped: its line, kept in the button. A
        /// telegram taking a row's uid goes to `tapped_row` when there is one.
        [[nodiscard]] Button::Callback tap_of( std::string_view line, bool row_uid ) const
        {
            auto *tapped = hooks_.tapped;
            if( row_uid && hooks_.tapped_row != nullptr ) {
                tapped = hooks_.tapped_row;
            }
            if( tapped == nullptr ) {
                return {};
            }
            return TapCall{ tapped, hooks_.context, std::string( line ) };
        }

        const Layout &layout_;
        std::span<const LayoutNode> nodes_;
        const Skin &skin_;
        const LayoutHooks &hooks_;
        LayoutCheck short_{};
        static constexpr std::size_t no_node = static_cast<std::size_t>( -1 );
        std::size_t over_layer_ = no_node; ///< the stack layer being made, when over another
};

} // namespace

LayoutCheck instantiate( const Layout &layout, Table &root, const Skin &skin,
                         const LayoutHooks &hooks )
{
    if( const LayoutCheck checked = check( layout ); !checked.ok() ) {
        return checked;
    }
    Builder builder( layout, skin, hooks );
    builder.fill_table( root, 0, layout.nodes().size() );
    return builder.result();
}

namespace detail
{

LayoutCheck build_row( const Layout &row, Table &into, const Skin &skin, const LayoutHooks &hooks )
{
    Builder builder( row, skin, hooks );
    builder.fill_table( into, 0, row.nodes().size() );
    return builder.result();
}

} // namespace detail

} // namespace sq::gui
