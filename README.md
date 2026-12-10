# VelyraAppFramework
## Build Status:
- ** Ubuntu (GCC)**: ![Ubuntu Build](https://github.com/VelyraEngine/VelyraAppFramework/actions/workflows/ubuntu.yml/badge.svg?branch=main)
- ** Windows (MSVC)**: ![Windows Build](https://github.com/VelyraEngine/VelyraAppFramework/actions/workflows/windows.yml/badge.svg?branch=main)

Small application framework to quickly build Apps with ImGui

## Versioning
Releases are immutable git tags `vA.B.C`. Apps fetch a tag, never a branch, and a published tag is never moved.

| Bump  | When                                                                                   | Example                                                   |
|-------|----------------------------------------------------------------------------------------|-----------------------------------------------------------|
| **A** | Compatibility can no longer be guaranteed: an app may fail to compile or behave differently | Removing or renaming a function, changing what a setting means |
| **B** | Something is added to the API, every existing app still compiles and behaves the same      | A new widget, a new field in a description struct          |
| **C** | Only internal changes and bug fixes, the API stays the same                                 | A faster layout calculation, a fixed crash                 |

Bumping one digit resets the digits after it: `v0.4.3` → `v0.5.0` → `v1.0.0`.

**Compatibility** means both source and behaviour. ABI does not count, apps always build the framework from source.
- A behaviour change without an API change is an **A** bump, unless no app can rely on the old behaviour.
- In C++ an addition can break apps. An addition is only a **B** bump when it is:
  - appended at the end of a struct, so designated and positional initializers still compile;
  - given a default value, or not pure virtual when added to an interface apps implement;
  - not a new value of an enum that apps `switch` over (check the apps before releasing).
- While A is `0`, the rules are the same: the first incompatible change releases `v1.0.0`.
