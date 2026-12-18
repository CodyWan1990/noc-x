# nx-picom

This directory contains the source needed to build a standalone compositor based on [picom v13](https://github.com/yshui/picom/tree/v13) at revision `d87a5ba3af7a9ee3c4e040ee29b2dea7e9e46317`. The upstream v13 tarball has SHA-256 `db9791a54255742c924ef82a6a882042636d61de0fa61bc14c5e56279cf5791c`. See [COPYING](COPYING), [LICENSES](LICENSES/) and [CONTRIBUTORS](CONTRIBUTORS). The Noc-X modifications are by CodyWan Kenobi and are released under the same MPL-2.0 and MIT terms.

From the noc-x build tree, run `meson compile -C build-release nx-picom` and launch `build-release/subprojects/nx-picom/src/nx-picom`. The install target provides `bin/nx-picom`. XRender and GLX are built in. The optional upstream D-Bus control interface is off by default.

The first run creates `~/.config/nx-picom/nx-picom.conf` under the XDG config home. Explicit `--config` paths take precedence. Shader and include lookups use the same private namespace.

The compositor owns the per-screen X selection `_NX_PICOM_BLUR_Sn` while running. Windows with instance class `noctalia` can set `_NX_PICOM_BLUR_REGION` to a list of CARDINAL/32 rectangles in local pixels (x, y, width, height). The renderer clips blur to their union and the window shape. An empty list disables blur. Missing properties retain ordinary picom behavior. The shell publishes regions independently of startup order.
