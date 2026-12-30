// sq.function: passing something to call, one way for each need, 16 bytes
// both: FunctionRef refers to a function or a lambda for as long as a call
// lasts, and never owns or allocates; Callback holds one to call later.

export module sq.function;

export import :function_ref;
export import :callback;
