# DDNet iOS: separate touch menu, Aim, Visuals and Hammer 360

Based on femboypig/ddnet-ios commit 24b86e2. Original licensing and credits remain in licence.txt and the source files.

## Touch menu

The bundled touch_controls.json preserves all 20 buttons supplied by the user and appends a CHEAT button at the top center. The button executes +assist_menu and opens a separate centered window over the game, with its own header, shadow, close button and Aim / Visuals tabs. It does not open the standard settings page. Controls scroll vertically on smaller screens; wide screens use two columns. A fallback launcher is available under Settings → Cheat.

When upgrading an existing installation, the first launch adds the CHEAT button to the saved touch layout without replacing existing controls. The migration runs once and saves its version, so later deliberate button edits/deletions remain respected. Importing the supplied JSON also provides the complete updated layout.

Menu settings are saved on closing the separate window. The menu uses existing touch input, color picker and scrolling widgets, including their popup handling. The Russian translation includes the new controls.

## Aim

Enable aim assistance and select fire and/or hook. Full FOV: 1–180 degrees; maximum range: 50–2000 world units. Aim activates when firing or launching a hook, preserving the manual touch stick and camera. Existing flying/attached hooks are not redirected. Gun/grenade trajectories use server tuning, projectile drop and optional linear target prediction. DDNet laser/shotgun and melee use their weapon reach. Bounces and teleporter paths are not predicted.

## Auto hammer 360

Independent enable switch, automatic hammer selection toggle, and radius slider (5–63 world units). Scans all directions, chooses the closest interactable active tee inside the configured radius, aims at its predicted next-tick position, then generates a fire press. No firing while frozen, paused, spectating, disconnected or in a menu. The initial hook launch and new manual weapon-switch commands take priority.

Hit eligibility uses the server hammer geometry: muzzle offset = 0.75 × tee radius; query radius = 0.5 × tee radius plus the target tee's proximity radius. With the normal tee radius of 28, the maximum center distance is strictly below 63. Both the current activation radius and predicted hit geometry must pass. Server reload prediction and hammer tuning delay gate repeated swings. This does not extend server weapon reach. Target acceleration, packet loss and server corrections can change the result after the prediction.

Automatic presses use a separate modulo fire counter. The raw touch/key counter is restored after each snapshot, and automatic release edges are sent when the target disappears or automation stops. Manual presses/releases, held manual fire, counter wrap and dummy switching retain their own state.

## Visuals and colors

Master visuals toggle; FOV cone; hammer radius circle; selected target highlights; player boxes; lines to interactable tees. Colors and alpha can be changed for the FOV, hammer circle, markers, menu accent and menu background. Reset colors restores the defaults. Visuals draw existing client snapshots; they do not change server visibility or interaction rules.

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
python3 tests/touch_config.py
```

Publish verified IPA is a separate workflow. Supply a successful build run ID, a new release tag, and the verified IPA SHA-256. It downloads that exact build, verifies the digest, extracts its touch_controls.json and publishes both files using the repository-scoped Actions token.
