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

## Installing

Download the files for your system from the [Releases](https://github.com/blushell/obs-canvas/releases)
page. Each platform has an installer and a manual-install archive. Close OBS before installing.

| System | Installer | Manual install |
| --- | --- | --- |
| Windows | `…-windows-x64-Installer.exe` | `…-windows-x64.zip` |
| macOS | `…-macos-universal.pkg` | `…-macos-universal.tar.xz` |
| Linux (x86_64) | `…-x86_64-linux-gnu.deb` | `…-x86_64-linux-gnu-manual.tar.xz` |

Manual install locations (OBS 33 plugin layout):

- **Windows**: extract the zip into `C:\ProgramData\obs-studio\plugins\`, giving
  `C:\ProgramData\obs-studio\plugins\obs-canvas-docks\obs-canvas-docks.dll` with the `data` folder next to it.
- **macOS**: extract the archive and move `obs-canvas-docks.plugin` into
  `~/Library/Application Support/obs-studio/plugins/`.
- **Linux**: extract the archive into `~/.local/share/obs-studio/plugins/`, giving
  `~/.local/share/obs-studio/plugins/obs-canvas-docks/obs-canvas-docks.so` with the `data` folder next to it.
  The `.deb` installs the plugin system-wide for OBS 33 (`/usr/lib/<arch>/obs-modules/plugins`).

The macOS installer isn't signed by Apple, so the first time you open it, right-click it and choose
**Open**.

## Building

### GitHub Actions

Every push to `main` builds the plugin for Windows and Linux against OBS 33. The files are attached
to the workflow run under **Artifacts**. macOS is only built for releases, because its runners can
take hours to start; run the **Dispatch** workflow to build it at any other time. Pushes that only
change `.md` files don't build, and a newer push cancels a build that's still going.

To make a release, change `"version"` in `buildspec.json` (for example to `1.0.1`) and push to `main`.
When all three builds pass, the workflow tags that commit `1.0.1` and creates a **draft** release
with all the files. Check it on the Releases page and click **Publish release**. Pushes that don't
change the version just build.

Versions must look like `1.0.1` (or `1.0.1-beta1` / `1.0.1-rc1` for a pre-release). Pushing a tag
yourself (`git tag 1.0.1 && git push origin 1.0.1`) also still makes a release.

### Locally (Windows)

Requirements: Visual Studio 2022 with the C++ workload, Windows SDK 10.0.22621 or newer, and CMake 3.28 or newer.

```powershell
cmake --preset windows-x64
cmake --build --preset windows-x64 --config RelWithDebInfo
cmake --install build_x64 --prefix release --config RelWithDebInfo
```

The first configure downloads the OBS 33.0.0 sources plus the prebuilt OBS dependencies and Qt 6 into
`.deps`, which takes a while.

## Credits

The layout tabs, the main canvas dock and the Properties, Filters and Transform docks come from
[Aitum Stream Suite](https://github.com/Aitum/obs-aitum-stream-suite) (GPL-2.0) by Aitum.
The build system is based on [obs-plugintemplate](https://github.com/obsproject/obs-plugintemplate).
