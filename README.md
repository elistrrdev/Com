<p align="center">
  <img src="assets/logo.png" alt="Com" width="140">
</p>

<p align="center">
  Minecraft 1.7.10 and 1.8.9, clean and ready to play.
</p>

## What it does

Com is a native Windows launcher for Minecraft Java Edition 1.7.10 and 1.8.9. It keeps all of its files sorted inside `%APPDATA%\Com-Client`, completely separate from `.minecraft`, and handles downloading Java 8, game versions, assets and libraries for you.

- **Accounts** - sign in with your Microsoft account using a device code or QR code. Tokens are stored encrypted with Windows DPAPI, so only your Windows user can read them. Your password is never asked for.
- **Versions** - switch between Minecraft 1.8.9 and 1.7.10 straight from the launch button, which also shows the download progress.
- **Servers** - check live player counts, add your servers and launch straight into them, also from the icons on the Home page. The list is the same as in the game (`servers.dat`).
- **Settings** - control RAM allocation, preallocation, resolution, fullscreen, JVM arguments, custom launch commands, launcher behavior and directories, plus quick reset tools.
- **Discord status** - shows your Com activity in Discord while the launcher or game is running. It can also show only that Com Client is open, or nothing.
- **About** - launcher version, Java version, your CPU/RAM/GPU specs and shortcuts to logs and resources, in the settings.

Com runs without admin rights, has no telemetry and only talks to Microsoft, Mojang, GitHub (for updates and the latest license), Azul or Adoptium (for Java 8), the servers in your list and Discord on your PC. The exact list is in section 8 of the [license](LICENSE).

## Install

Download `Com-Installer.exe` from the [releases](https://github.com/elistrrdev/Com/releases) and run it. Setup pulls the latest license from GitHub, installs Com into `C:\Program Files\Com-Client`, adds the shortcuts you choose and registers an uninstaller in Apps and Features.

After that Com keeps itself up to date. When a new version tag is out, Com installs it on its own the next time it starts. Windows asks for admin rights for the update, the same as for the first install.

Requires Windows 10 or 11 (64-bit) and an internet connection during setup.

## Good to know

- Windows may show "Windows protected your PC" because the installer is not code signed yet. Click **More info** and then **Run anyway**.
- Com keeps its own game directory in `%APPDATA%\Com-Client\game` and does not share worlds, packs or configs with `.minecraft`.
- Com downloads and manages Java 8 in `%APPDATA%\Com-Client\jre\java8` so 1.7.10 and 1.8.9 run cleanly even if another Java version is installed on your PC.
- Com runs with its own built-in `Com-Mod` and `Com-Optimizer` rather than Forge or third-party mod folders.

## Community

Need help or want to follow updates? Join the [Com Client Community Discord](https://discord.gg/8wnFXB8RpC).

## Source

The code is public so anyone can see what Com does with their PC and their accounts. That does not make it open source: Com is proprietary and all rights are reserved. Please read the [license](LICENSE) before using it.

Com is not affiliated with, endorsed by or connected to Mojang Studios or Microsoft.

<sub>Copyright (c) 2026 elistrrdev. All rights reserved.</sub>