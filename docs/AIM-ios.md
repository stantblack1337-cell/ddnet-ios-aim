# DDNet iOS Aim build

Based on femboypig/ddnet-ios commit 24b86e2. Original licensing and credits remain in licence.txt and the source files.

Open Settings → Aim using the on-screen back button. Enable aim assistance, choose fire/hook, and set the full FOV angle (1–180 degrees) and maximum distance (50–2000 world units). Defaults: disabled, 30 degrees, range 800. Settings persist in settings_ddnet.cfg.

Assistance is active while fire is held or when launching a hook. Hook takes priority over firing. Spectator, chat, menu, paused and disconnected states do not assist. Existing attached/travelling hooks are not redirected. Targets must have an active character snapshot and be in the local DDNet interaction team; solo players are excluded. Candidates behind blocking map geometry are rejected. The closest angular candidate inside FOV wins. The cone represents the configured maximum range; weapon/hook reach can reduce effective range.

Gun and grenade aim uses server tuning, muzzle offset and gravity compensation, with optional linear target movement prediction. Hook uses server hook speed and range. DDNet shotgun and laser use direct aim with laser reach; hammer uses melee reach. Ninja dash is not redirected. Bounces, teleporter paths, future changes of target acceleration, and intervening players are not predicted. No automatic firing is added. Real-device accuracy and touch behavior require play testing.

The full FOV is centered on the manually aimed direction. Assistance changes outgoing aim only, preserving the manual touch stick and camera. Configuration keys: cl_aim_enabled, cl_aim_fire, cl_aim_hook, cl_aim_fov, cl_aim_range, cl_aim_show_fov, cl_aim_prediction.

## Build

Use Actions → Build iOS Client (IPA) → Run workflow, runner macos-15-intel (default) or macos-26 (ARM), Release. Source dependencies are pinned by the ddnet-libs submodule. The workflow builds for arm64 devices and packages DDNet.ipa; the optional simulator build includes a launch smoke test. The default build creates the device IPA only.

Local macOS build:

```sh
git submodule update --init --recursive
rustup target add aarch64-apple-ios
scripts/ios/cmake_ios.sh device DDNet org.ddnet.client Release build-ios-device
```

The IPA receives an ad-hoc signature, not an Apple device provisioning signature. Installation on a standard iPhone requires signing with an appropriate Apple provisioning profile, for example through a sideloading tool. The unsigned/ad-hoc package alone cannot be installed directly on a stock device.

Math regression test:

```sh
c++ -std=c++20 -Wall -Wextra -Werror -Isrc tests/aim_math.cpp -o build-aim-test
./build-aim-test
```
