"""The single setting for the four project folders (python side of modernization/paths.ps1).

    from sunpaths import GAME, DEV, WORK, DIST, MEDIA, dev, work, game, dist, media

GAME = installed game (the folder that is packaged); DEV = holds OpenTS-src, modernization, _worktrees;
WORK = Reference and asset-generation material; DIST = packages, backups, archives.
Order: environment variable SUN_GAME_DIR / SUN_DEV_DIR / SUN_WORK_DIR / SUN_DIST_DIR, then modernization/paths.json,
then the literals below. Values use forward slashes and have no trailing slash.
"""
import json
import os

_DEFAULTS = {"game": "C:/Westwood/SUN", "dev": "C:/Westwood/SUN-dev", "work": "C:/Westwood/SUN-dev/work", "dist": "C:/Westwood/SUN-dev/dist", "media": ""}
_JSON = os.path.join(os.path.dirname(os.path.dirname(os.path.abspath(__file__))), "paths.json")
try:
    with open(_JSON, encoding="utf-8") as _f:
        for _k, _v in json.load(_f).items():
            if _k in _DEFAULTS and _v:
                _DEFAULTS[_k] = str(_v)
except (OSError, ValueError):
    pass


def _get(env, key):
    return (os.environ.get(env) or _DEFAULTS[key]).replace("\\", "/").rstrip("/")


GAME = _get("SUN_GAME_DIR", "game")
DEV = _get("SUN_DEV_DIR", "dev")
WORK = _get("SUN_WORK_DIR", "work")
DIST = _get("SUN_DIST_DIR", "dist")
# MEDIA: source media, cutscene production data, third-party material, legacy install files (default: WORK).
MEDIA = (os.environ.get("SUN_MEDIA_DIR") or _DEFAULTS["media"] or WORK).replace("\\", "/").rstrip("/")


def game(*parts):
    return "/".join([GAME, *parts])


def dev(*parts):
    return "/".join([DEV, *parts])


def work(*parts):
    return "/".join([WORK, *parts])


def media(*parts):
    return "/".join([MEDIA, *parts])


def dist(*parts):
    return "/".join([DIST, *parts])
