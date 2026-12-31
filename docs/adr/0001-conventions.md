# ADR 0001: language standard and engine conventions

Status: accepted (draft stage, revisit freely before M2).

## Decision

- **Language:** C++23. Compilers: MSVC 19.40+, GCC 14+, Clang 18+ (with libc++; Clang 18 with libstdc++ lacks `std::expected`, so use Clang 19+ there).
- **Errors:** recoverable failures are returned as `std::expected<T, Error>` (`brezel::Result<T>`). Engine code does not throw. Exceptions are *not* disabled at the compiler level, because the standard library can throw (`std::format`, allocation) and disabling them makes that undefined on some toolchains; the rule is a code-review rule, not a compiler switch.
- **Assertions:** `BREZEL_VERIFY` is always on, `BREZEL_ASSERT` only in debug builds. Both log and abort.
- **Long-lived references** to engine objects are generational handles, not pointers.
- **Coordinate system:** right-handed, Y up, metres, reverse-Z depth, column-major matrices.
- **Naming:** `snake_case` for functions, variables and files; `PascalCase` for types; `kPascalCase` for constants; `brezel::` namespace; headers under `include/brezel/<module>/`.
- **Warnings:** `/W4` or `-Wall -Wextra -Wpedantic -Wshadow -Wconversion`, as errors.
- **Licence:** MIT.

## Consequences

The licence was chosen to unblock the repository and is the easiest decision to change early; relicensing gets harder once outside contributions arrive.
