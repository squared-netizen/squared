module sq.gui;

import std;

namespace sq::gui
{

Popups *popups_of( Actor &actor ) noexcept
{
    Actor *top = &actor;
    while( top->parent() != nullptr ) {
        top = top->parent();
    }
    auto *root = actor_cast<RootGroup>( top );
    return root != nullptr ? root->popups : nullptr;
}

TextInputHost *text_input_host_of( Actor &actor ) noexcept
{
    Actor *top = &actor;
    while( top->parent() != nullptr ) {
        top = top->parent();
    }
    auto *root = actor_cast<RootGroup>( top );
    return root != nullptr ? root->text_input : nullptr;
}

LayoutClass layout_class_of( const Actor &actor ) noexcept
{
    const Actor *top = &actor;
    while( top->parent() != nullptr ) {
        top = top->parent();
    }
    const auto *root = actor_cast<RootGroup>( top );
    return root != nullptr ? root->layout_class : LayoutClass{};
}

bool focus_visible( const Actor &actor ) noexcept
{
    const Actor *top = &actor;
    while( top->parent() != nullptr ) {
        top = top->parent();
    }
    const auto *root = actor_cast<RootGroup>( top );
    return root != nullptr && root->focus_visible;
}

std::string_view width_class_name( WidthClass width ) noexcept
{
    switch( width ) {
        case WidthClass::compact:
            return "compact";
        case WidthClass::medium:
            return "medium";
        case WidthClass::expanded:
            return "expanded";
    }
    return {};
}

Rectangle root_bounds( const Actor &actor ) noexcept
{
    float x = 0.0F;
    float y = 0.0F;
    for( const Actor *current = &actor; current != nullptr; current = current->parent() ) {
        x += current->x();
        y += current->y();
    }
    return { x, y, actor.width(), actor.height() };
}

} // namespace sq::gui
