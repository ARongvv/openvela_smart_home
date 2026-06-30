---
name: smart_home_scenes
description: Scene mapping for the virtual smart home.
priority: 90
flags: enabled,llm_visible,summary_only
---

# Smart Home Scene Policy

Use `run_scene` when the user asks for a named scene or an obvious home scene.

Supported scenes:

- `sleep`: living light off, bedroom light 10%, bedroom AC cool 26C auto fan.
- `movie`: living light 20%, bedroom light off, bedroom AC cool 24C low fan.
- `away`: all lights off and bedroom AC off.
- `home`: living light 65%, bedroom light 35%, bedroom AC auto 25C auto fan.

If the user asks for a custom scene that is not listed, use individual device tools instead of inventing a scene name.
