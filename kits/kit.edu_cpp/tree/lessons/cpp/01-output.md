# 1. Output

```cpp
import std;

int
main()
{
    std::println("Hello, world!");
    return 0;
}
```

- `import std;` borrows C++'s standard library, which prints and reads text.
- `main` is where every program starts. Its return type, `int`, sits on the
  line above its name.
- `std::println(...)` prints a line of text on the screen.
- `return 0;` tells the system the program finished without trouble.

**Try:** print three lines. Then delete a `;` and read the error.
