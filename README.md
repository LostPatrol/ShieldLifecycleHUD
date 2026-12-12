<!-- Describe the shield HUD and its installation and authoring requirements. -->
# Shield Lifecycle HUD

![Shield Lifecycle HUD cover showing Ready, Active, Returning, and Recharging](media/shield-lifecycle-modio-cover.png)

Shows your Gunner's Shield Generator in the stock cooldown column during a mission. The ready icon pulses from the original full-charge color. The bright green fill drains while your shield is active, then the icon shows the original empty appearance as the generator flies back. The original cooldown display takes over when recharging begins.

When your last shield returns, the icon pulses a muted brick red every 1.2 seconds until you resupply. Only the color changes. The icon stays at its original size and opacity throughout the pulse.

If you use [Centered Power Attack Cooldown](https://mod.io/g/drg/m/centered-power-attack-cooldown), the shield appears at your saved position before the first power attack or shield throw. Both icons share the same cooldown column.

## Shield cycle

![Animated shield cycle showing the green fill draining and the native charge filling back up](media/shield-lifecycle-cover.png)

## Install

Import the release ZIP into MINT or a compatible loader that starts local `InitCave` Blueprints. Install it on each player who wants the HUD. The host can keep the original game content.

## Build

Run `pwsh -File scripts/Build-Pak.ps1` with PowerShell 7.4 or later, Unreal Engine 4.27.2, and its supported Windows C++ toolchain. Use `-EngineRoot` and `-BuildRoot` to change the default paths. The game supplies the stock HUD and shield icon at runtime. Centered Power Attack Cooldown is optional and is not required to build the Pak.
