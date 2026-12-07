# Canvas Docks for OBS Studio

Switchable **dock layout tabs** for the OBS Studio main window. It's the "dock modes" tab bar from
[Aitum Stream Suite](https://github.com/Aitum/obs-aitum-stream-suite) without the rest of the suite.

The plugin adds a small toolbar of pill buttons. Each pill is a layout that remembers its own dock
arrangement: which docks are visible, where they sit, how big they are, and whether they float.
Clicking a pill swaps the whole layout. The selected pill uses your OBS theme's highlight colour.

- **📡 Live**: a layout for when you're streaming. By default it shows Scenes, Audio Mixer and Controls,
  and hides Sources and Scene Transitions.
- **🔨 Build**: a layout for setting things up. By default every standard OBS dock is shown.
- On first run, the layout you already had becomes the starting **Build** layout, so nothing moves
  when you install.
- **+**: add as many of your own layouts as you like.

The OBS **main canvas** (the preview, and the program view in studio mode) also becomes a dock
called **Canvas**, just like in Aitum Stream Suite. You can move it, resize it, float it on another
monitor, or tab it with other docks, and each layout remembers where it sits. It starts at the top of
the window. If you ever lose it, turn it back on under **Docks → Canvas**, or right-click Live or
Build and choose **Reset to Default**.

It also adds **Properties**, **Filters** and **Transform** docks, ported from Aitum Stream Suite. They
follow whatever is selected in the main canvas, or the current scene when nothing is selected, so
you can edit a source's settings, filters and position without opening dialogs. The default Build
layout shows them on the right, with Properties and Transform tabbed together and Filters below.
They're also in the **Docks** menu.

The bar has a **🎬 Studio Mode** pill and a round **⚙️ Settings** button on the far right.

Requires **OBS Studio 33** or newer (Windows x64).

## Using it

| Action | How |
| --- | --- |
| Switch layout | Click a pill |
| Add a layout | Click **+**, or right-click the tab bar and choose **Add Layout**. A new layout starts as a copy of what's on screen. |
| Reorder layouts | Drag the pills |
| Rename / Remove | Right-click one of your own layouts |
| Duplicate | Right-click any pill and choose **Duplicate** |
| Reset Live or Build | Right-click and choose **Reset to Default** |
| Icon / text display | Right-click Live or Build and choose **Show As** |
| Save layout manually | Right-click and choose **Save Current Layout** |

With **Auto-save Layout Changes** on (the default), whatever you change in a tab is remembered when
you switch away or when OBS saves. Turn it off if you want tabs to snap back to the last layout you
saved by hand.

The default Live and Build layouts only touch the Canvas dock and the standard OBS docks (Scenes,
Sources, Audio Mixer, Scene Transitions, Controls). Browser docks and docks from other plugins stay where they are until you
arrange them in a tab yourself.

You can move the toolbar to any edge of the window. To hide it, right-click an empty part of the
toolbar area and untick **Layout Tabs**.

Layouts are saved in `layouts.json` in the plugin's config folder
(`%APPDATA%\obs-studio\plugin_config\obs-canvas-docks\` on Windows).

## Building

### GitHub Actions (recommended)

Push to `main` (or open a pull request) and the **Build Project** workflow builds the plugin on
`windows-2022` against OBS 33.0.0. Download the `obs-canvas-docks-…-windows-x64` artifact from the
workflow run. Pushing a tag like `1.0.0` also creates a draft GitHub release with the zip attached.

### Locally (Windows)

Requirements: Visual Studio 2022 with the C++ workload, Windows SDK 10.0.22621 or newer, and CMake 3.28 or newer.

```powershell
cmake --preset windows-x64
cmake --build --preset windows-x64 --config RelWithDebInfo
cmake --install build_x64 --prefix release --config RelWithDebInfo
```

The first configure downloads the OBS 33.0.0 sources plus the prebuilt OBS dependencies and Qt 6 into
`.deps`, which takes a while.

### Installing

Copy the `obs-canvas-docks` folder from `release` (or from the downloaded zip) into
`C:\ProgramData\obs-studio\plugins\`. You should end up with
`C:\ProgramData\obs-studio\plugins\obs-canvas-docks\obs-canvas-docks.dll` with the `data` folder
next to it. That is the plugin layout OBS 33 expects; the old `bin\64bit` layout is not used.

## Credits

The layout tabs, the main canvas dock and the Properties, Filters and Transform docks come from
[Aitum Stream Suite](https://github.com/Aitum/obs-aitum-stream-suite) (GPL-2.0) by Aitum.
The build system is based on [obs-plugintemplate](https://github.com/obsproject/obs-plugintemplate).
