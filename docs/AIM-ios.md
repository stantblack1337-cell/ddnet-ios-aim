# DDNet iOS: separate touch menu, Aim, Visuals and Hammer 360

Based on femboypig/ddnet-ios commit 24b86e2. Original licensing and credits remain in licence.txt and the source files.

## Crimson interface

Edition 02 replaces the original menu layout: a crimson/dark palette, a new brand header, compact two-line sidebar items, seven dedicated pages, bordered cards, inline descriptions, animated switches, aligned value chips and a live hook-effect preview. The pages are Aim, Laser, Hammer, Movement, Hook, Visuals and Appearance. The first launch migrates the former menu palette to Crimson; Appearance allows customization afterward.

## Touch menu

The bundled touch_controls.json preserves all 20 buttons supplied by the user and appends a CHEAT button at the top center. The button executes +assist_menu and opens a separate centered window over the game, with its own Crimson UI, sidebar navigation, consistent switch rows, value-aligned sliders and dedicated Aim, Laser, Hammer, Movement, Hook, Visuals and Appearance pages. It does not open the standard settings page. Controls scroll vertically on smaller screens; wide screens use two columns. A fallback launcher is available under Settings → Cheat.

When upgrading an existing installation, the first launch adds the CHEAT button to the saved touch layout without replacing existing controls. The migration runs once and saves its version, so later deliberate button edits/deletions remain respected. Importing the supplied JSON also provides the complete updated layout.

Menu settings are saved on closing the separate window. The menu uses existing touch input, color picker and scrolling widgets, including their popup handling. The Russian translation includes the new controls.

## Aim

Enable aim assistance and select fire and/or hook. Full FOV: 1–180 degrees; maximum range: 50–2000 world units. Aim activates when firing or launching a hook, preserving the manual touch stick and camera. Existing flying/attached hooks are not redirected. Gun/grenade trajectories use server tuning, projectile drop and optional linear target prediction. DDNet laser/shotgun and melee use their weapon reach. Bounces and teleporter paths are not predicted.

## Silent laser aim

Laser firing is controlled exclusively by its own enable switch, FOV (1–360 degrees), range and optional one-tick target prediction. It activates only while the user fires the laser. The general aim settings do not take over laser fire. The outgoing aim vector is corrected; the local crosshair, touch stick, camera and local weapon-facing direction remain manual. The actual laser ray and server interaction remain authoritative. Walls, server laser reach, collision teams and intervening characters are checked. Bounce shots and teleporter paths are not reconstructed.

## Avoid freeze

Uses isolated movement simulations of the engine's predicted characters and copied switch state. Simulation copies do not modify the source world's parent/child links, prediction caches or map. The final outgoing aim and held weapon actions are included in the forecast, with a 256-entity simulation budget. Only ordinary direction/jump inputs are adjusted; no position rewriting, teleporting or changes to freeze state are sent to the server.

Settings: enable; prediction horizon 80–800 ms (4–40 ticks); safety margin 0–24; counter-steering; optional jumps; operation while hooking; prediction path visualization. The default Balanced profile uses 320 ms prediction, safety margin 8, counter-steering, optional jump comparison and evaluation while hooking. Soft uses 180 ms, margin 3 and coasting; Rescue uses 600 ms, margin 14 and permits emergency hook release. All settings can be edited independently. Input evaluations are cached within each actual predicted-world tick and invalidated by all input fields, velocity, position and relevant settings. Swept checks cover the safety margin along the complete segment, including edge midpoints. Manual hook/jump state is restored after composing outgoing assistance input. The baseline path is left unchanged when it is safe; at most twelve alternatives are compared when freeze is predicted. Low-cost safe inputs are preferred; a partially safe input must improve time-to-danger by the configured one to six ticks.

Game/front/switch freeze, deep-freeze and live-freeze tiles are evaluated, including active switch states and crossed tiles. Already frozen, super/invincible, spectator, paused and menu states are not controlled. External projectiles, unpredicted pushes, server corrections, changed switches and unavoidable falls can still cause freeze. This is movement assistance rather than immunity.

## Auto hammer sector

Independent enable switch, automatic hammer selection toggle, and radius slider (5–63 world units). The independent sector angle is configurable from 1 to 360 degrees, centered on the manual aim direction. At 360 degrees it scans all directions. It chooses the closest interactable active tee inside both the sector and configured radius, aims at its predicted next-tick position, then generates a fire press. No firing while frozen, paused, spectating, disconnected or in a menu. The initial hook launch, new manual weapon-switch commands, and manual fire with another weapon take priority. Automatic hammer selection does not interrupt held laser/gun fire.

Hit eligibility uses the server hammer geometry: muzzle offset = 0.75 × tee radius; query radius = 0.5 × tee radius plus the target tee's proximity radius. With the normal tee radius of 28, the maximum center distance is strictly below 63. Both the current activation radius and predicted hit geometry must pass. Server reload prediction and hammer tuning delay gate repeated swings. This does not extend server weapon reach. Target acceleration, packet loss and server corrections can change the result after the prediction.

Automatic presses use a separate modulo fire counter. The raw touch/key counter is restored after each snapshot, and automatic release edges are sent when the target disappears or automation stops. Manual presses/releases, held manual fire, counter wrap and dummy switching retain their own state.

## Hook chain effects

Hook effects are attached to the actual interpolated hook position in RenderHook, including hooks attached to players. Original leaves the chain unchanged; Crimson tints the head and links and adds a restrained energy ribbon; Prism cycles its hue; Pulse adds travelling highlights and an endpoint ring. Width, speed, opacity, color and application to other visible players are adjustable. The effects respect the Visuals master toggle, normal hook visibility, team alpha and screen clipping. Geometry and pulse counts are bounded; rendering never changes hook physics. A live preview is included on the Hook page.

## Visuals and colors

Master visuals toggle; animated target brackets; optional local velocity arrow and manual reticle; corner player frames; unsafe baseline versus corrected path (safe paths use the configured color, still-unsafe paths remain orange); general FOV cone; independent laser cone; hammer activation sector; optional freeze prediction path; selected target highlights; player boxes; lines to interactable tees. Colors and alpha can be changed for the FOV, hammer circle, markers, menu accent and menu background, laser cone and prediction path. Reset colors restores the defaults. Visuals draw existing client snapshots; they do not change server visibility or interaction rules.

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

Inspect native control menu builds the simulator app and captures its seven pages through `assist_menu 0..6` after waiting for native component initialization. These are actual simulator captures, not a separate HTML mockup.

The longer horizon and stronger input options improve early braking opportunities, but there is no guarantee of rescuing every fall, strong external force or delayed server correction. Real gameplay and performance on the user’s device remain separate from compilation and static package checks.

Shared-interface verification can run on Linux/OpenGL with the same C++ menu implementation. The capture workflow checks all seven pages, Russian labels, native slider mouse input, color-picker presentation, scrolling and color-alpha persistence across a native restart. This is separate from the arm64 iOS package build.
