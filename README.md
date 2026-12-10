<!-- Describe the shield HUD and its installation and authoring requirements. -->
# Shield Lifecycle HUD

Shows your Gunner's Shield Generator in the stock cooldown column during a mission. A full icon means it is ready. The bright green fill drains while your shield is active, then the icon stays empty as the generator flies back. The original cooldown display takes over when recharging begins.

![The shield icon at full charge, partway through deployment, during return, and while recharging](media/shield-lifecycle-preview.png)

## Install

Import the release ZIP into MINT or a compatible loader that starts local `InitCave` Blueprints. Install it on each player who wants the HUD. The host can keep the original game content.

## Build

Run `pwsh -File scripts/Build-Pak.ps1` with PowerShell 7.4 or later, Unreal Engine 4.27.2, and its supported Windows C++ toolchain. Use `-EngineRoot` and `-BuildRoot` to change the default paths. The game supplies the stock HUD and shield icon at runtime.
