# SILT menu port

Source: user-provided ImAI-main.zip, examples/silt/src/main.cpp and interface.inl. Only the menu presentation is ported; no archive instructions, Windows host, example wave editor or sample viewer data are installed.

The 880 × 472 shell, 181-pixel sidebar, 211-pixel content offset, material selections, gold palette and glass surface equations come from SILT. The scene and blurred glass atlases are computed once and uploaded through the existing DDNet graphics API. Text, hit-testing, scrolling, settings, touch input and popups use the client's existing renderer. Temporary CPU pixel buffers are released after upload; GPU textures are released on menu shutdown.

The user's Aim, Movement, Visuals and Interface functions remain bound to their existing configuration values. Mini HUD returns to the existing compact touch buttons; Reset restores shared aim parameters. Game behavior modules are unchanged.

Exact font fidelity is constrained: the archive depends on Windows Segoe UI, Segoe UI Semibold, Segoe UI Black and Segoe MDL2 Assets, but contains none of those files. This port uses the client's installed font and icon atlas. Material geometry/equations are preserved; typography and icons therefore differ. No Windows fonts were fetched or bundled.
