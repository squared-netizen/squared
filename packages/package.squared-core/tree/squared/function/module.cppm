// sq.function: passing something to call, the one way: FunctionRef, which
// refers to a function or a lambda for as long as a call lasts, in 16
// bytes, and never owns or allocates.

export module sq.function;

export import :function_ref;
