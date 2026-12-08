"""Read the replay locations and player identity from a local Slippi installation."""

import configparser
import ctypes
import json
import os
from pathlib import Path


def documents_directory():
    if os.name == "nt":
        path = ctypes.create_unicode_buffer(260)
        # CSIDL_PERSONAL follows a Documents folder redirected to OneDrive or another disk.
        if ctypes.windll.shell32.SHGetFolderPathW(None, 5, None, 0, path) == 0 and path.value:
            return Path(path.value)
    return Path.home() / "Documents"


def _object(path):
    try:
        value = json.loads(path.read_text(encoding="utf-8-sig"))
    except (OSError, ValueError):
        return {}
    return value if isinstance(value, dict) else {}


def discover_slippi(documents=None, roaming=None):
    documents = Path(documents) if documents is not None else documents_directory()
    roaming = roaming or os.environ.get("APPDATA")
    settings = {}
    code = ""
    dolphin_path = None
    if roaming:
        launcher = Path(roaming) / "Slippi Launcher"
        value = _object(launcher / "Settings").get("settings")
        if isinstance(value, dict):
            settings = value
        netplay = ["netplay-beta", "netplay"] if settings.get("useNetplayBeta") else ["netplay", "netplay-beta"]
        for folder in netplay:
            user = launcher / folder / "User"
            if not dolphin_path:
                config = configparser.ConfigParser(interpolation=None, strict=False, allow_no_value=True)
                try:
                    config.read(user / "Config" / "Dolphin.ini", encoding="utf-8-sig")
                    dolphin_path = (config.get("Slippi", "ReplayDir", fallback="") or
                                    config.get("Core", "SlippiReplayDir", fallback=""))
                except (OSError, ValueError, configparser.Error):
                    pass
            identity = _object(user / "Slippi" / "user.json")
            value = identity.get("connectCode")
            if isinstance(value, str) and value.strip():
                code = value.strip()
                break

    primary = settings.get("rootSlpPath") or dolphin_path
    extras = settings.get("extraSlpPaths")
    folders = []
    for value in [primary, *(extras if isinstance(extras, list) else [])]:
        if isinstance(value, str) and Path(value).is_absolute() and value not in folders:
            folders.append(value)
    fallback = str(documents / "Slippi")
    if not folders or (Path(fallback).is_dir() and fallback not in folders):
        folders.append(fallback)
    return {"replay_dir": folders[0], "replay_dirs": folders[1:], "connect_code": code}
