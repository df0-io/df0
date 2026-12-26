# DF-0 Coding Guidelines

## RULES (Meta & Governance)

### [RULES-NAMES-TRIPARTITE]

**The Rule:** All architectural comments and guideline references MUST use the strict `[CATEGORY-TOPIC-SOLUTION]` uppercase format for global searchability.

**The Why:** Ensures that PR reviews and code comments tie directly back to the architectural foundation without ambiguity.

### [RULES-ORIGIN-MANIFESTO]

**The Rule:** Every technical rule must be directly traceable to the core philosophy of predictability, performance, and transparency.

**The Why:** Rules without a philosophical anchor become subjective red tape. If a rule doesn't serve the Manifesto, it is deleted.

### [RULES-ARCHITECTURE-ABSTRACT]

**The Rule:** Architectural guidelines must strictly define system physics, memory boundaries, and structural policies. They must explicitly avoid hardcoding implementation details, syntactic sugar, internal helper names, or locking the architecture to a specific 3rd-party tool. Where tools or syntax must be mentioned for clarity, they must be strictly contextualized as examples (e.g., "such as...").

**The Why:** Implementations, helper macros, and developer tooling naturally churn over a project's lifecycle. If architectural rules are tied to specific syntax or temporary tools, the document becomes brittle, requires constant maintenance, and quickly loses authority. Abstract, physics-based rules remain timeless.

### [RULES-SCOPE-ARCHITECTURAL]

**The Rule:** A rule belongs in this document only if it defines project-wide architectural policy that remains valid when implementation details, syntax, or temporary migration constraints change. Rules must not describe a specific bug, a compiler workaround, or a short-term refactoring note.

**The Why:** Architecture guidelines are the stable, long-lived contract. Bug lists and portability notes become stale, duplicate ordinary coding standards, and obscure the physical and structural policies the document exists to define.

### [RULES-SCOPE-DOCUMENTATION]

**The Rule:** Architectural guidelines must not publish concrete implementation defaults such as buffer sizes, maximum pattern lengths, default capacities, template-argument default values, or specific numerical thresholds unless those numbers are mandated physical limits or global invariants.

A component's concrete defaults are part of that component's public API contract. They must be documented inline in the component header with Doxygen and, where relevant, enforced with `static_assert`, a typed error, or both.

**The Why:** Concrete values change as profiling data improves and as a component's contract is refined. If they live in the architectural document, the document becomes stale and forces cross-cutting edits for a local optimization. Keeping them in Doxygen preserves the stability of the architectural rules while keeping the exact behavior of each component discoverable at the point of use.

### [RULES-SNIPPETS-DISTINCTION]

**The Rule:** Code snippets within these guidelines contain two distinct categories of code: **Core Infrastructure** and **Domain Examples**.

1. **Core Infrastructure** (e.g., `df0::resource_factory`, `df0::pipeline_step`, `df0::destination`, `df0::annotated::object`): These are mandated, foundational SDK templates. Even if they are currently being drafted, they represent strict architectural law. When the rules state you *must* use them, it is a hard requirement.

2. **Domain Examples** (e.g., `pdf::writer`, `zip::stream_deferred`, `fs::file_name`): These are hypothetical illustrations used to demonstrate *how* to apply the Core Infrastructure. They represent the required shape and naming conventions for future code, regardless of whether those specific classes exist in the repository today.

**The Why:** Clearly distinguishing between the mandatory SDK engine components and hypothetical domain implementations ensures developers know exactly which templates they are forced to use, while understanding how to correctly design the new domain modules they are tasked with building.

### [RULES-COMPLIANCE-FORWARD]

**The Rule:** These guidelines represent the architectural goal. All new code must adhere to them, but developers must accept existing non-compliant code. Do not block PRs to fix legacy violations unless explicitly planned.

**The Why:** Prevents scope creep in pull requests and keeps the team shipping features instead of endlessly refactoring legacy code.

### [RULES-ITERATIVE-LIFECYCLE]

**The Rule:** We prioritize business velocity over Day-1 architectural purity. New features and 3rd-party integrations are permitted to temporarily violate strict performance rules (e.g., hidden heap allocations, caught exceptions) provided they are strictly quarantined behind a compliant DF-0 API boundary. Optimization and refactoring are driven strictly by profiling data, not theoretical perfection.

**The Why:** Demanding 100% compliance before merging a new feature stalls product delivery. By isolating the messy code early, we ship the feature to users today, and we rely on real-world profiling to tell us if the architectural violation is actually causing a bottleneck worth fixing tomorrow.

### [RULES-DEFAULTS-CPP_CORE]

**The Rule:** For general C++ practices not covered here, the codebase defaults to the C++ Core Guidelines. This document purely defines DF-0-specific overrides.

**The Why:** Prevents this document from bloating into a 100-page generic C++ manual, keeping the focus entirely on high-performance edge architecture.

## DESIGN (Core Architecture & C++)

### [DESIGN-PRIORITY-HIERARCHY]

**The Rule:** Architectural conflicts must be resolved using this strict hierarchy of values: 1. Safety → 2. Predictability → 3. Peak Throughput → 4. Binary Size → 5. Build Performance → 6. ABI/API Stability → 7. Developer Convenience.

**The Why:** DF-0 is a mission-critical edge toolkit. We will gladly write boilerplate (#7) or break ABI (#6) to achieve peak throughput (#3). We will sacrifice compile times (#5) to keep binaries small (#4). Above all, we never sacrifice determinism (#2) or safety (#1) for speed.

### [DESIGN-LANG-CPP]

**The Rule:** The SDK must be written entirely in C++.

**The Why:** C++ was chosen for three fundamental architectural strengths:

* **Deterministic Memory Control:** C++ provides the absolute, explicit control over memory layout and object lifecycles required to build our custom O(1) architecture.

* **Zero-Cost Abstractions:** It allows us to build extremely fast, allocation-free data pipelines using high-level concepts (templates, RTTI variants) that compile down to uncompromising, highly optimized machine code.

* **Universal Portability:** C++ makes the SDK universally embeddable. The exact same core parser can run natively on iOS/Android, compile to WebAssembly for the browser, or be wrapped cleanly in Python/Node.js enterprise bindings without heavy runtime overhead.

### [DESIGN-DIALECT-CPP20]

**The Rule:** The codebase must strictly target the C++20 standard dialect. Bumping the compiler requirement to C++23 or newer is strictly prohibited.

**The Why:**

* **The C++20 Sweet Spot:** C++20 provides the exact foundational tools we need for safe pipelines (`std::span` for zero-copy parsing, `consteval` for hardcoded depth limits, and Concepts to enforce static polymorphism across our lazy-evaluation pipelines).

* **Enterprise Compatibility:** Enterprise clients (defense, finance, embedded hardware) upgrade their compiler toolchains conservatively. Freezing the standard at C++20 ensures maximum commercial compatibility. If we need paradigms from newer standards (like C++23's `std::expected`), we implement them internally (`df0::expected`) so we can deploy them immediately while enforcing our own stricter, exception-free constraints.

### [DESIGN-DISPATCH-STATIC]

**The Rule:** The SDK must strictly ban dynamic dispatch for SDK-owned
polymorphic components and public interfaces:

* `virtual` functions.
* Raw function pointers used as composition or policy hooks.
* Type-erased wrappers such as `std::function`.

Polymorphic components (parsers, exporters) must be composed using Static
Polymorphism (C++20 Concepts and Templates). Heterogeneous data must use
tagged unions (e.g., `std::variant`).

**Exception:** A private, non-template `outlined` implementation `.cpp`
may use raw C function pointers and `void*` userdata when required to
adapt to a third-party C ABI that mandates callbacks.

Such callbacks must:

1. Remain only inside the `outlined` `.cpp` quarantine.
2. Never appear in installed public headers.
3. Never become exported class methods or public constructor parameters.
4. Never be used to compose DF-0-owned components or policies.
5. Be translated at the DF-0 boundary into typed values, error codes,
   `df0::expected`, or structured audit events before leaving the
   outlined implementation.

Examples include third-party log callbacks, allocator/deleter hooks mandated
by C libraries, and other C ABI adapters. They may never be used to route
raw third-party diagnostics or host-customizable allocator policy directly
into DF-0 public APIs or `Audit`.

**The Why:** Virtual functions and type-erased pointers (like `std::function`) force the CPU into indirect branch prediction misses, trigger hidden OS heap allocations, and block the compiler's inlining optimizer. By passing domain objects directly into templated pipelines, the compiler perfectly resolves dependencies via Argument-Dependent Lookup (ADL) at compile time. This natively provides zero-cost lazy evaluation without the need for mutable state or type-erasure. Raw C ABI callbacks are an unavoidable interop mechanism for many third-party libraries, but they are not a substitute for static polymorphism in SDK-owned architecture. Quarantining them behind the outlined boundary preserves both clean public headers and the compile-time polymorphism that gives DF-0 its deterministic inlining properties.

### [DESIGN-MACRO-BAN]

**The Rule:** `#define` macros are universally banned for logic, constants, and logging. Feature toggles must use `if constexpr`. Constants must use `constexpr` or `consteval`. Short-circuit evaluation must use C++20 Concepts and lambdas. Context capture must use `std::source_location`.

**The Exception:** Macros are strictly quarantined to physical compilation necessities: Header include guards (`#ifndef`) and dynamic library export visibility (`DF0_API`).

**The Why:** C++20 Modules do not export macros. Relying on macros for API logic breaks our `[BUILD-FUTURE-MODULES]` migration path. Quarantining them to compilation boundaries keeps the C++ namespace mathematically pure while allowing standard DLL compilation.

### [DESIGN-METHODS-STATEONLY]

**The Rule:** Member functions of data structures must only read or mutate their own internal state.

**The Why:** Embedding external operational logic inside a data struct creates tight architectural coupling. Cross-module operations must be decoupled into external pipelines.

### [DESIGN-BOUNDARY-NORMALIZED]

**The Rule:** System boundaries (parsers, deserializers) must act as an Anti-Corruption Layer. They must resolve implicit defaults and normalize chaotic external inputs into a mathematically predictable, strict internal state.

**The Why:** If internal data allows implicit or missing states, downstream algorithms are forced to implement defensive checks. Normalizing at the boundary guarantees deterministic downstream execution and eliminates branch overhead.

### [DESIGN-POLICY-MECHANISM_FIRST]

**The Rule:** The SDK must provide composable mechanisms (allocator-aware components, decoupled parsers) without dictating application policy (memory topologies, threading models). We provide a zero-configuration default, but never lock the architecture.

**The Why:** We do not know the host application's hardware constraints. An embedded edge device may require a single, statically allocated global memory pool, while a high-throughput cloud backend may demand isolated, thread-local allocators for every parsed document. Forcing a specific lifecycle policy locks out enterprise integrations.

### [DESIGN-SELECTION-POLICY]

**The Rule:** Any engineering choice that is not universally correct or
incorrect across all supported targets is a policy decision, not an
implementation detail.

Examples include:

* Inlined versus outlined boundaries for heavy algorithmic components.
* Which third-party backend to use.
* Cache/CPU/memory trade-offs.
* Memory topology selection.
* Microarchitectural default selection.

For every such choice, the SDK must:

1. Provide a safe, zero-configuration default.
2. Make the choice overridable through a template parameter, a nested
   namespace variant, or a runtime constructor argument, whichever is
   most appropriate to the choice.
3. Never require callers to state this policy merely to obtain a usable
   component.

A selectable choice must be a genuine deployment policy, not an internal
implementation detail.

Internal subcomponent calls and mechanical wiring must not become template
parameters merely because a subcomponent has selectable variants. They may
be selected implicitly by a profile-driven selector.

For example, an `openai::chat` component may select its internal JSON and
HTTP components through selectors without exposing each as an independent
template parameter. Only the whole component's profile or explicit concrete
choice is user-facing.

**The Why:** The SDK author owns the mechanism; the host application
author owns the deployment context. The host knows its hardware, its
target customers, its cache budgets, and its dependency constraints. An
SDK that hard-codes one chosen trade-off will be wrong for either edge
or server deployments. Keeping the choice explicit but defaulted
preserves both deterministic defaults and host sovereignty. This rule
operationalizes `[DESIGN-POLICY-MECHANISM_FIRST]` and `[API-HOST-SOVEREIGNTY]`
across memory, build, dependency, and microarchitecture decisions.

### [DESIGN-FACADE-BOUNDARY]

**The Rule:** A header-defined public template facade is justified only when
it owns at least one of:

1. Host-customizable template policy that cannot be expressed by the
   outlined backend, such as `auditor_type`, `safety_level`, `Allocator`,
   or a hardware profile selector.

2. Non-trivial domain/pipeline logic beyond forwarding, such as tokenizer
   orchestration, message sequencing, metadata assembly, or validation.

3. Audit/telemetry behavior that depends on the host-chosen auditor.

A facade must not be created only to forward to a single concrete backend
call.

A facade must not expose internal subcomponent types as independent
template parameters. If subcomponent choice is genuine deployment policy,
bundle it into an optional profile/context and select it implicitly.

For host allocator policy across an outlined boundary, either keep the
component header-defined, provide a finite explicit instantiation set
selected by a profile, or pass a narrow non-owning callback interface
required by the backend. Do not type-erase allocator or auditor policy
merely to force arbitrary templates through a non-template `.cpp`
bridge.

**The Why:** Without a facade rule, the SDK produces either pointless
forwarding wrappers or monolithic outlined components that cannot accept
host policies. Restricting facades to true policy/behavior ownership keeps
the boundary mechanical, preserves static polymorphism, and prevents
combinatorial template explosion.

### [DESIGN-HARDWARE-PROFILE-OPTIONAL]

**The Rule:** A hardware profile may only be used as an optional
default-selection layer under `[DESIGN-SELECTION-POLICY]`. It must
never be a required template parameter on ordinary components, and it
must never be required by a construction path that the caller cannot
otherwise satisfy. Concrete backends must remain directly instantiable
by users who wish to bypass profile selection entirely.

The SDK provides a finite set of tested and profiled hardware profiles.
Exactly one of them is the SDK-wide default profile.

A component that supports profile selection must compile, work, and use
a safe default when instantiated with that default profile. Explicit
profile selection is optional.

Hosts may provide their own additional hardware profiles. A custom
profile must satisfy the same trait contract as SDK-provided profiles.
It may only override trait values; it must never be required to obtain
or use the default component.

Profile-driven selection must be based on profile traits, never on
matching a specific concrete profile type.

A HardwareProfile is not a catalog of SDK components. It is a set of
orthogonal hardware/policy traits.

Component domains provide their own selectors, typically as defaulted
aliases such as `df0::json::parser<Profile>`. The selector maps profile
traits to the most appropriate concrete backend and microarchitectural
variant.

Adding a component or backend must not require modifying the
HardwareProfile type. Concrete backend types remain directly
instantiable.

A HardwareProfile is a compile-time template-layer mechanism.

It may be used only by header-defined template aliases/selectors such as:

    df0::json::parser<Profile>

It cannot select dependencies from inside a non-template outlined `.cpp`
implementation.

**The Why:** The host application is sovereign (`[API-HOST-SOVEREIGNTY]`).
A hardware profile exists to save the host from re-deriving the obvious
default, not to force the host to learn the SDK's internal enumeration
of hardware. Requiring a profile turns an ergonomic helper into an
inversion of the dependency direction that `[API-STATE-INJECTION]` was
designed to prevent.

### [DESIGN-HARDWARE-ACCELERATION]

**The Rule:** Hardware-accelerated execution — SIMD, AES-NI, specialized
CPU features, GPU/NPU offload — is a selectable implementation policy,
not a universal correctness assumption.

When acceleration is beneficial:

- Prefer an established specialized backend, such as zlib-ng for
  DEFLATE/inflate, over a scalar fallback.
- Keep that backend behind an `outlined` quarantine and select it
  through `[DESIGN-HARDWARE-PROFILE-OPTIONAL]`, a nested namespace
  variant, or another `[DESIGN-SELECTION-POLICY]` mechanism.
- Prefer compiler/libc primitives with known optimized paths:
  `std::memcpy`, `std::memmove`, `std::bit_cast`, and `<bit>` helpers.
- Do not hand-write inline SIMD or architecture-specific intrinsics in
  public portable code. Custom acceleration is permitted only when
  profiling demonstrates a real bottleneck and the code is isolated
  behind a microarchitecture boundary with a portable fallback.

The SDK must provide a portable fallback or a safe default that works on
all supported targets. Acceleration is an optimization, never a
correctness requirement.

**The Why:** DF-0 targets both constrained edge devices and
high-throughput servers. Hardcoded SIMD or architecture-specific code
can underperform or miscompile on another target. Delegating
acceleration to proven backends and standard primitives preserves
predictability and portability while still giving profiles a path to
select the best backend when profiling justifies it.

### [DESIGN-CONTEXT-TIERED]

**The Rule:** Contextual dependencies (allocators, auditors, error handlers,
diagnostic sinks) must be injected using a three-tier lifecycle model:

1. **Global Default:** A stateless fallback policy (e.g., null auditor,
   system allocator) is used only when no more-specific context exists.

2. **Object Context:** A component may accept a context bundle at
   construction and store it for the lifetime of that object. The
   destructor and all methods that do not receive a transient context must
   use this stored object context. The stored context must be stored using
   EBCO or `[[no_unique_address]]`; a bundle containing only stateless
   dependencies must occupy zero bytes.

3. **Method Context:** A method may accept a transient context through a
   constrained template parameter (e.g., `auto&& ctx`). When supplied, it
   overrides the object context for that call only and is never stored.

**The Why:** Destructors cannot receive arguments. Storing tier 2 at
construction guarantees that resource allocation and teardown use the same
policies. Tier 3 allows transient scratch allocators, tracing, or
host-specific overrides without contaminating the object's long-lived state.

### [DESIGN-CONTEXT-BUNDLE]

**The Rule:** Components needing more than one contextual dependency must
accept a single lightweight context bundle rather than an ever-growing list
of individual policy parameters.

A context bundle must:

1. Be a stateless, value-semantic aggregate of policy objects.
2. Avoid owning external resources itself; it only provides access to them.
3. Remain empty when all contained policies are empty.

Provider requirements must be expressed through concepts rather than through
a concrete monolithic context type. A function that needs only one facility
may accept that facility directly; a function that needs two or more
facilities, or is a public component whose facility needs may evolve, must
accept the context bundle.

**The Why:** Passing every policy individually causes combinatorial template
explosion. Passing one monolithic context into every leaf function creates
hidden coupling and makes a function appear to depend on more than it uses.
Provider concepts give both: narrow leaf functions remain reusable, while
larger components keep a single stable injection point with zero overhead.

### [DESIGN-CONTEXT-INIT]

**The Rule:** Constructors must not perform fallible work. If a component
needs fallible setup or needs a transient initialization context that differs
from its lifetime object context, it must expose a factory method accepting
two strongly typed wrappers: an initialization context and an object context.

The object context is the one stored by the component. The initialization
context is consumed only during factory setup and must not be retained.

**The Why:** Strong wrapper types prevent accidental argument-order bugs
between two contexts that may otherwise have identical shapes. Keeping
failure-prone work inside a factory preserves an exception-free path returning
`df0::expected`. Detailed failure propagation remains governed by
`[ERR-ROUTING-VALUE_BASED]`.

### [DESIGN-AUDIT-UNIFIED]

**The Rule:** The SDK must use a single, dependency-injected `Audit` mechanism (passed strictly via the execution context) for recording telemetry and diagnostic history. The `Audit` interface must accept structured, raw C++ values and avoid premature string serialization. **Crucially, the `Audit` object must never be responsible for control-flow, panics, or system termination. Furthermore, static or global stateless `Audit` logging is strictly banned.**

**Secrets:** Audit telemetry must never emit raw secrets, credentials, tokens, passwords, API keys, or similar sensitive values.

When flow visibility is useful, emit only a non-sensitive indicator:

```cpp
"has_oauth2_bearer_token"_v = !oauth2_bearer_token.empty()
```

**The Why:** The SDK dictates the *mechanism* (emitting type-safe events); the user's host application dictates the *policy*. By receiving raw C++ objects, the user can use zero-cost compile-time templates to route data to an Arena-backed container, serialize it to a JSON logger, or completely optimize it out of existence in Release builds via Dead Code Elimination. Restricting `Audit` from handling crashes ensures it remains decoupled from the low-level `SafetyPolicy`. Banning static logging ensures that all telemetry remains thread-local and lock-free, honoring the core dependency injection architecture. Audit sinks may write to local logs, files, or remote endpoints; raw secrets in audit context are a security and privacy risk independent of storage location.

### [DESIGN-AUDIT-BOUNDARY]

**The Rule:** Audit belongs only at meaningful public, policy, and recovery boundaries.

Valid audit points:

1. Entry into a public component operation, such as a parser, exporter,
   transformer, or runner method.
2. Successful completion of a major stage, such as document/page/part
   completion, after a public operation has emitted its primary result.
3. Non-fatal fallback decisions, such as undetected charset, missing
   metadata, malformed header fallback, skipped unreadable record, or
   optional feature degradation.
4. Resource acquisition and teardown where visibility is useful, such as
   model loading/teardown, archive opening, stream creation, or backend
   initialization.
5. Normalization and interpretation decisions that materially affect
   output, such as selected codepage, detected MIME type, fallback
   encoding, table/list mode, or OCR confidence threshold.
6. Error paths that recover locally and continue processing, where the
   error object is emitted separately as pipeline traffic.

Invalid audit points:

1. Mechanical internal helpers.
2. Pure forwarding wrappers that add no behavior.
3. Narrow outlined third-party backends where no host policy is available.
4. Every loop iteration or token/character read.
5. Ad-hoc debug markers such as "got here", "made it past X", or temporary
   `std::cerr`/`printf` output.

If a diagnostic proves useful in practice but does not fit one of the
valid points above, do not keep it as an unexplained local entry. Either
add it as a new explicitly listed valid scenario in this rule, or remove
it. Audit instrumentation must never become a fossilized debug log that
future maintainers cannot justify.

Audit instrumentation must remain zero-cost with a stateless null auditor
by depending on dead-code elimination. The audit callback must not be
required to build expensive strings or dynamic state on the happy path.

**The Why:** Without an explicit boundary rule, audit calls drift toward
two equally bad failure modes: blanket instrumentation that taxes the
happy path with per-token noise, and unexplained one-off entries that no
maintainer can later justify or remove. Restricting audit to public,
policy, and recovery boundaries keeps the signal-to-noise ratio high,
preserves the deterministic happy path, and forces any new diagnostic to
be either justified by this rule or removed. Separating placement
(`[DESIGN-AUDIT-BOUNDARY]`) from mechanism (`[DESIGN-AUDIT-UNIFIED]`) lets
the transport and secrets policy evolve independently of where telemetry
is allowed to appear.

### [DESIGN-THIRD-PARTY-LOGGING]

**The Rule:** Raw third-party log output must never be forwarded directly
into the DF-0 `Audit` mechanism.

Outlined third-party backends must suppress or ignore third-party log
callbacks by default. Such callbacks may be used only as private C ABI
adapters inside the outlined `.cpp` quarantine, as allowed by
`[DESIGN-DISPATCH-STATIC]`.

DF-0 components must not use `stderr_redirection` or equivalent helpers to
capture a third-party library's raw stderr/log output and forward it into
`Audit`. Such output is still raw third-party text, even when passed through
a generic redirection helper. It must be either suppressed inside the private
outlined `.cpp` or translated into a typed DF-0 error/status before it may
appear at the public facade.

If a third-party message affects DF-0 behavior, the outlined backend must
translate that condition into a typed DF-0 error, status, or structured
exception. The public header-defined facade may then audit that typed event
according to `[DESIGN-AUDIT-BOUNDARY]`.

The original third-party text and severity level must remain private to
the backend and must not become part of the public API or application
telemetry contract. Verbose third-party logging may be enabled only
through private, build-time, or locally scoped diagnostic switches.

**The Why:** Third-party log text is unstable, library-specific, and
untyped. Wiring it into `Audit` would couple host telemetry to third-party
internals, make null-auditor dead-code elimination impossible, and create
an ABI/logging policy leak from an outlined backend. Translating
meaningful conditions into DF-0 typed events keeps both the public API and
the audit stream deterministic, filterable, and version-independent.

### [DESIGN-SAFETY-POLICY_BASED]

**The Rule:** The SDK must enforce internal API preconditions (e.g., array bounds, null-checks) using a stateless template policy class (`SafetyPolicy`), which must default to a strict configuration.

This policy class must contain:

1. **Granular Compile-Time Flags:** `constexpr bool` flags (e.g., `check_bounds`, `check_nulls`) that dictate whether internal validation blocks are compiled or completely erased.

2. **A Stateless Panic Hook:** A `[[noreturn]] static void panic(const char*)` method that dictates how the system terminates if a fatal, unrecoverable developer bug occurs.

**The Why:** This enforces the Single Responsibility Principle by decoupling "System Physics" (how the API compiles and crashes) from "Auditing" (how the API logs history). By checking these flags via `if constexpr`, evaluators and debug builds receive total safety. Production deployments can opt into a relaxed policy that physically deletes the branch checks, resulting in raw, zero-overhead execution speed without requiring massive `#ifdef` macros.

### [DESIGN-CONTRACTS-COMPILE_TIME]

**The Rule:** The SDK must enforce internal API preconditions using custom, strong-type wrappers (e.g., `df0::not_null<T>`, `df0::ranged<T>`) to shift logic checks to compile-time wherever mathematically possible. Standard library GSL is banned, as its enforcement relies on global macros that violate our dependency injection model.

Crucially, strong-type wrappers must expose two distinct ingestion paths to perfectly separate trusted developer logic from untrusted payload data:

1. **Trusted Assignment (Constructors / `operator=`):** Assumes the input is safe. These checks must be guarded by `if constexpr` using the injected `SafetyPolicy`. In `strict` mode, a violation triggers a fatal developer panic (e.g., `SafetyPolicy::panic()`). In `relaxed` mode, the compiler physically deletes the branch, resulting in raw, zero-overhead execution.

2. **Untrusted Ingestion (Fallible Factories):** Used for parsing external payloads. Wrappers must provide a static factory method (e.g., `static expected<ranged> validate(T input)`) that validates raw data using standard `if` statements. **These checks act as a strict security boundary and must never be optimized out, even if the policy is `relaxed`.** They gracefully return an `expected` error on failure.

**The Logging Boundary:** Fallible factories may optionally accept a stateful `Audit` object via a template parameter (e.g., `template <typename Audit> static expected<ranged> validate(Audit& audit, T input)`). The caller strictly dictates the logging behavior: it may pass its active `Audit` object to allow the wrapper to automatically log semantic constraints (e.g., min/max bounds), or it may pass a stateless `NullAudit` (or omit the argument) to ensure silent, zero-overhead failure during Speculative Parsing.

**The Why:** Strong types make APIs self-documenting and mathematically un-compilable if used incorrectly. A compile-time error is infinitely cheaper than a runtime check, even a morphing template one. By utilizing template-based `Audit` injection, the fundamental wrappers avoid physical header coupling with the telemetry infrastructure. Leaving the logging decision to the caller ensures the parser maintains absolute control over the Signal-to-Noise ratio of the Audit trail without duplicating bounds-checking logic.

### [DESIGN-PAYLOAD-ISOLATION]

**The Rule:** The `SafetyPolicy` template (e.g., `strict` vs `relaxed`) strictly governs internal developer API contracts. It must **never** be used to conditionally disable bounds-checking on untrusted external payloads (e.g., parsing raw bytes from a PDF or ZIP). Payload boundaries must always be rigorously checked and structurally return an `expected` error on failure.

**The Why:** A `relaxed` policy optimizes trusted developer logic. Applying it to untrusted I/O creates buffer overflows and critical security vulnerabilities (CVEs). Untrusted data is always assumed hostile and must never bypass structural validation.

### [DESIGN-METADATA-ANNOTATION]

**The Rule:** When attaching compile-time metadata to a payload, developers must use the metadata engine located in the `df0::annotated::` namespace. Metadata tags themselves should reside in their respective domain namespaces (e.g., `fs::file_name`, `http::mime_type`), not a generic junk-drawer namespace.

* **The Wrapper:** Use `df0::annotated::object<Payload, Tags...>`. It must provide an implicit conversion operator to its underlying Payload type, allowing it to cross API boundaries into generic algorithms seamlessly.

* **The Appender:** Use the `df0::annotated::append(payload, tags...)` factory to add new metadata, which handles the underlying `std::tuple_cat` logic without manual template nesting.

* **The Concept:** Functions requiring specific metadata must enforce it via the `df0::annotated::has<T, DomainTag>` Concept.

* **The Extractor:** Metadata must be extracted using the free function `df0::annotated::get<DomainTag>(obj)` to avoid template keyword disambiguation.

**The Why:** Isolating the metadata feature into the `annotated::` namespace prevents global namespace pollution. The implicit conversion operator allows annotated types to behave transparently as their underlying payloads when metadata is not required. Using Concepts for extraction guarantees mathematically robust, order-independent structural subtyping with zero runtime overhead.

### [DESIGN-RESOURCE-LIFECYCLES]

**The Rule:** The instantiation and teardown of fallible OS resources (e.g., files, network sockets) must be strictly managed using lazy **Resource Factories**, ensuring safe execution and strictly ordered teardown. This must be enforced at compile-time via strict encapsulation.

1. **Universal Factory Template:** SDK developers must not write custom boilerplate factories. Instead, they must use the standard `df0::resource_factory<Resource>` template, which securely stores constructor arguments in a tuple until execution.

2. **Strict Encapsulation (The Friendship Rule):**

   * **Resources:** Resource classes (e.g., `pdf::reader`) must have **private constructors** to physically prevent eager instantiation. They must declare `friend class df0::resource_factory<Resource>;` to allow only the factory to create them.

   * **Factories:** The factory's `.create()` and `.destroy()` methods must also be **private**. The factory must declare the pipeline execution engine as a `friend` to ensure only the pipeline can trigger resource allocation.

3. **Mathematical Composition (Simultaneous Resources):** If a process requires multiple resources open *at the same time*, factories must be combined using the `+` operator (e.g., `f1 + f2`). This creates a composite Source that yields a tuple of resources to the pipeline.

4. **Execution Delegation:** Factories act exclusively as the "Source" of a pipeline. When the pipeline executes, the engine securely invokes the private `.create()` method, routes any `expected` errors, and mathematically guarantees that `.destroy()` is called in LIFO (Last-In, First-Out) order.

**The Why:** This guarantees exception-free, 100% leak-proof resource management. Standard C++ objects (like `std::ifstream`) handle failure either by throwing exceptions or quietly entering a silently failed 'zombie state'. By locking down constructors via `friend` access and forcing the use of factories, we mathematically prevent standard library exceptions and zombie objects from bypassing our strict expected error-routing physics. The API remains completely flat, composable, and integrates flawlessly into modern C++ lazy pipeline architectures.

```cpp
// ✅ GOOD: Strict Encapsulation and Factory Usage

class pdf_reader {
    // 1. Private constructor prevents eager instantiation
    pdf_reader(std::string_view path) { ... }
    
    // 2. Only the universal factory template can create this
    friend class df0::resource_factory<pdf_reader>; 
public:
    expected<page, Error> read_page();
};

// 3. User creates a factory using the template alias
using reader_factory = df0::resource_factory<pdf_reader>;

// 4. Composable factories for simultaneous resource consumption
auto doc_factory = reader_factory{"input.pdf"};
auto image_factory = image::reader_factory{"watermark.png"};

// Combined into a single Source yielding std::tuple<pdf_reader, image_reader>
auto composite_source = doc_factory + image_factory;
```

### [DESIGN-PIPELINE-ARCHITECTURE]

**The Rule:** Data processing and transformations must be chained using a strictly lazy, exception-free pipeline architecture via `operator|`. This architecture relies on five mandatory constraints:

1. **Sources, Steps, and Destinations (Nouns):** A pipeline is an assembly line of objects.

   * **Source:** The input of the pipeline. This can be a Resource Factory (when lifecycle management is needed), or standard data containers (e.g., `std::span`, `std::vector`).

   * **Step:** Intermediate transformations must be stateful class objects inheriting from `df0::pipeline_step`, instantiated universally with braces (e.g., `encryptor{key}` or `count_pages{}`).

   * **Destination:** The pipeline must end with an explicit terminal node holding a reference to the output variable (e.g., `df0::destination{my_var}`).

2. **Compile-Time Type Safety:** The `operator|` strictly enforces type compatibility. The output type of the Left-Hand Side must directly match the accepted input parameter of the Right-Hand Side's `operator()`. Incompatible connections will yield compile-time errors.

3. **Lazy Composition & Ownership:** The `operator|` must never execute logic or I/O. It acts exclusively as a graph builder. It must capture step configurations by value (moving temporaries) to mathematically prevent dangling references.

4. **Zero-Copy Payloads:** While the configuration blueprint is moved by value, the actual data payload must be passed using Perfect Forwarding (`Input&&` via `std::forward`). Data buffers and OS resources must never be copied between pipeline steps.

5. **Explicit Execution & Friendship:** Pipelines must never execute eagerly. Execution must be triggered explicitly via the function call operator `pipeline()`. The pipeline engine uses its friend access to safely instantiate the source factories, routes the data by reference, captures the result in the destination, safely invokes factory destruction, and returns an `expected` error.

**The Why:** This architecture perfectly mirrors modern C++ Sender/Receiver physics. Universally using `Noun{}` creates a highly readable, consistent syntax. Deferring execution allows the graph to be built safely on one thread and executed on another. Capturing the blueprint by value mathematically eliminates Use-After-Free (dangling reference) bugs when pipelines are returned from functions. Perfect forwarding the payload guarantees non-copyable OS resources and massive buffers are routed with zero overhead. Finally, using a terminal Destination node with `operator|` avoids the fatal operator precedence traps and immediate-execution side effects inherent to `operator>>`. The architecture provides 100% memory safety, strict type-checking, and zero-cost abstraction.

```cpp
// ✅ GOOD: A lazy, strictly typed, zero-copy pipeline execution graph.

int page_count;
std::vector<std::byte> raw_buffer = get_data();

// Example A: Factory Source (Engine uses `friend` access to safely run I/O)
auto factory_pipe = pdf::reader_factory{"doc.pdf"} 
                  | pdf::decryptor{my_key}
                  | pdf::count_pages{} 
                  | df0::destination{page_count};
auto err1 = factory_pipe();

// Example B: Raw Data Source (Type-checked at compile time)
auto memory_pipe = raw_buffer 
                 | security::validate_checksum{} 
                 | df0::destination{page_count};
auto err2 = memory_pipe();
```

## API (SDK Boundaries & Interfaces)

### [API-BOUNDARY-INTENTIONAL]

**The Rule:** The Public API strictly exposes Domain Interfaces and Core Utilities. It must hide all transient execution states (parser state machines, raw buffers).

**The Why:** Exposing the "What" empowers the user. Exposing the "How" creates a brittle, impossible maintenance contract that paralyzes future optimization.

### [API-VERSIONING-DATECENTRIC]

**The Rule:** The SDK strictly follows a Date-Centric "Release Early, Release Often" versioning model, explicitly rejecting Semantic Versioning (SemVer). The project maintains a single continuously evolving main branch, and releases are tagged by date.

**The Why:** SemVer implies a promise to maintain outdated major-version code branches, draining engineering resources. Date-based versioning provides transparent chronological progress and forces the engineering focus entirely on improving the head branch, maximizing innovation velocity.

### [API-STABILITY-EVOLUTION_FIRST]

**The Rule:** A "Good API" strictly outranks a "Stable API." We will aggressively refactor, rename, or break public C++ APIs if the change improves architectural purity, deterministic performance, or developer ergonomics. Legacy API support is not guaranteed in the main branch.

**The Why:** API stability is Priority #6 in our hierarchy. Tying our hands to a flawed API paralyzes the project. Customers who require strict API consistency or frozen feature sets must explicitly utilize Long-Term Support (LTS) agreements rather than dictating the velocity of the main open-source branch.

### [API-ABI-UNSUPPORTED]

**The Rule:** Application Binary Interface (ABI) stability is fundamentally non-existent and explicitly unsupported.

**The Why:** Guaranteeing C++ ABI stability requires hiding data behind opaque pointers and virtual dispatches, which completely destroys CPU inlining and violates our O(1) zero-cost abstraction goals. Because the SDK heavily utilizes C++20 templates and Concepts, users are expected to compile the SDK from source alongside their application.

### [API-DEPENDENCY-HIDDEN]

**The Rule:** Default installed public headers and default umbrella headers must never `#include` 3rd-party library headers.

An explicit opt-in `inlined` backend header may include a 3rd-party header only when:

1. That header is not reachable from default public umbrella headers.
2. The dependency is enabled through an explicit vcpkg feature / CMake component.
3. The component is not selected by a default `HardwareProfile`.

**The Why:** Including 3rd-party headers in default public interfaces pollutes the user's global namespace and forces them to manage transitive dependencies. A narrow, explicitly opted-in exception permits true transparent proxies for header-only or template-heavy libraries while preserving clean default SDK consumption and dependency-graph isolation.

### [API-DOCUMENTATION-INLINE]

**The Rule:** Every public entity (class, concept, function, template) exposed in the SDK boundary must be strictly documented using inline Doxygen/DocBlock comments directly in the header file. Documentation must include `@brief`, `@param`, `@return`, and explicit `@note` tags defining the exact memory lifecycle expectations (e.g., *"@note The returned span points directly into the source payload,"* or *"@note The returned container's lifetime is bound to the injected Allocator"*).

**The Why:** In a rapidly evolving, date-versioned SDK, external documentation sites immediately drift from the codebase. By enforcing Doxygen at the header level, the API documentation is version-controlled, code-reviewed, and shipped in the exact same Pull Request as the feature itself. Explicitly documenting lifecycle expectations prevents dangling pointers in a zero-heap environment.

### [API-NAMING-PIPELINE_NOUNS]

**The Rule:** Pipeline steps, adaptors, and destinations must be named using Object-Oriented nouns or agent nouns (e.g., `encryptor`, `extractor`, `count_pages_step`, `destination`), strictly avoiding raw action verbs (e.g., `encrypt`, `extract`).

**The Why:** Because the SDK utilizes C++17 Class Template Argument Deduction (CTAD) to instantiate pipeline steps directly via braces (e.g., `encryptor{key}`), they are structurally objects, not function calls. Naming them as nouns creates a highly readable, physical 'assembly line' syntax. Crucially, it removes the mental friction of seeing a verb-function like `parse()` and wondering if it executes immediately or lazily. Nouns explicitly communicate deferred execution and state ownership.

### [API-STATE-INJECTION]

**The Rule:** Global state, static mutables, and Singleton patterns are strictly banned across the SDK. All external side-effects and resource managers—including Memory Allocators, Diagnostic Sinks (for user warnings), and Loggers (for internal telemetry)—must be explicitly passed into the pipeline via Dependency Injection.

**The Why:** Singletons are globally mutable state. Utilizing them instantly destroys the thread-safety, lock-free concurrency, and reentrancy of the SDK. By explicitly passing a Context object down the call stack, the architecture guarantees that parallel execution pipelines remain physically isolated and highly testable, while preventing function signature bloat.

### [API-STREAM-ACCESS_MODEL]

**The Rule:** Components must choose the correct stream model from the
following decision sequence:

1. **Raw byte source/sink**

   Use `[API-STREAM-SOURCE-TAXONOMY]`.

   A component consuming a byte source must specialize its algorithm
   with `if constexpr` for the supported source categories.

   A stateful byte reader, such as a DEFLATE decoder wrapper or a ZIP
   entry reader, is not a distinct stream model. It is an implementation
   of one of the byte-source categories from
   `[API-STREAM-SOURCE-TAXONOMY]` and must model either the
   seekable-stream or unseekable-stream category according to its
   physical capabilities.

2. **Everything else that is stateful or domain-specific**

   Use `[API-STREAM-PULL_EVENT]`.

   The component owns all state and exposes:

   ```cpp
   template<typename Receiver>
   step_result next(Receiver&& receiver);
   ```

   This is mandatory for domain parsers/emitters that can emit different
   event types per step, or that may require additional input before
   producing the next event.

There is no third path. A simple homogeneous chunk source is expressed
through the same `next(receiver)` state machine; it merely never returns
`need_input`.

A component must not mix these models through the same active state.
If enumeration and extraction have different lifetimes, separate them
according to `[API-STREAM-MODEL_CONSISTENCY]`.

**The Why:** Raw byte transport and domain event dispatch have different
physical requirements. Byte sources are classified by their physical
contiguity and seeking ability. Stateful parsers/emitters need
caller-driven progress so they can stop for input and emit heterogeneous
events without type erasure. A separate simple-push contract is
redundant: the pull-driven model already handles homogeneous chunk
sources, and retaining one uniform model prevents the same interface
from accidentally compressing incompatible contracts into one.

### [API-STREAM-SOURCE-TAXONOMY]

**The Rule:** Byte-oriented sources must choose one of three physical
contracts, not an arbitrary mix. A component that consumes a source must
select its algorithm with `if constexpr` based on the source category.

1. **Contiguous source**

   A random-access source that owns or exposes a contiguous byte range.
   It returns spans over its own storage and must satisfy full-range reads.

   ```cpp
   std::uint64_t size() const noexcept;
   std::span<const std::byte> read(
       std::uint64_t offset,
       std::size_t byte_count);
   ```

   For a valid request, `read()` must return exactly
   `min(byte_count, size() - offset)` bytes. A short read is permitted
   only at EOF. The returned span is valid only until the next call into
   the same source. Pull sources must not add `min_size`, `max_size`,
   `min_elems`, or `max_elems` negotiation arguments.

2. **Seekable stream source**

   A random-access source that requires a caller-provided destination
   buffer. It has explicit `seek` support and may return short reads.

   ```cpp
   bool seek(std::uint64_t offset);
   df0::stream::read_result read_some(std::span<std::byte> dest);
   ```

3. **Unseekable stream source**

   A sequential source that requires a caller-provided destination buffer.
   It has no seek and no size query. It may return short reads. End of
   stream, transient unavailability, and failure are all reported through
   `read_result` (see the "Stream read result" subsection below).

   ```cpp
   df0::stream::read_result read_some(std::span<std::byte> dest);
   ```

### Stream read result

Seekable and unseekable stream sources return a single small value
carrying both status and data:

```cpp
namespace df0::stream
{

enum class stream_error
{
    none,
    io_failure,
    invalid_data,
    unsupported
};

struct read_result
{
    step_result status;
    std::span<const std::byte> data;
    stream_error error;
};

}
```

- `status == progress`   → `data` contains bytes.
- `status == done`       → EOF, `data` is empty.
- `status == need_input` → no data now; the caller may call again after
  more input becomes available.
- `status == error`      → `data` is empty, `error` carries a coarse
  category.

`read_result` lives in `df0::stream` next to `step_result` so byte sources
and pull-driven event cursors share the same status vocabulary rather than
inventing incompatible `done()`/`error()` accessors.

`read_some(dest)` must be called only with a non-empty `dest` when the
caller expects data. The SDK does not define a universal result for an
empty destination; each stream-source implementation must document its
behavior for that case.

Callers must not use an empty destination as a zero-cost "peek" or
"available?" operation. State is allowed to change even on an empty
destination; the returned status is not a reliable progress signal unless
the specific source header declares otherwise.

For stream sources, the returned `data` span may be:

- a subspan of the caller-provided `dest`, if the source copied data into it, or
- a span into source-owned contiguous memory (e.g., an internal cache or a
  memory-mapped region) if the source can satisfy the read without copying.

Callers must always use the returned `data` and must not assume `dest` was
written. `dest` is an optional scratch area that the source may use when it
does not already have the requested data in contiguous memory.

The returned `data` span is valid only until the next call into the same source.

Stream sources must not expose ad hoc `done()` or `error()` accessors.
Terminal state and transient unavailability are carried by `read_result`.

A source must not combine span-returning `read(offset, byte_count)` with
stream-style `read_some(dest)` in the same primary interface. If an
adapter is needed to convert between these models, it must be a separate
type that owns the necessary storage and is governed by
`[API-STREAM-ADAPTER]`.

Components should prefer specializing their own logic for each source
category with `if constexpr`. The component owns the optimal handling
for each physical source shape and can preserve zero-copy behaviour.

Adapters are a fallback, not a replacement for component specialization
(see `[API-STREAM-ADAPTER]`). A component must not force a source to
implement a contract it cannot physically honor.

Stateful byte cursors, such as ZIP entry readers and DEFLATE readers,
must model either the seekable-stream or unseekable-stream category
according to their physical capabilities. They must not introduce a
separate `read_chunk` contract or ad hoc `done()`/`error()` accessors, and
they must not represent hidden streaming state as a raw starting offset.
DEFLATE state includes bit position, history, and decoder state, so an
offset-based API would either be incomplete or force re-decompression from
the beginning. A stateful cursor keeps ownership explicit and maps
naturally to zlib-ng or a future native decoder.

**The Why:** Collapsing contiguous memory sources, seekable streams, and
sequential streams into one interface forces every source to emulate
capabilities it does not physically have — either by copying into hidden
buffers or by pretending short reads do not happen. Splitting the taxonomy
lets a component select an optimal path at compile time without hidden
storage, while keeping each source honest about what it actually provides.
It also gives adapters a clear, narrow mandate: materialize one category
into another using caller-owned storage, never silently.

### [API-STREAM-STATEFUL]

**The Rule:** Any stateful stream component, including readers, cursors,
searchers, transformers, and entry readers, must:

1. Use static polymorphism (`[DESIGN-DISPATCH-STATIC]`) for source, policy,
   and decoder/pattern types. It must not introduce `virtual`,
   `std::function`, or runtime type erasure.

2. Perform no hidden input-size-dependent heap allocation. Any working
   memory must be one of:

   - caller-provided spans,
   - fixed inline storage compliant with `[MEM-STACK-LIMITS]`,
   - memory obtained through an injected workspace/allocator under
     `[MEM-WORKSPACE-OWNERSHIP]`.

3. Keep fixed internal buffers within the `[MEM-STACK-LIMITS]` limit or
   store them as object state allocated from caller-provided memory.

**The Why:** Stream components are the most likely place for accidental
hidden buffers and dynamic dispatch. A single general rule keeps all
cursor/reader/searcher types consistent without repeating the same
constraints in every domain-specific rule.

### [API-STREAM-PULL_EVENT]

**The Rule:** Stateful components that emit heterogeneous events and that
may require additional input before completing an operation must expose a
pull-driven event source:

```cpp
template<typename Receiver>
step_result next(Receiver&& receiver);
```

The component owns all state. The caller drives progress by repeatedly
calling `next`.

`step_result` must distinguish:

- `need_input` — no event emitted yet but more source data is required,
- `progress` — one or more receiver callbacks were emitted,
- `done` — the whole logical operation completed,
- `error` — a typed failure occurred.

The receiver is an overloaded/templated callable and may be invoked zero
or more times per `next` call with different event types.

Views passed to the receiver are valid only until the next call into the
same cursor, unless the event type explicitly documents a longer lifetime.

A stateful parser/cursor must emit normalized format-level values, such as
decoded XML text, rather than requiring downstream consumers to repeat
lexical decoding.

This model is pull at the caller boundary but push internally. It
preserves backpressure and asynchronous-friendly operation without
`std::function`, virtual dispatch, or hidden queues.

**The Why:** Pure push forces the source to own completion and backpressure.
Pure pull forces the caller to know all possible event types in advance.
Pull-driven event dispatch gives the caller control while letting the
component emit different domain events as its parser/cursor progresses.
It also maps cleanly to coroutine-free state machines required by
`[MEM-COROUTINE-RESTRICTION]`.

### [API-STREAM-CURSOR_NON_REENTRANT]

**The Rule:** A stateful pull-driven cursor must be non-reentrant by default.
If a receiver calls `next()` on the same cursor from inside a callback,
the cursor must either return `step_result::error` or explicitly document
that reentrant advancement is supported.

Reentrant cursors are not a required DF-0 feature. A receiver needing
nested traversal must create a separate cursor over its own source state.

**The Why:** Reentrant traversal introduces ambiguous cursor state, hidden
buffers, and span-lifetime hazards inside `[API-STREAM-MODEL_CONSISTENCY]`.
A simple non-reentrant guard keeps cursor state mechanical, predictable,
and reviewable.

### [API-STREAM-CURSOR_NAMING]

**The Rule:** A stateful pull-driven event emitter must be named and
documented as a `cursor`, not an `iterator`.

A cursor exposes:

```cpp
template<typename Receiver>
step_result next(Receiver&& receiver);
```

and may emit zero, one, or more events per call, may return `need_input`,
and may emit different event types.

Standard `begin()`/`end()` range-based adapters may be provided later only
for the narrow subset where:

1. each `next()` emits exactly zero or one homogeneous event,
2. `need_input` is never returned,
3. `done` is terminal.

Such an adapter is a convenience, not the primary API. The synchronous XML
`children()` view is an example of that subset. General archive/file/stream
cursors must not falsely advertise iterator semantics.

**The Why:** Calling a pull-event cursor an `iterator` creates incorrect
C++ expectations about `operator*`, `operator++`, and equivalence. `cursor`
clearly communicates explicit progress and callback delivery without
promising standard iterator behavior. This keeps the public API honest and
prevents misuse when asynchronous or heterogeneous events are later
introduced.

### [API-STREAM-ADAPTER]

**The Rule:** Prefer component code specialization over adapters.

When a component physically supports multiple source categories, it must
select the optimal path internally with `if constexpr` rather than
requiring the caller to wrap a source in an adapter. The component owns
the knowledge of how to consume each source shape with minimal copies and
maximum locality.

Example: `zip::archive` may provide a fast path for contiguous sources
and a separate fallback path for seekable or unseekable stream sources,
selected at compile time from the source concept. It must not require a
`zip_stream_to_span_adapter` just to operate on a stream when it can
specialize its own implementation.

Adapters may be used only when:

1. The component is non-template/outlined and cannot be specialized for
   multiple source categories.
2. The component is an external C ABI boundary where a single concrete
   source shape is required.
3. The host intentionally wants to convert a source/sink for reuse across
   multiple components or to enforce an external memory policy.

In those cases, the adapter owns any additional storage or buffering
required by the conversion. For conversions that would require unbounded
buffering, the adapter must either be given a finite workspace and fail
deterministically when the workspace is exhausted, or refuse the
conversion with a typed DF-0 error. An adapter must never fall back to an
unbounded heap allocation to complete a model conversion.

Example:

```text
unseekable stream
    -> bounded materializing adapter
    -> contiguous in-memory source
    -> zip::archive
```

Materializing an unseekable stream is input-size-dependent storage, not
part of the component's `min_workspace_size()`. Supplying only
`min_workspace_size()` does not guarantee that arbitrary unseekable
input can be fully materialized. The adapter must still fail
deterministically when its caller-provided workspace is too small.

**The Why:** Component specialization keeps the zero-copy path inside the
component and avoids introducing an intermediate object whose only job is
to hide a source mismatch. Adapters usually add indirection and often add
copying. They are useful as host-level utilities or boundary bridges, but
they must not become the SDK’s primary answer whenever two stream models
differ. Prefer adapting the component logic, not wrapping the source.

### [API-STREAM-SEARCH_CARRY]

**The Rule:** When a parser or detector must search a fixed set of
substrings across streamed chunks, it must not accumulate the entire stream
into a heap string.

Use one of:

1. A bounded overlap/carry buffer of at most:

   ```cpp
   max(marker.size() - 1)
   ```

2. An incremental matching state machine, such as Aho-Corasick, when
   profiling shows that multiple/repeated patterns justify the extra
   implementation complexity.

Search the combined previous carry + current window, then update the carry
from the tail of that combined window. Do not allocate a new concatenated
string for every chunk.

A reusable streaming search component must follow
`[API-STREAM-STATEFUL]` and additionally:

- be templated on the source type and pattern type,
- select text vs binary pattern conversion at compile time,
- use a bounded carry buffer sized from the maximum pattern length,
- not allocate a new concatenated buffer per chunk.

The concrete buffer sizes, default maximum pattern length, template
parameter names, and exact working-buffer layout are implementation
details. They must be documented in the component Doxygen, not in these
guidelines.

**The Why:** Small markers split across chunk boundaries are common. A
fixed carry buffer is allocation-free and deterministic. Accumulating the
whole stream or reallocating a concatenated string per chunk turns
detection into an attacker-controlled heap spike. The compile-time pattern
size and inline buffer make the memory bound explicit and auditable.

Where a concrete component chooses a specific default maximum pattern size
or internal chunk size, that number is a class contract and belongs in the
class-level Doxygen comment plus any relevant `static_assert`s. Do not
elevate individual class defaults to global architectural law.



### [API-STREAM-MODEL_CONSISTENCY]

**The Rule:** A component must not mix push-based output and pull-based
output through the same active state without an explicit two-phase
boundary.

If enumeration and extraction have different lifetimes, expose them as
separate objects or clearly separated phases. For example:

* `zip::archive` is a stateless enumeration primitive.
* `zip::entry_reader` is a stateful extraction cursor.

A callback emitted by a push traversal must not re-enter the same
traversal object to request pull data, because the traversal state may
still hold source spans. If such access is genuinely needed, the
component must copy the necessary metadata into caller-owned storage
before invoking the callback, or reject reentrancy explicitly.

**The Why:** Mixing push and pull on one active state makes span
lifetimes and reentrancy ambiguous. A push callback that triggers a
nested pull can invalidate the outer spans or corrupt traversal state.
Separating enumeration from extraction keeps each interaction model
predictable and reviewable under `[API-STREAM-ACCESS_MODEL]`.

### [API-HOST-SOVEREIGNTY]

**The Rule:** The SDK must never police, constrain, or dictate the architectural choices of the user's injected dependencies (e.g., custom `Audit` implementations, custom `SafetyPolicy` panic hooks, or custom `Allocator` routing). While the SDK strictly bans exceptions, mutexes, and globals internally, users are entirely free to utilize them within the code they inject across the SDK boundary.

**The Why:** The Host Application is sovereign. If an enterprise user chooses to inject an `Audit` object backed by a global thread-locked logging singleton, or a `SafetyPolicy` that throws `std::runtime_error`, that is their deliberate architectural trade-off. The SDK's guarantee is simply that it will not introduce its *own* bottlenecks; it must fully support the user's right to introduce theirs.

## BUILD (Physical Compilation & Packaging)

### [BUILD-INLINE-LIMITS]

**The Rule:** Use the standard `inline` keyword for headers, but strictly ban forced inlining attributes (`__forceinline`) unless backed by explicit profiling data.

**The Why:** Over-inlining causes Instruction Cache (I-Cache) thrashing. We trust the compiler's heuristics to balance inlining limits.

### [BUILD-DEFAULT-HEADER]

**The Rule:** By default, all pure C++ logic (templates, data structs, inline algorithms) belongs in the header files.

**The Why:** Modern compilers achieve peak performance through aggressive cross-function inlining. Pushing pure C++ logic into `.cpp` files blocks this optimization.

### [BUILD-QUARANTINE-CPP]

**The Rule:** A `.cpp` file is strictly a quarantine zone. Code is only moved to a `.cpp` file if it: 1) Hides OS/3rd-party dependencies, 2) Anchors global/static state (ODR compliance), or 3) Compiles kernels with aggressive, private hardware flags.

**The Why:** This removes subjective debates about code placement. If code pollutes the user's environment, state, or compilation flags, it gets quarantined in a translation unit.

### [BUILD-MICROARCH-BOUNDARY]

**The Rule:** Large algorithmic components may provide multiple
microarchitectural variants, typically named `inlined` and `outlined`.

* `inlined` places the implementation in public headers.
* `outlined` places it in a private `.cpp` using a noinline boundary
  or Fast-PIMPL/opaque storage.

The SDK must not create `inlined`/`outlined` variants speculatively.

A variant may be introduced only when at least one concrete supported-target
policy difference exists, such as runtime performance, instruction-cache
pressure, third-party dependency exposure, build graph isolation, compile
time, or binary size.

The initial choice may be an engineering estimate, but it is provisional
until validated by profiling. Default variants must be benchmarked by the
SDK on representative workloads. User profiling may justify adding or
changing variants later.

The selected variant is a policy decision governed by
`[DESIGN-SELECTION-POLICY]`. The SDK must provide a default variant,
and may use an optional hardware profile or a nested namespace
selection (e.g., `df0::json::boost_json::inlined::parser` versus
`df0::json::boost_json::outlined::parser`) to choose it. Selection must
never become a required argument on a component that a caller merely
wants to use.

A component's microarchitectural variant applies only to that component's
own implementation. It does not dictate the variant of its dependencies.

An `outlined` component may use an `inlined` dependency when that
dependency is public-safe and the private `.cpp` can benefit from
inlining. For example, `df0::openai::outlined::chat` may use
`df0::json::inlined::serializer` internally without exposing the
serializer header through the public installed API.

Likewise, an `inlined` component may use an `outlined` opaque C backend.

An `outlined` implementation must be a narrow mechanical bridge.

It may be a concrete non-template class or a class with a fixed explicit
instantiation set. It must not own host-customizable policy such as
safety levels, auditor types, allocator selection, or hardware-profile
dispatch.

Public header-defined templates own that logic and call into the
outlined bridge for fixed heavy or third-party operations.

Dependency variant selection inside a non-template `outlined` `.cpp` is
a fixed implementation decision.

However, an `outlined` component may be a class template with a finite
explicit instantiation set. In that case, the header may provide
aliases/selectors that choose among the pre-instantiated variants based
on a `HardwareProfile` or an explicit type.

Arbitrary `HardwareProfile`s cannot create new variants; they may only
select from the finite set compiled into the library. If arbitrary
profile-driven instantiation is required, the component must be
header-defined.

When a component must let the user choose dependency variants by policy
or HardwareProfile, that component must be a header-defined template or
selector, not an `outlined` `.cpp` component.

Dependency variants are selected independently according to
`[DESIGN-SELECTION-POLICY]`, dependency inlining ROI, and
`[API-DEPENDENCY-HIDDEN]`. Passing an overall profile must not force
`outlined -> outlined` or `inlined -> inlined` coupling across every
capability.

A hardware profile used as a default-selection layer must therefore
select each capability independently (e.g., `json::serializer ->
native::inlined`, `http::client -> httplib::outlined`,
`html::parser -> lexbor::outlined`) rather than apply a uniform
`inlined` or `outlined` decision across every capability.

For third-party libraries:

* `outlined` is the default. It keeps the third-party dependency off
  installed public headers and isolates the CMake/vcpkg graph.

* `inlined` may be provided only as an explicit opt-in variant.

* For opaque C-style libraries, `inlined` provides no optimizer value
  and is omitted.

* For header-only or template-heavy C++ libraries, an `inlined`
  variant may justify direct third-party header exposure only when:

  1. The variant is explicitly requested through a profile trait such as
     `allows_transparent_dependencies = true`, or through an explicit
     CMake feature/component.
  2. The default public umbrella headers do not include the `inlined`
     variant.
  3. The third-party header is included only from the `inlined` header,
     not from shared/default public headers.
  4. The component links as `INTERFACE`, per
     `[BUILD-COMPONENT-DEPENDENCY-VISIBILITY]`.

If those conditions cannot be satisfied, only `outlined` is allowed.

**The Why:** "Always inline" and "always outline" are both wrong
answers for a universal edge toolkit. An embedded build with tight
I-Cache budgets may prefer the outlined variant, while a
shared-library build may be forced into it by the physical linkage of
its 3rd-party dependency. Templating the choice preserves
`[DESIGN-POLICY-MECHANISM_FIRST]` and keeps the algorithms themselves
free of platform assumptions. Tying the choice to
`[DESIGN-SELECTION-POLICY]` ensures the host remains sovereign over a
decision that the SDK cannot make universally.

### [BUILD-FUTURE-MODULES]

**The Rule:** Public headers must act as clean interfaces, completely devoid of macro pollution and transitive C-library includes.

**The Why:** This quarantine architecture guarantees that our public headers can seamlessly wrap into an export module block for future C++20 Module migrations without refactoring.

### [BUILD-COMPILER-STRICTNESS]

**The Rule:** The CMake build system must enforce strict compiler warnings and treat all warnings as errors (`-Wall -Wextra -Werror` on GCC/Clang, `/W4 /WX` on MSVC). The build must completely disable compiler-specific language extensions.

**The Why:** An uninitialized variable or implicit narrowing conversion warning is a bug waiting to happen. By treating warnings as errors, we force the compiler to reject sloppy code before a human ever has to review it. Disabling extensions guarantees our C++20 code remains universally portable across compilers.

### [BUILD-LAYOUT-MAPPING]

**The Rule:** The physical repository structure must strictly mirror the C++ namespace and type hierarchy.

* **Mapping & Prefix Ban:** Namespaces dictate directories; Classes/Structs/Functors dictate files (e.g., the functor `detect` inside the namespace `content_type::by_signature` must physically reside at `src/content_type/by_signature/detect.hpp`). Prefixing type names to fake namespaces (e.g., naming a struct `pdf_parse` instead of putting `struct parse` in `namespace pdf`) is strictly banned.

* **Extensions:** All C++ header files must exclusively use the `.hpp` extension to differentiate them from C-compatible headers.

**The Why:** A strict mapping means developers never have to run search queries to find a file; the C++ type name is literally the file path. Banning prefixes forces proper C++ namespace usage and keeps identifiers clean.

### [BUILD-LAYOUT-TAXONOMY]

**The Rule:** Public namespaces follow the abstract hierarchy:

```text
df0::<domain>::<backend>::<microarchitectural_variant>::<capability>
```

Provider concepts live in a dedicated `concepts` sub-namespace:

```text
df0::<domain>::concepts::<concept>
```

Concrete backend and microarchitecture components live in their
respective backend and variant namespaces. Capability names are simple
nouns such as `parser`, `reader`, `exporter`, avoiding prefixed
synonyms such as `parser_like`.

The domain namespace (`df0::<domain>`) may contain only:

1. Domain vocabulary types, such as enums, strong wrappers, and public
   option/context structs.
2. The `concepts` sub-namespace.
3. Public aliases/selectors, such as:

```text
df0::json::parser<Profile>
```

Concrete backend implementations must not be declared directly in the
domain namespace.

DF-0's own internal implementation backend is named `native`.

Examples:

```text
df0::xml::libxml2::outlined::reader
df0::xml::native::inlined::reader
df0::office::crypto::native::inlined::detector
```

**The Why:** A stable namespace taxonomy gives the physical directory
tree a semantic anchor, keeps provider concepts discoverable
independently of their backend, and prevents accidental pollution of
parent namespaces by concrete implementation details. Explicitly
bounding what may live in the domain root, and reserving `native` for
DF-0's own implementation backend, prevents ambiguity about where DF-0
code should live versus wrapped third-party backends. Domain-root
concrete types (such as a legacy `df0::iwork_parser`) are transitional
and must migrate to `df0::<domain>::native::<variant>` under an
appropriate domain-level alias.

### [BUILD-LAYOUT-UMBRELLAS]

**The Rule:** Internal implementations must be highly granular (one class, template, or functor per header file). However, the public API must hide this granular tree by providing Boost-style aggregate "umbrella" headers at the root of each public namespace and, where useful, each public subdomain namespace.

An umbrella header must physically mirror the namespace it exports.

Examples:

```text
src/content_type.hpp
src/ai.hpp
src/ai/llama_cpp.hpp
src/office_formats.hpp
src/mail.hpp
```

An umbrella for namespace `df0::ai` must be located at `src/ai.hpp` and must include only public headers from the `src/ai/` subtree or public domain-level aliases.

An umbrella for nested namespace `df0::ai::llama_cpp` must be located at `src/ai/llama_cpp.hpp` and include the public headers from `src/ai/llama_cpp/*`.

It must not be named `src/ai_llama_cpp.hpp`, because underscores would encode namespace hierarchy into a filename, violating `[BUILD-LAYOUT-MAPPING]`.

Feature-gated umbrellas must follow the same mapping. They may be included from a parent domain umbrella or from the SDK-wide root umbrella under explicit `#ifdef` feature guards.

The top-level `src/df0.hpp` is the SDK-wide umbrella. It must include domain-level and feature-level umbrella headers, not individual implementation headers, except where a feature guard mandates a dedicated feature umbrella include.

**The Why:** Granular internal headers guarantee fast, highly parallelized compile times and clean git commits. Umbrella headers provide excellent developer ergonomics, allowing end-users to consume entire modules with a single, clean `#include` statement without needing to understand our internal file tree. Physically mirroring the namespace hierarchy ensures that a user can predict the umbrella include path from the C++ namespace alone, prevents flat namespace-faking filenames, and keeps `df0.hpp` from becoming a hand-maintained catalog of implementation headers.

### [BUILD-HEADERS-RELATIVE_INCLUDES]

**The Rule:** Public headers in nested directories must include sibling and parent headers using paths relative to the including file.

Example from a header in `src/audit/`:

```cpp
#include "core.hpp"
#include "../source_location.h"
```

**The Why:** File-relative includes resolve identically in the source tree and the installed SDK, without requiring consumers to add internal source-root-like include directories such as `include/df0`.

### [BUILD-LINK-AGNOSTIC]

**The Rule:** The SDK must remain agnostic and build flawlessly as both a static library and a shared/dynamic library.

**The Why:** Package managers like `vcpkg` dictate the build triplet. While static linking with LTO is optimal for our inlining goals, we cannot force the host application's architecture and must support standard shared boundaries.

### [BUILD-COMPONENT-DEPENDENCY-VISIBILITY]

**The Rule:** The SDK core must remain dependency-free. All optional
third-party integrations must be mapped to vcpkg features and CMake
components.

- Outlined implementations link to third-party targets as `PRIVATE`.
- Inlined implementations link as `INTERFACE`.

This prevents optional dependencies from leaking into public include
paths and enforces a pay-for-what-you-use distribution model.

**The Why:** A universal edge toolkit is consumed with wildly different
feature sets across embedded, mobile, and server deployments. Encoding
each optional integration as an explicit vcpkg feature / CMake component
with the correct linkage classification guarantees that a build that
does not enable a feature never acquires its headers, its transitive
dependencies, or its binary footprint. Linking `outlined` implementations
as `PRIVATE` keeps third-party symbols out of the consumer's link line,
while linking `inlined` implementations as `INTERFACE` correctly
propagates the requirement when a header-inline code path actually needs
it. Without this rule, a single optional dependency can silently become
mandatory for every consumer.

### [BUILD-INSTANTIATION-EXPLICIT]

**The Rule:** For header-defined templates, public headers may declare
`extern template class ...;` for default instantiations.

The matching `.cpp` files define only those default instantiations.
The SDK must not explicitly instantiate other auditor or safety-policy
variants. Custom instantiations are compiled in the user's translation
units.

**The Why:** Restricting the library's explicit-instantiation matrix to
its default audited and default-policy variants keeps the exported
symbol surface minimal, prevents combinatorial template explosion in
the shared library, and moves non-default instantiation code generation
into the user's translation unit where it belongs. This preserves fast
link times, small binary size, and full host sovereignty over which
policy variants are actually produced.

## MEMORY (Allocation & Teardown)

*Context: DF-0 operates a "Zero-Heap Pipeline." During active parsing, standard OS heap allocations (`new`, `malloc`, `std::vector`) are mathematically too slow and cause fragmentation. We achieve deterministic, O(1) performance by routing all memory through a custom bump-allocator (the arena) and strictly managing the OS stack.*

### [MEM-HOST-OWNERSHIP]

**The Rule:** The Host Application (the top-level execution scope calling the SDK) is the exclusive owner of the OS boundary. It is strictly and solely responsible for allocating massive Input Payloads (via `mmap` or heap `std::vector`) and instantiating the Memory Allocators/arenas. These resources must be passed into the pipeline strictly via Dependency Injection (the execution context).

**The Why:** Domain structs (e.g., the `pdf::document` returned by a parser) are lightweight, transient, and immutable; they must never manage OS resources or their own memory pools. Centralizing OS-level allocations at the host boundary guarantees that the DF-0 pipeline remains a pure, zero-allocation, zero-copy state machine and honors the `[API-STATE-INJECTION]` rule.

### [MEM-CONSTEXPR-READONLY]

**The Rule:** Global or `static` lookup tables, dictionaries, and other immutable data sets that are fixed by the SDK and independent of host input or host policy must be initialized at compile time and placed in read-only storage. They must not allocate from the heap, must not have dynamic initializers, and must not rely on static destruction order.

Allowed forms include:

- `constexpr` / `consteval` arrays and aggregate structures.
- Non-owning `std::string_view` / `std::span` values that refer to string literals.
- Build-time-generated sorted tables queried with `std::lower_bound` / `std::equal_range`.
- Generated perfect-hash tables when profiling justifies them.

Banned forms include:

- Namespace-scope `std::vector`, `std::unordered_map`, `std::map`, or `std::string` used as fixed lookup storage.
- Namespace-scope `static_flat_map` unless its initialization is genuinely `constexpr`; a runtime-sorting constructor simply moves startup work into library load.
- Mutable global caches or lazily populated global lookup state.

Runtime-populated tables remain allowed only when they depend on host input or host policy. Those must follow `[MEM-WORKSPACE-OWNERSHIP]` and `[API-STATE-INJECTION]`.

**The Why:** Heap-allocating globals execute before `main()`, fragment the heap, and create static destruction-order hazards for data that was already known at compile time. This rule operationalizes the zero-heap deterministic goal by forcing fixed SDK data into read-only memory and reserving runtime allocation for genuine dynamic state.

### [MEM-DATA-COMPOSITION]

**The Rule:** Developers must not write manual memory management logic (`new`/`delete`). The internal composition of data structures must strictly adhere to these three classifications:

* **Fixed Data (Value Semantics):** Types with a known, compile-time size (e.g., `int`, enums, fixed structs) must be composed by value.

* **Variable Data (Bounded / Workspace-Backed Storage):** Dynamically sized internal data (e.g., child arrays built during execution) must use compile-time bounded storage, caller-provided workspace spans, or DF-0 containers that report allocation failure as a typed error. Standard allocator-aware containers (e.g., `std::vector<T, Allocator>`) are not the default deterministic-core storage model: their `allocate()` contract is exception-based and cannot propagate allocation failure through the default `expected` policy. They are acceptable only in the isolated host-opt-in or transitional layers described in `[MEM-ALLOCATOR-FLEXIBILITY]`. Default-allocated containers that fall back to the OS heap are strictly banned.

* **Input Payload (Zero-Copy Views):** References to the raw input stream or external assets must exclusively use non-owning view types (e.g., `std::span<const std::byte>`, `std::string_view`, or `std::span<const T>`).

When choosing a non-owning view type:

- Use `std::span<const std::byte>` for binary/byte-oriented payloads and
  for any data that may contain NUL or non-UTF-8 bytes.
- Use `std::string_view` only for text whose character semantics matter
  and which is expected to be valid text (UTF-8/ASCII).
- Use `std::span<const T>` for typed arrays of objects.

Do not use `std::string_view` for arbitrary binary data merely because
it is contiguous.

**The Why:** Composing data from fixed values, bounded or workspace-backed storage, and non-owning views eliminates manual memory management while keeping allocation failure on the same typed-error path as the rest of the SDK. Standard allocator-aware containers remain available for host-opt-in and transitional layers, but they cannot be the default deterministic-core storage model because a standard-conforming `allocate()` cannot return `expected` and must throw on exhaustion. Routing core data through workspace-bounded storage keeps determinism and typed error propagation intact.

### [MEM-TEARDOWN-OPTIMIZER_DRIVEN]

**The Rule:** Data structures and intermediate states allocated via the injected `df0::arena::allocator` must be designed to be Trivially Destructible whenever mathematically possible. Domain structs must strictly avoid acquiring external system resources (e.g., file handles, OS mutexes) that require complex destructor logic.

**The Why:** The `arena` achieves $O(1)$ memory release simply by resetting an internal bump pointer. However, C++ still executes destructors for objects (like `std::vector`) when they go out of scope. If the internal domain structs are cleanly designed and manage no external OS resources, the compiler's Dead Code Elimination (DCE) will completely optimize away the destruction loops, making the entire pipeline's teardown mathematically instantaneous.

### [MEM-STACK-LIMITS]

**The Rule:** The physical `sizeof()` any single local variable, struct, or fixed-size array allocated on the C++ stack must strictly not exceed **1 Kilobyte (1024 bytes)**. Any local working state requiring more than 1KB must be requested from the arena.

**The Why:** Parsers rely heavily on deep call stacks and recursion. Because standard OS thread stacks are limited (e.g., 1MB on Windows), allocating large fixed buffers on the stack will cause unpredictable Stack Overflow crashes on deeply nested documents. Repeated small fixed buffers across recursive call frames are bounded by `[ERR-RECURSION-LIMIT]`; a parser must not rely on stack consumption growing with untrusted nesting depth.

### [MEM-ARENA-LARGE_BYPASS]

**The Rule:** A workspace-backed arena allocator must treat the workspace as a hard memory budget. If a request exceeds the remaining workspace capacity, it must return a typed insufficient-workspace error.

The allocator may provide a separate, explicitly selected large-object policy that allocates dedicated OS-backed blocks. That policy is not the default workspace allocator and must be chosen by the host through an explicit allocator type or constructor option.

When the large-object policy is active, all large blocks must remain tracked for bulk teardown by the owning allocator.

Default workspace-backed allocation must never silently fall back to the OS heap.

**The Why:** Workspace injection exists to make memory consumption auditable and bounded. A default arena that silently bypasses the workspace for large allocations would turn a deterministic exhaustion failure into an unbounded heap allocation hidden behind an allocator. An explicit large-object policy preserves the optimization for hosts that intentionally accept OS-backed allocations without compromising the deterministic default.

### [MEM-ALLOCATOR-FLEXIBILITY]

**The Rule:** A component may choose one of three memory contract shapes:

1. No input-size-dependent allocation:
   no workspace and no allocator.

2. Fixed-size working storage:
   direct workspace usage; no allocator.

3. Variable-size working storage:
   workspace plus an internal allocator constructed from that workspace.

The workspace is the mandatory injection point for cases 2 and 3. The
allocator is an optional derived policy for case 3 only.

If a component uses allocator-aware standard containers internally, those
containers must be built with an allocator constructed from the injected
workspace, not from a default heap allocator.

When custom allocator substitution is genuinely required (for example,
the host needs a specialized allocation strategy beyond a simple arena
bump allocator), the component may be templated on an `Allocator` type or
accept an allocator as a policy. That allocator must still be constructed
from a caller-owned workspace or be explicitly provided by the host.
Default heap allocation remains banned.

The SDK must provide a high-performance default allocator built over a
workspace (e.g., `df0::arena::allocator`). Tuning parameters for this
default allocator (chunk size, bypass limits) must be configured via
runtime constructor arguments, never template arguments.

**Standard allocator exceptions:** Standard container allocators must
keep the standard pointer-returning `allocate()` signature and therefore
cannot propagate allocation failure through the default exception-free
`expected` policy. Standard allocator-aware containers
(e.g., `std::vector<T, Allocator>`, `std::string`) are not the default
deterministic-core storage model. They are acceptable only as
transitional or host-opt-in mechanisms, where allocation failure is
either impossible by design (pre-reserved from validated input metadata)
or fatal to the host. Any allocator-exhaustion exception must be
isolated at a single boundary as described in "Standard containers and
allocator exhaustion" and must not appear in the default no-exception
core path.

**The Why:** A workspace gives the host a single, controllable memory
boundary. The allocator is only a carving strategy on top of that boundary.
Requiring every component to expose allocator template parameters for all
dynamic memory usage would create type-system explosion. Requiring raw
heap allocation would violate determinism. By making workspace the primary
injection point and allocator the optional derived mechanism, we preserve
both host sovereignty and implementation simplicity.

### Standard containers and allocator exhaustion

**Scope:** This subsection applies only to host-opt-in and transitional
layers. Standard allocator-aware containers are not the default
deterministic-core storage model: their `allocate()` contract is
exception-based and cannot propagate allocation failure through the
default `expected` policy. See `[MEM-DATA-COMPOSITION]` and
`[MEM-ALLOCATOR-FLEXIBILITY]`.

A C++ allocator used by standard containers must keep the standard
pointer-returning `allocate()` signature. It cannot return an exhausted
status from `allocate()`.

When a workspace-backed allocator cannot satisfy a request, it must
translate exhaustion into a dedicated DF-0 allocator-exhaustion
exception type, such as `df0::errors::insufficient_workspace{}` or an
equivalent low-level memory exception. This exception is an allocator
implementation detail, not a component business-error path.

Components using allocator-aware standard containers must not rely on
`push_back()` / `emplace_back()` to perform first-chance exhaustion
detection. They must:

1. Calculate the worst-case byte requirement from validated input
   metadata and fail with `errors::uninterpretable_data{}` before
   releasing those bytes to a standard container.

2. Whenever practical, call `reserve()` once at a public/component
   boundary while the target size is still trusted and known. This
   turns unlimited incremental allocation into one explicit allocation.

3. Catch the allocator-exhaustion exception only at the boundary that
   owns control flow and translate it according to
   `[ERR-ROUTING-VALUE_BASED]`.

Default heap allocator exhaustion remains fatal unless the host supplies
a custom allocator with an explicit recovery contract.

### [MEM-EXPLICIT-PROPAGATION]

**The Rule:** Every function, method, or constructor that triggers dynamic
memory allocation must explicitly require a caller-owned `workspace`
(`std::span<std::byte>`). Hidden global memory pools or default heap
fallbacks are strictly banned.

An `Allocator` is not an equal alternative to a workspace. It is a
carving strategy constructed from a workspace or from a finite
caller-owned memory region. A component may accept an `Allocator` instead
of a workspace only as an explicit custom allocation policy, and only when:

1. the allocator is constructed from a finite caller-owned memory region,
2. the allocator provides equivalent bounds guarantees to a workspace,
3. the component offers the normal workspace-injection path as the
   default.

* **Object State:** If a class requires dynamic memory for its own
  internal state, its constructor must require the workspace or an
  explicit custom allocator derived from a caller-owned memory region.

* **Worker Methods:** If a class or free function only allocates memory
  to generate an output, the executing method must require the workspace
  or an explicit custom allocator.

* **Propagation Mechanics:** Because `df0::arena::allocator` is stateful
  and lacks a default constructor, it must be passed by const reference
  (e.g., `const Allocator& alloc`) and manually propagated to all dynamic
  children. When a workspace is passed instead, the callee may construct
  a local allocator from that workspace, but the workspace itself must be
  propagated by const reference or by value if it is a lightweight
  `std::span<std::byte>`.

**The Why:** By demanding an explicit memory source exactly where
allocation happens, we guarantee pure Dependency Injection, make hidden
heap allocations impossible, and make memory lifetimes instantly visible.
Passing stateful allocators by const reference matches STL conventions
and prevents expensive copies, while passing a workspace span is even
lighter and avoids forcing the caller to know the allocator type.

### [MEM-WORKSPACE-OWNERSHIP]

**The Rule:** Stateful components requiring input-size-dependent memory
must accept an injected workspace. A workspace is a finite, contiguous,
caller-owned byte block.

The primary workspace type is `std::span<std::byte>`.

A workspace provides only:

```cpp
workspace.size();
workspace.subspan(offset, size);
```

It has no hidden heap allocation and no unbounded growth.

If a component needs variable-size, aligned allocations inside the
workspace, it must construct an allocator over that workspace or over a
subspan of it. The allocator is the only object that may expose
`allocate`/`deallocate`.

A component may:

1. Use the workspace directly as a single scratch buffer.
2. Split the workspace into multiple fixed subspans for nested
   subcomponents.
3. Construct an allocator from the workspace and use allocator-aware
   standard containers.

A component that accepts a workspace must expose:

```cpp
static constexpr std::size_t min_workspace_size() noexcept;
```

The function returns the **minimum contiguous workspace that is
sufficient to process every input accepted by this component
configuration**.

The component's input constraints are part of its type/configuration,
typically exposed as compile-time template parameters or as constexpr
fields in a configuration type. Examples include maximum entry count,
maximum filename length, maximum nesting depth, or maximum compressed
size. These are domain/format limits, not hardware policy.

The component must reject input that exceeds those documented limits
with `errors::uninterpretable_data{}` before allocating dynamic
input-size-dependent storage. It must not accept valid bounded input and
then later fail with a workspace-exhaustion error.

Consequences:

- A caller that supplies `min_workspace_size()` bytes can allocate a
  `std::array<std::byte, Component::min_workspace_size()>` and is
  guaranteed that valid bounded inputs will not fail because the
  workspace is too small.
- Supplying less than `min_workspace_size()` is a caller precondition
  violation and may produce a typed workspace-precondition error.
- Additional workspace above `min_workspace_size()` may be used for
  optional performance caches, but the component must still operate
  correctly with exactly the minimum.

If source type affects the required workspace, the function may use
`if constexpr` on the source type, because the source type is part of the
component's type and its relevant traits are compile-time.

A component may optionally expose a saturation/cache limit:

```cpp
static constexpr std::size_t max_beneficial_workspace_size() noexcept;
```

returning the point beyond which additional workspace provides no
benefit. This function is optional and is not required by the core
workspace contract.

A component that does not accept a workspace and performs no
input-size-dependent allocation must not expose this function at all.

The function may compute the value from compile-time parameters or other
consteval inputs. Callers can use this function to allocate a
`std::array<std::byte, Component::min_workspace_size()>` or to split a
larger parent workspace at compile time. Use the function form, not a
plain data member, to support compile-time computation and avoid ODR and
linkage concerns in header-only components.

### Choosing workspace vs allocator

Use a **workspace** directly when:

- the component’s worst-case working storage is known at compile time, and
- that storage can be represented as one or a few fixed contiguous buffers.

Such a component:

- accepts `std::span<std::byte> workspace`,
- splits it internally into fixed `subspan`s,
- exposes `static constexpr std::size_t min_workspace_size() noexcept`.

Use the **same workspace together with an allocator** when:

- the component needs multiple variable-size allocations,
- the final live set is input-size-dependent,
- or it uses allocator-aware standard containers.

Such a component:

- still accepts a workspace,
- constructs an internal allocator from that workspace, or a subspan,
- exposes `static constexpr std::size_t min_workspace_size() noexcept`.

In both cases, `min_workspace_size()` must be the minimum workspace
sufficient for all inputs accepted by the component's compile-time
documented input limits. Input that exceeds those limits is rejected
with a typed DF-0 error, not accepted and later failed for workspace
exhaustion.

If the component can operate correctly with no workspace, it must return `0`.

Use **neither workspace nor allocator** only when **both** of the
following are true:

- the component performs no input-size-dependent allocation, and
- the component needs no fixed working storage that must live outside
  the stack under `[MEM-STACK-LIMITS]`.

Such a component must not expose `min_workspace_size()`.

A component that has only fixed scratch storage (for example, a bounded
local buffer larger than 1024 bytes) still accepts a workspace and
exposes `min_workspace_size()`, even though that storage size does not
depend on the input.

If the component’s dynamic memory needs are input-size-dependent, it must
validate the required dynamic size from untrusted metadata and either
reserve enough within the injected workspace or return a typed
insufficient-workspace error when the workspace cannot satisfy that size.
Optional optimizations may use additional workspace, but the component
must still function correctly with only `min_workspace_size()` bytes,
except for those documented, metadata-derived cache/index build failures.

This rule does **not** require a component to support all three usage
models. It requires the component to use the workspace abstraction
instead of hidden heap allocation.

**The Why:** Without a single workspace abstraction, every component
invents its own combination of template capacities, raw buffers,
placement-new tricks, or hidden heap allocations. A contiguous workspace
gives hosts one controlled memory boundary while letting each component
keep ownership of its implementation-specific layout and minimum size.
Allocator behavior is a higher-level policy built on top of the
workspace, not a property of the workspace itself.

### Accepting an allocator instead of a workspace

A component may accept an allocator as a constructor argument **only when**
one of the following conditions is mechanically true:

1. The component is a generic container or allocator-aware utility whose
   public type depends on the allocator type, such as a standard container
   wrapper or a data structure exposed for generic use.
2. The component's sole purpose is to allocate and deallocate memory
   according to a caller-supplied policy, such as an arena or policy
   allocator itself.
3. The component is a low-level memory utility whose public API already
   accepts an allocator type because that type is part of its template
   signature, and an equivalent workspace-only interface cannot express
   the required behavior.

An allocator passed under this exception must still be constructed from a
finite caller-owned workspace and must provide bounds guarantees equivalent
to a workspace.

In every other case, the component must accept a workspace
(`std::span<std::byte>`) and construct an internal allocator from that
workspace as needed.

A high-level parser, reader, exporter, or transformer must **never**
accept an allocator as a constructor parameter. It accepts a workspace
or no memory source.

### [MEM-CACHE-METADATA_BOUNDED]

**The Rule:** Any cache, lookup table, or dynamic index whose size depends
on untrusted input must be bounded by the injected workspace.

Allowed forms, in order of preference:

1. Fixed inline storage when the maximum size is a property of the format
   or component.
2. Caller-provided contiguous workspace (`std::span<std::byte>`) with
   explicit failure on exhaustion.
3. Allocator-aware storage constructed from a subspan of the workspace,
   with a single `reserve` after validating the untrusted count and total
   byte size.

Default heap containers such as `std::vector<T>`, `std::map<K,V>`, and
`std::unordered_map<K,V>` without an injected allocator are banned for
such caches.

**Parametrization:**

- The primary limit is **total bytes**, not raw entry count.
- Optional hints may include:
  - expected entry count,
  - expected filename bytes,
  - expected hash load factor.
- Hints must never replace the hard workspace budget.

**The Why:** Attackers control ZIP central-directory counts, XML
relationship lists, shared-string tables, and other metadata tables. A
default `std::vector` grows with attacker-controlled size. Byte-budgeted
workspace storage turns that into a predictable failure and keeps embedded
memory consumption auditable.

### [MEM-LAZY-EVALUATION]

**The Rule:** Processing algorithms must never eagerly decompress, decode, or transform payload data (e.g., ZIP streams, Base64 strings, encrypted blocks) during the initial structural parsing phase. Data transforms must evaluate lazily, executing only when explicitly requested by the caller.

**The Why:** A user might only want to read the metadata of a 50MB PDF. If an algorithm eagerly decompresses all image streams, it wastes massive amounts of CPU and memory. Lazy evaluation guarantees we only pay the cost for data the user actually touches.

### [MEM-COPY-ZERO_DEFAULT]

**The Rule:** If an algorithm reads contiguous data that does not require
physical transformation, it must return a non-owning view (`std::span`,
`std::string_view`) pointing directly to the source payload.

Components must avoid copying pulled source data into local buffers simply
to prolong a span after a source call. If a copy is required, it must be
explicit and bounded by the injected workspace.

When a component produces output that is a view of input, it must forward
that view; it must not materialize it into a separately owned buffer.

**The Why:** Prevents useless heap allocations and memory copying for
plaintext tokens, dictionary keys, and uncompressed byte blocks, keeping
the algorithm mathematically $O(1)$ regarding data size. It also prevents
copying data merely to extend span lifetimes across source calls, which
would otherwise turn zero-copy pulls into attacker-controlled copies.

### [MEM-IDIOMATIC-TRANSFORMS]

**The Rule:** When an algorithm must physically transform data
(e.g., decompressing a DEFLATE stream), it must not use C-style output
buffers with hidden ownership or force the caller to guess sizes.

The component must choose one of the following models:

1. **Stream-source transform**

   For incremental streaming, expose a stateful byte reader that models
   either the seekable or unseekable stream-source category from
   `[API-STREAM-SOURCE-TAXONOMY]`. The required operation is:

   ```cpp
   df0::stream::read_result read_some(std::span<std::byte> dest);
   ```

   Seekable transforms additionally expose `seek()`.

2. **Allocator-aware complete result (host-opt-in / non-core only)**

   For a whole transformed value, accept an injected workspace or
   allocator and return an idiomatic C++ container by value, such as
   `std::vector<T, Allocator>`.

   This model is a host-facing convenience only. It must not appear in
   the default no-exception deterministic-core path, because standard
   allocator-aware containers signal allocation failure by exception
   rather than through the default `expected` policy. See
   `[MEM-ALLOCATOR-FLEXIBILITY]`.

Hidden scratch buffers must not be introduced by the component. The
caller owns the output memory in all cases.

**The Why:** C-style output buffers force the caller to guess sizes or make
two passes. A stateful stream-source transform matches
`[API-STREAM-SOURCE-TAXONOMY]` and avoids hidden scratch buffers. An
allocator-aware complete result is memory-safe and idiomatic when the
whole value is requested, so it is permitted for host-opt-in and
transitional layers, but it cannot replace the workspace-bounded
deterministic-core storage model.

### [MEM-COROUTINE-RESTRICTION]

**The Rule:** C++20 Coroutines (`co_await`, `co_yield`) are strictly banned in core data pipelines and parsers unless their `promise_type` is explicitly overridden to allocate the coroutine state frame from the `df0::arena::allocator`.

**The Why:** By default, the C++ standard mandates that coroutine suspension frames are dynamically allocated on the OS heap. While compilers attempt Heap Allocation Elision (HALO) to optimize this onto the stack, it frequently fails across translation boundaries or in complex loops. A failed HALO will silently trigger an OS heap allocation, violating our deterministic memory architecture and triggering the `[TEST-HEAP-TRIPWIRE]`. Explicit State Machine structs are preferred for parsing state.

## ERR (Error Handling & Validation)

### [ERR-ROUTING-VALUE_BASED]

**The Rule:** All fallible SDK algorithms must be templated on an injected **ErrorPolicy**, defaulting to the exception-free `df0::expected<T, E = df0::error_category>` policy. The error payload must be a Trivially Copyable type (e.g., an enum or bitmask) representing coarse-grained control-flow states such as `program_logic`, `uninterpretable_data`, and `network_failure`.

The ErrorPolicy controls propagation:

- The default `expected` policy returns a value or an error code.
- A host-provided exception policy throws a typed SDK exception at the point of failure inside the core algorithm.

Because `ErrorPolicy` is a template parameter on the fallible algorithm, the exception path is generated inline at the deep failure site. On the happy path, an exception-based `ErrorPolicy` compiles to zero extra error-check branches. On failure, it performs stack unwinding from that exact point. This is what gives exception mode its happy-path speed, while the default `expected` policy gives explicit branch handling.

SDK business logic must not directly use `throw`, `try`, or `catch`. It must push rich context to `Audit` and then delegate error propagation to the injected ErrorPolicy. Direct `throw`, `try`, and `catch` syntax is allowed only inside ErrorPolicy implementations. Core SDK algorithms must never throw directly; they delegate failure propagation to the injected ErrorPolicy.

**Narrow allocator exception:** The only local `try`/`catch` permitted
outside an ErrorPolicy implementation is the allocator-exhaustion
boundary described in `[MEM-ALLOCATOR-FLEXIBILITY]`. It translates a
standard-container allocator exception into a DF-0 error at a
host-opt-in or transitional component boundary. It is not applicable to
the default no-exception core algorithms: those must not depend on
standard allocator-aware containers and must not rely on catching
allocator exceptions for control flow.

**The Why:** Coarse-grained error categories remain register-friendly control-flow markers whether propagated as `expected` or exceptions. Templating on ErrorPolicy preserves deterministic, branch-explicit error handling by default while allowing host applications to opt into zero-cost happy-path exceptions. The default SDK policy remains exception-free, so deterministic execution is not compromised.

### [ERR-CONTEXT-DELEGATION]

**The Rule:** Rich error context (e.g., dynamic strings, nested call stacks, memory-backed variable captures) must never be stored inside or linked from the error object returned or thrown by the injected `ErrorPolicy`. Whenever a failure occurs, the algorithm must push its rich diagnostic data to the injected `Audit` interface *before* delegating the trivially copyable error code to the `ErrorPolicy`.

**The Why:** Keeping the return type strictly for control flow preserves the zero-heap, $O(1)$ CPU return physics. Delegating the rich context to the independent `Audit` channel ensures that critical telemetry (warnings, skipped corrupted files) is preserved in the application's audit trail even if the pipeline cleanly recovers from the error.

### [ERR-CONTRACT-VIOLATIONS]

**The Rule:** When a developer violates an internal API contract, the SDK's response must follow this hierarchy based on the injected `SafetyPolicy` and `ErrorPolicy`:

1. **Compile-Time Priority:** Enforced at compile-time using strong types per `[DESIGN-CONTRACTS-COMPILE_TIME]`.

2. **High-Level Domain APIs (Error propagation is possible):**

   The SDK evaluates the `SafetyPolicy::check_*` flag, pushes a diagnostic trace to the stateful `Audit` interface, and then delegates to the injected `ErrorPolicy`.

   * **Default `expected` ErrorPolicy:** returns `unexpected(program_logic)`.
   * **Host exception ErrorPolicy:** throws a typed SDK exception at the exact point of contract failure inside the domain API.
   * **`relaxed` SafetyPolicy:** the check is erased from the compiler's view via `if constexpr`. Pure Undefined Behavior (UB).

3. **Low-Level Standard Mimics (Error return is impossible):**

   For mechanical primitives (e.g., `expected::value()`, `span::operator[]`), changing the return signature is forbidden.

   * **`strict` mode:** The SDK must trigger a fatal panic by delegating directly to the stateless `SafetyPolicy` (e.g., `SafetyPolicy::panic()`). The SDK defaults this policy to `std::abort()`, but the host application is free to inject a custom policy.
   * **`relaxed` mode:** The check is erased. Pure Undefined Behavior (UB).

**The Why:** This hierarchy balances safety, standard C++ expectations, and performance while keeping safety policy and error policy orthogonal. Recoverable contract violations are audited and then propagated through the selected ErrorPolicy. Unrecoverable low-level violations still trigger a configurable `SafetyPolicy` panic. The default path remains deterministic and exception-free; hosts that choose an exception ErrorPolicy accept local stack unwinding only at the boundary they control.

### [ERR-RECURSION-LIMIT]

**The Rule:** Any parser utilizing recursive descent or hierarchical tree traversal must implement and strictly enforce a hardcoded Maximum Depth Limit (e.g., `consteval int max_depth = 256;`). The current depth must be passed down the call chain, and exceeding the limit must immediately abort the parse.

**The Why:** Maliciously crafted input files can weaponize deeply nested structures to intentionally trigger OS Stack Overflow crashes. Enforcing a strict limit mathematically bounds worst-case execution time and guarantees system stability.

## CONCURRENCY (Concurrency and Thread-Safety)

### [CONCURRENCY-PRIMITIVE-QUARANTINE]

**The Rule:** Domain objects, processing pipelines, and custom allocators (like the `df0::arena::allocator`) are strictly prohibited from containing OS synchronization primitives (`std::mutex`, `std::shared_mutex`, `std::condition_variable`). Synchronization state must live exclusively in the infrastructure/execution layer (e.g., Thread Pools, Task Schedulers).

**The Why:** We rely on the C++ compiler's Dead Code Elimination to achieve O(1) teardown (`[MEM-TEARDOWN-OPTIMIZER_DRIVEN]`). Embedding OS synchronization primitives (which require complex destructors) inside arena-allocated data structures forces the compiler to abandon O(1) elision and execute a slow O(N) teardown. Furthermore, embedding locks inside allocators or data structures destroys deterministic O(1) cache performance during active parsing. Infrastructure manages threads; data pipelines just execute logic.

### [CONCURRENCY-SHARING-MODEL]

**The Rule:** The SDK does not support "Shared Mutable State." Cross-thread data pipelines must exclusively use one of two lock-free paradigms:

**Strict Ownership Transfer:** A mutable data structure (and its backing Arena) is owned by exactly one thread at a time.

**Immutable Sharing:** Once a thread finishes building a data structure, it transitions to a strictly "Read-Only" state. Subsequent concurrent operations across multiple threads must execute lock-free by reading this immutable data.

**The Why:** Shared mutable state forces the use of locks, which inherently bottleneck parallel throughput and cause deadlocks. By enforcing spatial boundaries (Thread-Local Arenas) or temporal boundaries (Phase 1: Write, Phase 2: Read-Only), we achieve maximum multicore scaling without the overhead of synchronization primitives.

### [CONCURRENCY-ALGORITHM-REENTRANCY]

**The Rule:** All parsing, processing, and transformation algorithms must be strictly reentrant and thread-safe. They must not rely on hidden global state, static mutable variables, or singletons. All state required for an algorithm to execute must be passed in via arguments (e.g., passing the context and allocator).

**The Why:** If a worker algorithm relies on global state, it implicitly forces cross-thread coupling, making it impossible to run multiple instances of the algorithm in parallel without introducing locks. Pure, state-injected functions guarantee infinite, lock-free parallel scaling.

### [CONCURRENCY-SHARED-NOTHING]

**The Rule:** SDK processing components must be strictly single-threaded and isolated. Multi-threading is achieved by instantiating independent component pipelines per thread. Massive shared assets (Fonts, LLM weights, static dictionaries) must be fully initialized by the main thread, frozen as `const`, and shared across workers strictly as immutable, read-only references. Mutexes and atomics are banned in the parsing pipeline.

**The Why:** Mutexes and atomics destroy CPU cache coherency and pipeline throughput. By enforcing a "Shared Nothing" execution model and "Immutable Sharing" for massive data, the SDK scales linearly across CPU cores without synchronization overhead.

## DEPENDENCIES (3rd-Party Integration)

### [DEPENDENCY-SELECTION-CRITERIA]

**The Rule:** When evaluating 3rd-party libraries, preference is strictly given to components that natively align with our architecture (allocator-aware, C-style interfaces, no exceptions). Header-only libraries are preferred only if they meet this criteria.

**The Why:** A highly compliant, allocator-aware, hardware-accelerated C library (such as zlib-ng) is infinitely more valuable to a zero-heap pipeline than a modern, header-only C++ library that throws exceptions and calls `new` under the hood.

### [DEPENDENCY-CONTAINMENT-REALITY]

**The Rule:** Hostile dependencies (those that throw exceptions or allocate globally) must be quarantined inside private `.cpp` translation units. The wrapper must translate exceptions into `df0::expected` and manage internal states. We explicitly acknowledge that while this protects our API boundary, it does not mitigate the runtime performance penalty of stack unwinding or internal heap usage.

**The Why:** Containment stops architectural pollution from spreading to the user's codebase, but it cannot bend the laws of physics. We accept the localized performance degradation of the wrapped library as explicitly tracked technical debt.

### [DEPENDENCY-LIFECYCLE-STRATEGY]

**The Rule:** Integration of 3rd-party code must follow a strict three-phase progression to balance business needs with technical physics:

* **Isolate & Ship:** Quarantine the library, accept the performance hit, and deliver the feature.

* **Profile & Patch:** If profiling proves the library is a bottleneck, fork it and apply minimal compiler flags or allocator overrides (e.g., hooking into its internal memory callbacks).

* **Reimplement:** Only rewrite the logic from scratch if profiling proves the library's internal architecture fundamentally blocks DF-0's peak throughput goals and users are actively utilizing the feature.

**The Why:** Reimplementing complex formats (like image decoding or compression) from scratch delays deliverables by months. This lifecycle guarantees we only spend engineering hours rewriting the exact components that actually limit system scale.

### [DEPENDENCY-MEMORY-HOOKING]

**The Rule:** If a 3rd-party C library performs internal memory allocation and supports custom allocator callbacks (e.g., `zlib`'s `zalloc`/`zfree`), developers must wire those callbacks directly into the injected allocator. Standard OS `malloc`/`free` calls are strictly banned even inside 3rd-party boundaries whenever hooking is possible.

**The Why:** Unhooked 3rd-party libraries act as memory leaks in our zero-heap architecture, causing hidden fragmentation and violating the `[TEST-HEAP-TRIPWIRE]`. Hooking their allocators brings them under the umbrella of our $O(1)$ teardown physics.

## TESTING (Validation & Enforcement)

### [TEST-HEAP-TRIPWIRE]

**The Rule:** The core unit testing framework must globally override `operator new` and `operator delete`. During the execution of the core parsing test suites, a global flag must actively ban heap allocations. If any code path attempts to dynamically allocate OS memory, the overridden operator must immediately trigger `std::abort()` with a stack trace.

**The Why:** Human code reviewers will inevitably miss a hidden `std::string` instantiation. This tripwire provides undeniable, mathematical proof that our parsing pipeline remains a "Zero-Heap" environment.

### [TEST-SANITIZER-GATE]

**The Rule:** The Continuous Integration (CI) pipeline must enforce dynamic analysis gates across three strict categories of defect detection before any code is merged:

1. **Memory Correctness:** (e.g., ASan, Valgrind Memcheck) to catch buffer overflows, use-after-free, and leaks.

2. **Undefined Behavior:** (e.g., UBSan) to catch integer overflows, unaligned pointers, and strict aliasing violations.

3. **Concurrency:** (e.g., TSan, Helgrind) to catch data races and deadlocks.

**The Why:** A zero-copy parser operating on raw byte spans and using custom Arena memory is mathematically fast, but structurally dangerous. The C++ compiler cannot statically verify lifetime bounds across injected Arenas. We must mandate dynamic instrumentation to mathematically prove the pipeline is safe from memory and concurrency defects.

### [TEST-ANALYSIS-STATIC]

**The Rule:** The Continuous Integration (CI) pipeline must enforce automated static analysis as a strict gating mechanism on all code contributions. The analysis must be configured to statically detect lifetime/borrowing violations, enforce modern C++ idioms, and flag dead code or excessive cyclomatic complexity. The configuration profiles dictating these checks must be explicitly version-controlled alongside the codebase. Tooling choices (e.g., `clang-tidy`, `cppcheck`) may evolve, but the automated enforcement gate must remain absolute.

**The Why:** Catching semantic bugs, style violations, and potential undefined behavior at compile-time prevents easily avoidable defects from ever reaching the dynamic testing phases (like sanitizers or fuzzing). Treating static analysis as a strict, automated pipeline gate ensures a uniform baseline of structural code quality without relying on human reviewers to manually spot hidden C++ footguns.

### [TEST-STYLE-AUTOMATED]

**The Rule:** The codebase strictly defers to the C++ Core Guidelines for naming and layout conventions. Human code reviews must never involve debates about code style, indentation, or bracket placement. Style compliance must be enforced entirely by automated CI mechanisms.

**The Why:** Delegating 100% of stylistic checks to automated tooling reclaims thousands of hours of engineering time. Pull Request reviews must focus entirely on architecture, memory safety, and logical correctness, never on syntax formatting.

### [TEST-PERFORMANCE-DETERMINISTIC]

**The Rule:** The CI pipeline must enforce performance regression testing using deterministic instruction-counting tooling (e.g., Callgrind) rather than wall-clock time. Performance limits must be hardcoded as constants in the test suite (e.g., `REQUIRE(instructions_executed < 15000)`). The CI pipeline must strictly fail if a code change exceeds these hardcoded instruction limits.

**The Why:** Wall-clock time fluctuates wildly in shared cloud CI environments, causing flaky tests. Instruction counting is mathematically deterministic. Comparing against hardcoded constants ensures performance tests act exactly like functional unit tests, preventing O(N2) regressions without false positives.

### [TEST-FUZZING-HOSTILE]

**The Rule:** The CI pipeline must integrate continuous fuzzing (e.g., `libFuzzer`, `AFL++`) targeting all public parser entry points that consume untrusted payloads. Fuzz targets must run with Memory and Undefined Behavior sanitizers enabled.

**The Why:** Unit tests only test the bugs a developer can imagine. Parsers are actively targeted by malicious actors using malformed edge-cases. Continuous fuzzing provides mathematical proof that the `[DESIGN-PAYLOAD-ISOLATION]` boundaries hold and that the SDK will safely return `expected` instead of crashing on poisoned data.
