# 4. Functions

A function is a named piece of code you can use again.

```cpp
import std;

int
square(int n)
{
    return n * n;
}

int
main()
{
    std::println("{}", square(4));
    std::println("{}", square(9));
}
```

- `int square(int n)` reads: takes an `int` called `n`, gives back an `int`.
  The return type, `int`, sits on its own line, so every function's name
  starts at the left edge.
- A function must be written before the code that uses it.

**Try:** write `bool is_even(int n)` and use it in lesson 3's loop.
