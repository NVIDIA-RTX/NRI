---
name: nri-coding-standard
description: Implement or modify NRI C/C++ using its source layout, validation boundary, backend patterns, low-overhead rules, CMake conventions, and verification requirements.
---

# NRI Coding Standard

Apply these rules to changes under `Include`, `Source`, CMake, and build scripts. Explicit user instructions take precedence.

## General

- Preserve CRLF and C++17 compatibility.
- Follow the repository `.clang-format` defaults where consistent with the rules below: 4 spaces, no tabs, attached braces, left pointer/reference alignment, unlimited columns, preserved include blocks, and case-sensitive include sorting.
- Use `const` for read-only pointers/references and compile-time constants. Omit top-level `const` on runtime values unless required by an API or type contract.
- Keep consecutive declarations together, including initialized declarations, unless they form two or more clear logical groups. Unrelated declarations alone do not justify a split.
- Separate logical blocks with an empty line. Keep declarations adjacent to the following control flow block when used only there; separate shared locals from the first block that uses them.
- Leave an empty line before `return`, `if`, `for`, `while`, and `switch`, except between a block-specific declaration and its control flow statement or within structure population.
- Keep structure initialization and field assignments, including conditional assignments, together. Place independent locals before this block, separated by an empty line; preserve evaluation order and lifetimes.
- Separate a completed standalone call from a following declaration or control flow statement with an empty line. Consecutive calls may stay together. Never separate a control statement from its body.
- Keep compound conditions on one line when shorter than 180 characters, including indentation. At 180 characters or more, split into logical groups with leading `&&`/`||` and a 4-space continuation indent. Preserve manual grouping in multiline conditions. Keep `NRI_RETURN_ON_FAILURE(...)` invocations on one line regardless of length.
- Parenthesize compound conditions used by the conditional (`?:`) operator, for example: `(isEnabled && value != 0) ? enabled : disabled`.
- Parenthesize arithmetic subexpressions used as comparison operands in compound conditions, for example: `offsetA < (offsetB + numB) && offsetB < (offsetA + numA)`.
- Use existing NRI macros and patterns.
- Avoid unnecessary compile-time availability guards. NRI always uses the latest Agility SDK when Agility support is enabled.
- Preserve the public C/C++ facade: `NriStruct`, `NriEnum`, `NriBits`, `NriRef`, `NriPtr`, `NriNamespaceBegin/End`, `NriOptional`, `NriOut`, and `NRI_CALL`.

## Comments

Keep comments brief: explain non-obvious intent, constraints, or invariants; omit restatements of the code. Short labels may separate logical blocks.

Start the text after `// TODO:` with a lowercase letter unless the first word has fixed capitalization, such as an acronym or a code identifier. In comment prose, put macro names, function names, and filenames in double quotes. Keep code examples valid as written.

Treat consecutive `//` lines as one comment block. Use normal sentence punctuation, but omit the final period of the block.

### Public API comments

Start backend-specific notes with `GAPI: note`, using the NRI backend name. Group backends with the same behavior using a slash. When comparing backends, put D3D11 and WGPU after the others, for example `D3D12/VK: map persistently, D3D11: maps on demand`.

## Source Organization

- Keep declarations and entity layout in `.h`, non-trivial method bodies in the corresponding `.hpp`, and `Impl*.cpp` focused on interface wiring, dispatch, and short entry points.
- Implementation structs: own inline operators first (preserving their order), then named inline helpers, then inline constructors/destructors; followed by non-inline constructors/destructors, own methods, base override groups, and the NRI group. Sort ordinary methods by ascending written return-type length, group obvious overloads, and preserve remaining equal-length order.
- Group implemented base overrides and NRI entry points under `// BaseName` and `// NRI` labels; keep inline overrides in their groups. Sort within each group and feature guard. Use single-line labels without separator banners or empty sections.
- Explicitly mark every in-class function definition `inline`, including constructors, destructors, operators, and overrides.
- Prefer implicit destructors when no cleanup or explicit destruction contract is needed. Use `= default` for destructors required for virtual dispatch or access control; check ownership and move/copy use before removing an explicit destructor.
- Match out-of-line definition order in the corresponding `.hpp` to the header. Preserve helper dependencies, feature guards, and macro scope.
- Use separate `private:` sections for private functions and data when both exist.
- Order instance data by descending storage size, accounting for alignment to minimize padding and total `sizeof`. Preserve layout contracts and initialization/destruction dependencies; verify sizes before and after.
- Mark debugger layout fields with `// .natvis` at the end of their declaration line. Keep them first in Validation data storage, preserve shared debug-signature slots, and keep `nri.natvis` offsets in sync. Document required last-member placement with "must be last", specifying declaration or destruction order.
- Apply member ordering only to implementation types under `Source`; do not change public NRI API headers or function-table layouts.
- Functions needing neither class state nor a member/interface contract are file-local helpers near the top of the file. Add `inline` only to clear candidates, such as small conversion functions or trivial value helpers; keep large functions, such as `UpdateAdaptersVK`, `static` without `inline`.
- Do not add `inline` to callbacks.
- All NRI API implementations must use `NRI_INLINE` so they can be inlined into the real bodies exposed through NRI interfaces, regardless of function size. Backend implementations called by wrappers in `Impl*.cpp` keep their GAPI suffixes. The ordinary `inline` rules for helpers and callbacks do not apply to `NRI_INLINE`.
- Wrapper-interface entry points defined directly in `Impl*.cpp` also keep GAPI suffixes to match the corresponding wrapper API function-table members; keep them file-local with `static` and `NRI_CALL`.
- Omit redundant GAPI suffixes from ordinary file-local helpers in single-GAPI files.
- Keep GAPI suffixes in `Creation.cpp` and other multi-GAPI files where they disambiguate backend-specific helpers.
- Keep one-off helpers local. Put genuinely reused backend-independent logic in the relevant Shared header or codec namespace.
- Put backend-wide constants and declarations in the corresponding `Shared*.h`.
- Keep implementation-entity data members private. Put private helpers before storage and preserve lock, lifetime, destructor-order, and debugger comments.
- Do not expand public mutable implementation state.
- In enum switches, use `default`; do not add `case <Enum>::MAX_NUM`.

## Temporary Storage and Performance

- Use `Scratch<T>` with `NRI_ALLOCATE_SCRATCH` for variable-sized temporary arrays.
- Explicitly initialize native structures allocated in scratch memory.
- Use stack arrays for small fixed-size storage and persistent containers for persistent state.
- Zero-sized scratch allocations are valid; do not allocate dummy elements unless code indexes them.
- Ensure pointers stored in native structures outlive the native call. Be careful when copying pointer-bearing aggregates.
- Preserve NRI's low-overhead model. Do not add hidden barriers, synchronization, ownership, allocation, caching, or high-level management unless requested.

## Validation Boundary

- Public-input validation belongs in `Source/Validation`, not D3D11, D3D12, Vulkan, WGPU, or NONE.
- Use `NRI_RETURN_ON_FAILURE` to reject invalid public inputs in Validation.
- Group consecutive `NRI_RETURN_ON_FAILURE` checks using already available data. Separate groups when new declarations or computations prepare data for further checks; preserve dependency order and conditional scope.
- Validation may check required pointers, NRI-specific object relationships, simple ranges, counts, alignment, and advertised capability limits.
- Leave device ownership and cross-device use checks to GAPI validation; never compare object devices or add ownership diagnostics in Validation.
- Null-check before casting or dereferencing validation wrappers; unwrap `*Val` objects consistently.
- Update validation bookkeeping only after backend success or provide rollback.
- Validation enforces the NRI usage contract. Do not duplicate complex GAPI-specific checks or state tracking handled by native debug or validation layers.
- Backends may assume validated descriptors. Use debug-only `NRI_CHECK` for critical internal assumptions, impossible states, unsupported native paths, or defensive crash checks.
- Cover new NRI functionality in Validation.

## Backend and API Patterns

- Keep `Impl*.cpp` function-table wrappers file-local and limited to casting and delegation.
- Preserve `CreateImplementation<T>`: allocate, call `Create`, destroy and null on failure, cast on success.
- Use `NRI_RETURN_ON_BAD_HRESULT`, `NRI_RETURN_ON_BAD_VKRESULT`, and existing native-result macros.
- Follow existing tables and helpers for formats, descriptors, barriers, pipelines, and conversions.
- Prefer extending conversion tables and `NRI_VALIDATE_ARRAY*` coverage over parallel switch logic.
- Public API changes must align the public table, `DeviceBase::FillFunctionTable`, Validation, every supported backend, Creation/export glue, `nriGetInterface`, support flags, and capabilities.
- Enum changes must update mapping arrays, validation ranges, native conversions, and `NRI_VALIDATE_ARRAY*` assertions together.
- NRI v181 is work in progress: recompilation and ABI/layout/enum-number changes are acceptable unless the user says otherwise. Preserve the C/C++ facade and public semantics.

## D3D12

- Keep `NRI_ENABLE_AGILITY_SDK_SUPPORT` blocks tight and feature-specific.
- Use the Agility SDK version selected in `CMakeLists.txt`; retain Windows SDK 10.0.20348 as the non-Agility minimum.
- Do not invent fallback D3D12 constants, enums, structures, or magic values for unsupported SDKs.
- Keep `ID3D12DeviceBest`, interface queries, and version-gated calls consistent with `DeviceD3D12`.

## CMake and Verification

- Preserve option names, dependency gates, warnings-as-errors, explicit source lists, `target_sources`, `source_group`, and generator-expression style.
- Add new files to every applicable explicit source list.
- Prefer targeted builds first. CI baselines are `.\Scripts\Windows\1-Deploy.bat`, `.\Scripts\Windows\2-Build.bat`, and `.\Scripts\Windows\3-PrepareSDK.bat` on Windows, with corresponding shell scripts in `Scripts/Linux/` and `Scripts/MacOS/`. Scripts resolve paths relative to the NRI repository root.
- Keep noisy logs under `_Tmp` when requested and report the first unique error plus the summary.
- Format touched C/C++ selectively; preserve manual condition layout, facade macro indentation, and dependency-sensitive include order. Inspect the diff, run `git diff --check`, and verify CRLF.
