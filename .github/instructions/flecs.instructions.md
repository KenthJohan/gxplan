---
description: "Use when working with Flecs ECS APIs, C systems and queries, .flecs scripts, component/system/observer refactoring, or Flecs REST debugging."
---
# Flecs Guidelines

## Systems and Queries

- In Flecs systems, `ecs_field(it, Type, index)` uses the term order from `.query.terms` (0-based). If you add or reorder terms, update all field indices in the callback to match.
- In Flecs systems, prefer bringing dependency data in through query terms and `ecs_field(...)` instead of calling `ecs_get(...)` inside the callback when the data can be declared in the system signature.

## Flecs Namespace Mapping

- When a module sets a name prefix with `ecs_set_name_prefix`, use the corresponding namespace form in Flecs scripts.
- For example, a hypothetical prefix such as `ExampleModule` maps to the script namespace `example.module`; a C symbol such as `ExampleModulePosition` would be referenced as `example.module.Position`.
- When locating or renaming symbols, check both the C name and the namespace-qualified Flecs script name.

## Refactoring Across C and Flecs Script

- When renaming a component/system/observer in C, update all C declarations/definitions/usages first (`*.h`, `*.c`).
- Then update Flecs script references in `*.flecs` files using the namespace form from the module prefix.
- Search for both old and new names in C and in scripts; use hypothetical names in examples rather than assuming a project's module or symbols.
- After edits, run the project's documented build command to validate compile-time changes.

## Debugging with the Flecs REST API

- If an application enables `EcsRest`, use its configured REST endpoint to inspect live ECS state when that can clarify behavior. Do not assume a particular port; check the app configuration or startup output.
- Entity paths use `/` as the separator, not `.` (for example, `parent.child` becomes `parent/child`).
- Example request shapes, with `<host>`, `<port>`, `<path>`, `<module>`, and `<Component>` standing in for project-specific values:

```sh
curl -s http://<host>:<port>/
curl -s http://<host>:<port>/entity/<path>
curl -s 'http://<host>:<port>/query?expr=<module>.<Component>(%24this)'
```

- To test a component value, use the relevant REST endpoint and substitute the actual entity path, component name, and value:

```sh
curl -s -X PUT -G http://<host>:<port>/component/<path> \
  --data-urlencode 'component=<module>.<Component>' \
  --data-urlencode 'value={"field":"example"}'
```

- Other useful endpoints may include `/component/<path>`, `/world`, and `/components`; consult the Flecs REST API version used by the project.
- Compare source values with derived values to locate where a chain of updates stops.
- Script templates react to component changes when loaded as managed scripts (for example, with `ecs_script` and a filename). If C code writes component data directly, notify Flecs with `ecs_modified_id` so dependent systems and scripts can observe the change.
