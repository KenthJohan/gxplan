---
description: "Use when working with Flecs ECS APIs, C systems and queries, .flecs scripts, component/system/observer refactoring, or Flecs REST debugging."
---
# Flecs Guidelines

## Systems and Queries

- In Flecs systems, `ecs_field(it, Type, index)` uses the term order from `.query.terms` (0-based). If you add or reorder terms, update all field indices in the callback to match.
- In Flecs systems, prefer bringing dependency data in through query terms and `ecs_field(...)` instead of calling `ecs_get(...)` inside the callback when the data can be declared in the system signature.

## Flecs Namespace Mapping

- If a module calls `ecs_set_name_prefix(world, "AppDraw")`, Flecs script references should use the namespace form `app.draw`.
- Example: C component `AppDrawNameAtPositionRule` is referenced in script as `app.draw.NameAtPositionRule`.
- When checking script references, do not only search for the C symbol (`AppDraw...`). Also search for namespace-qualified script names (`app.draw...`).

## Refactoring Across C and Flecs Script

- When renaming a component/system/observer in C, update all C declarations/definitions/usages first (`*.h`, `*.c`).
- Then update Flecs script references in `*.flecs` files using the namespace form from the module prefix.
- For `AppDraw` symbols, include both searches during refactor validation:
  - Old/new C symbol names, such as `AppDrawPrintPositionalBinding` and `AppDrawNameAtPositionRule`.
  - Old/new script symbol names, such as `app.draw.PrintPositionalBinding` and `app.draw.NameAtPositionRule`.
- After edits, run `bake rebuild -r` from the repository root to validate compile-time changes.

## Debugging with the Flecs REST API

- Apps that set `EcsRest` on the world (for example `ecs_set(world, EcsRest, {.port = 0})`) expose a REST server on `http://localhost:27750` while running. Use it to inspect and modify live ECS state instead of guessing from code or scripts.
- Run the app in the background, check it responds with `curl -s localhost:27750/`, and stop it when done.
- Entity paths use `/` as the separator, not `.` (`parent.child` becomes `parent/child`).
- Read an entity and its component values: `curl -s localhost:27750/entity/<path>`
- Query entities by component (fully qualified names, `%24this` is `$this`): `curl -s 'localhost:27750/query?expr=<module>.<Component>(%24this)'`
- Set a component value to test a hypothesis, then restore it:

```sh
curl -s -X PUT -G localhost:27750/component/<path> \
  --data-urlencode 'component=<module>.<Component>' \
  --data-urlencode 'value={"field":1}'
```

- Other endpoints: `GET /component/<path>?component=<name>`, `GET /world`, `GET /components`. `GET /` lists examples.
- Typical use: compare a source value with the values derived from it to find where a chain of updates stops.
- Script templates only react to component changes when the script is loaded as managed (`ecs_script(world, {.filename = ...})`), and C code that writes a component field directly must call `ecs_modified_id` for them to see the change.
