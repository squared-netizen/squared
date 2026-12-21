# 2. Variables and input

A variable is a named box that holds a value.

```cpp
import std;

int
main()
{
    std::string name;
    std::print("Your name? ");
    std::getline(std::cin, name);

    int age = 0;
    std::print("Your age? ");
    std::cin >> age;

    std::println("Hello {}, next year you will be {}.", name, age + 1);
}
```

- `std::string` holds text. `int` holds a whole number.
- `std::print` prints without ending the line, so the answer goes beside the
  question.
- `std::getline` reads a whole line. `std::cin >>` reads one value.
- Each `{}` in `std::println` is filled with the next value after the text.
- Always give a variable a starting value, as `age = 0` does.

**Try:** ask for two numbers and print their sum.
