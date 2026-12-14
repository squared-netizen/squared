// dap_test's program: built with debug information and no optimisation,
// so its lines and locals are as written. dap_test finds its breakpoint
// by the "stop here" comment, not by a line number.

namespace
{

int add( int a, int b )
{
    int sum = a + b; // stop here
    return sum;
}

} // namespace

int main()
{
    const int x = 3;
    const int y = add( x, 4 );
    return y == 7 ? 0 : 1;
}
