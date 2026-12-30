# Something to call

```cpp
import sq.function;
```

Two types, 16 bytes each. Which one depends on when it is called.

| It is called | Take | It holds |
|---|---|---|
| during the call it is passed to (a visitor, a painter's extra) | `sq::FunctionRef<R( Args... )>` | nothing: it refers to the lambda |
| later (a button's tap, a menu's row, a command) | `sq::Callback<R( Args... )>` | the lambda |

## `Callback`

```cpp
button.set_on_click( [this] { save(); } );
button.set_on_click( [this, name] { open( name ); } );
choice.set_on_change( sq::bind_front<&Screen::chosen>( this ) ); // calls this->chosen( choice, index )
button.set_on_click( {} );                                       // none
```

Keep one as you would a number:

```cpp
class Row
{
        sq::Callback<void( std::string_view path )> opened_;
        void tapped() { if( opened_ ) { opened_( path_ ); } }
};
```

- **What a lambda captures is held in place when it is at most a pointer's
  size**: `[this]`, `[&list]`, `[index]`. That never allocates. More (a
  string, `this` and an index) is one allocation, as the callback is made.
  Calling, copying and moving one never allocate.
- **Copies share what is held**, so it is called as const: a `mutable`
  lambda does not compile. Keep what changes in the object it points to.
- **What it holds lives until the call returns**, though the call replaces
  the callback or destroys the widget it is in. A tap may rebuild its screen.
  `this` is another matter: a pointer captured is only a pointer, so after
  the call has destroyed its own screen, touch only what was captured.
- `sq::bind_front<&Class::member>( this )` names a member instead of a lambda
  that only passes its arguments on. A function that takes the pointer first
  works too.

## `FunctionRef`

```cpp
void each_row( sq::FunctionRef<void( Row & )> visit );
each_row( [&]( Row &row ) { total += row.height(); } );
```

It refers to the lambda written in the call, which lives until the call
returns. Never keep one.
