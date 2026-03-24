Another important aspect of using pointers is that it can prevent compiler optimizations due to Pointer
Aliasing. This is because, while it may be obvious to the user, at compile time, the compiler cannot
guarantee that two pointer variables in the code will never point to the same memory address. Under
those theoretical possible cases of pointer aliasing, some compiler optimizations would change the
outcome of code; hence, those optimizations are disabled. For instance, the following code would

CPU pinning, or processor affinity, is the practice of binding a specific software process, thread, or virtual machine (VM) to a dedicated CPU core or set of cores. This prevents the operating system's scheduler from moving the task between cores, resulting in improved cache performance, reduced latency, and more deterministic execution

noexcept allow compiler optimization by removing some exception safety code, and for some class allows move constructor

Adding [[nodiscard]] just at the time of declaration is enough to make the compiler warn you if the return value is not used

Adding const to the function declaration is enough to make the function const

Adding const allow various optimization, even if value is decided at the runtime [need to look into this in detail]