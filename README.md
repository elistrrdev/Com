<p align="center">
  <img src="assets/logo.png" alt="com" width="140">
</p>

<p align="center">
  Minecraft 1.7.10 and 1.8.9, clean and ready to play.
</p>

## What it does

com is a native Windows launcher for Minecraft Java Edition 1.7.10 and 1.8.9. It keeps all of its files sorted inside `%APPDATA%\com-client`, completely separate from `.minecraft`, and handles downloading Java 8, game versions, assets and libraries for you.

- **Accounts** - sign in with your Microsoft account using a device code or QR code. Tokens are stored encrypted with Windows DPAPI, so only your Windows user can read them. Your password is never asked for.
- **Versions** - switch between Minecraft 1.8.9 and 1.7.10 straight from the launch button.
- **Servers** - check live player counts, add your servers, launch straight into them and sync your list with in-game `servers.dat`.
- **Settings** - control RAM allocation, preallocation, resolution, fullscreen, JVM arguments, custom launch commands, launcher behavior and directories, plus quick reset tools.
- **Discord status** - shows your com activity in Discord while the launcher or game is running.
- **About** - launcher version, detected Java version, your CPU/RAM/GPU specs and shortcuts to logs and resources.

com runs without admin rights, has no telemetry and only talks to Microsoft, Mojang, GitHub (for updates and the latest license) and Discord on your PC. The exact list is in section 8 of the [license](LICENSE).

## Install

Download `com-Installer.exe` from the [releases](https://github.com/elistrrdev/com/releases) and run it. Setup pulls the latest license from GitHub, installs com into `C:\Program Files\com-client`, adds the shortcuts you choose and registers an uninstaller in Apps and Features.

After that com keeps itself up to date. When a new version is out, com installs it on its own the next time it starts. Windows asks for admin rights for the update, the same as for the first install.

Requires Windows 10 or 11 (64-bit) and an internet connection during setup.

## Good to know

- Windows may show "Windows protected your PC" because the installer is not code signed yet. Click **More info** and then **Run anyway**.
- com keeps its own game directory in `%APPDATA%\com-client\game` and does not share worlds, packs or configs with `.minecraft`.
- com downloads and manages Java 8 in `%APPDATA%\com-client\jre` so 1.7.10 and 1.8.9 run cleanly even if another Java version is installed on your PC.

## Source

The code is public so anyone can see what com does with their PC and their accounts. That does not make it open source: com is proprietary and all rights are reserved. Please read the [license](LICENSE) before using it.

com is not affiliated with, endorsed by or connected to Mojang Studios or Microsoft.

<sub>Copyright (c) 2026 elistrrdev. All rights reserved.</sub>