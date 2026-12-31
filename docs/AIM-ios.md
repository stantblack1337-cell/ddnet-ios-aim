# DDNet iOS: separate touch menu, Aim, Visuals and Hammer 360

Based on femboypig/ddnet-ios commit 24b86e2. Original licensing and credits remain in licence.txt and the source files.

## SILT interface

The menu presentation is ported from the user-provided ImAI-main.zip SILT example. It uses the original 880 × 472 shell, wide 181-pixel sidebar, gold palette and procedural Matte / Glass / Satin surface equations. The four pages retain the client's own Aim, Movement, Visuals and Interface controls. Gameplay modules and the supplied touch layout are unchanged.

See [SILT port notes](SILT-port.md) for scope and renderer integration. Exact typography differs because the archive does not include its Windows Segoe UI and Segoe MDL2 Assets fonts; the client font and icon atlas provide the cross-platform fallback.

## Independent functions and touch buttons

There is no master aim or visuals switch. Fire aim, hook aim, silent laser and auto hammer each have their own enable control in the Aim tab. Fire, hook and laser share FOV (1–360 degrees), maximum distance (50–2000) and prediction settings. Hammer keeps its physical activation sector and radius. Each visual indicator is independently configurable.

The bundled touch layout preserves the user's original 20 controls and adds seven compact buttons: MENU, FIRE, HOOK, LSR, HMR, AF and CHN. They open the menu or toggle only the named function. Active states are shown in the accent color; CHN restores the previously selected chain style. The Interface tab controls button visibility and opacity and provides an interactive preview. Positions can be edited in the normal touch-layout editor.

A one-time migration adds missing buttons to existing saved layouts, preserves custom positions and updates only the unmodified legacy menu button. Later intentional deletions remain respected. Old master configuration values are read only for migration; they do not gate runtime functions. Menu settings save on close and button toggles save immediately.

## Aim and silent laser

Fire aim activates on manual firing; hook aim activates on initial hook launch. Existing flying or attached hooks are not redirected. Gun/grenade prediction uses server tuning and projectile drop. The silent laser corrects only the outgoing aim while firing the laser; the local crosshair, touch stick, camera and weapon-facing direction remain manual. Walls, server range, collision teams and intervening characters are checked. Bounce and teleporter shots are not reconstructed.

## Avoid freeze

Uses isolated movement simulations of the engine's predicted characters and copied switch state. Simulation copies do not modify the source world's parent/child links, prediction caches or map. The final outgoing aim and held weapon actions are included in the forecast, with a 256-entity simulation budget. Only ordinary direction/jump inputs are adjusted; no position rewriting, teleporting or changes to freeze state are sent to the server.

Settings: enable; prediction horizon 80–800 ms (4–40 ticks); safety margin 0–24; counter-steering; optional jumps; operation while hooking; prediction path visualization. The default Balanced profile uses 320 ms prediction, safety margin 8, counter-steering, optional jump comparison and evaluation while hooking. Soft uses 180 ms, margin 3 and coasting; Rescue uses 600 ms, margin 14 and permits emergency hook release. All settings can be edited independently. Input evaluations are cached within each actual predicted-world tick and invalidated by all input fields, velocity, position and relevant settings. Swept checks cover the safety margin along the complete segment, including edge midpoints. Manual hook/jump state is restored after composing outgoing assistance input. The baseline path is left unchanged when it is safe; at most twelve alternatives are compared when freeze is predicted. Low-cost safe inputs are preferred; a partially safe input must improve time-to-danger by the configured one to six ticks.

Game/front/switch freeze, deep-freeze and live-freeze tiles are evaluated, including active switch states and crossed tiles. Already frozen, super/invincible, spectator, paused and menu states are not controlled. External projectiles, unpredicted pushes, server corrections, changed switches and unavoidable falls can still cause freeze. This is movement assistance rather than immunity.

## Auto hammer sector

Independent enable switch, automatic hammer selection toggle, and radius slider (5–63 world units). The independent sector angle is configurable from 1 to 360 degrees, centered on the manual aim direction. At 360 degrees it scans all directions. It chooses the closest interactable active tee inside both the sector and configured radius, aims at its predicted next-tick position, then generates a fire press. No firing while frozen, paused, spectating, disconnected or in a menu. The initial hook launch, new manual weapon-switch commands, and manual fire with another weapon take priority. Automatic hammer selection does not interrupt held laser/gun fire.

Hit eligibility uses the server hammer geometry: muzzle offset = 0.75 × tee radius; query radius = 0.5 × tee radius plus the target tee's proximity radius. With the normal tee radius of 28, the maximum center distance is strictly below 63. Both the current activation radius and predicted hit geometry must pass. Server reload prediction and hammer tuning delay gate repeated swings. This does not extend server weapon reach. Target acceleration, packet loss and server corrections can change the result after the prediction.

Automatic presses use a separate modulo fire counter. The raw touch/key counter is restored after each snapshot, and automatic release edges are sent when the target disappears or automation stops. Manual presses/releases, held manual fire, counter wrap and dummy switching retain their own state.

## Hook chain effects

Hook effects are attached to the actual interpolated hook position in RenderHook, including hooks attached to players. Original leaves the chain unchanged; Crimson tints the head and links and adds a restrained energy ribbon; Prism cycles its hue; Pulse adds travelling highlights and an endpoint ring. Width, speed, opacity, color and application to other visible players are adjustable. The effects respect normal hook visibility, team alpha and screen clipping. Geometry and pulse counts are bounded; rendering never changes hook physics. A live preview is included on the Visuals page.

## Visuals and colors

Individual indicators include shared aim FOV, hammer sector, target markers, player frames, connection lines, velocity, reticle and predicted paths. Colors and alpha are editable in Interface; chain appearance is editable in Visuals. These draw client snapshots and do not change server visibility or interaction rules.

## Build and verification

Actions → Build iOS Client (IPA) → Run workflow. Default runner: macos-15-intel; configuration: Release. The default builds an arm64 device IPA. Optional simulator build remains available. ddnet-libs is pinned by its submodule commit.

```sh
git submodule update --init --recursive
rustup target add aarch64-apple-ios
scripts/ios/cmake_ios.sh device DDNet org.ddnet.client Release build-ios-device
```

The workflow checks aiming trajectories, hammer hit geometry in every direction, manual/automatic fire-counter transitions, and the touch layout. It then builds, packages and statically validates the IPA. An ad-hoc signature is used, without an Apple provisioning profile.

```sh
c++ -std=c++20 -Wall -Wextra -Werror -Isrc tests/aim_math.cpp -o build-aim-test
./build-aim-test
c++ -std=c++20 -Wall -Wextra -Werror -Isrc tests/hammer.cpp -o build-hammer-test
./build-hammer-test
c++ -std=c++20 -Wall -Wextra -Werror -Isrc tests/assist.cpp -o build-assist-test
./build-assist-test
python3 tests/touch_config.py
```

Publish verified IPA is a separate workflow. Supply a successful build run ID, a new release tag, and the verified IPA SHA-256. It downloads that exact build, verifies the digest, extracts its touch_controls.json and publishes both files using the repository-scoped Actions token.

Inspect native compact menu builds the same C++ interface on Linux/OpenGL, captures all four pages in English and Russian, exercises independent function commands with the obsolete master disabled, and checks color-alpha persistence across restart. This is separate from the arm64 iOS package build and physical-device gameplay testing.

## Defensive PvP settings (04)

PvP braking compares adaptive counter-steering against fixed-direction plans. Fast motion and enemy hooks extend the forecast to at least 600 ms. Existing predicted projectiles, lasers, draggers and plasma are copied into the isolated forecast; source-world parent links remain untouched. Searches stay bounded by entity and candidate budgets. They cannot forecast a hit that the client has not observed.

Rescue hook is independently enabled. It tests reachable solid walls with the real hook collision query, rejects no-hook and teleporter surfaces, and simulates up to six candidates. It changes outgoing hook/aim only when the predicted path improves safety, never during firing or a manual hook command. A selected anchor is held until recovery, cancellation or the configured timeout (400–2500 ms). It uses normal server hook reach and force; it does not cancel server knockback or grant freeze immunity.

Nebula and Orbit replace the local chain links with tapered, smoothly animated paired strands, soft glow and fading travelling glints. Geometry uses fixed bounds and interpolated hook endpoints; animation is based on continuous render time. Original, Crimson, Prism and Pulse remain selectable. Other-player effects remain opt-in.
