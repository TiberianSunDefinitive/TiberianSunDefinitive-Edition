---
title: The pipeline cache deletes the folders of older builds
category: fix
release: 26.12.13
targets:
- type: system
  id: rendering
  effect: changed
---

Each build keeps its compiled pipeline cache (Direct3D 12 and Vulkan) in its own folder under `%LOCALAPPDATA%\OpenTS\Cache\pso`, up to 64 MiB, and the folders of earlier builds were never removed, so the cache grew by up to 64 MiB with every release played. When the game starts it now deletes the cache files of the other folders there, except the most recently used one, so switching between renderers or graphics cards keeps its cache. It deletes only the cache's own files and removes a folder only when nothing else is left in it.
