# Third-party notices

This repository and its release assets redistribute the mpv runtime. The
application source itself is not published here.

## mpv / libmpv

- Binary: `libmpv-2.dll`
- Version: `v0.42.0-303-gaf4a2cd74`
- Copyright: mpv / MPlayer / mplayer2 projects. See `mpv-Copyright.txt`.
- Upstream source: https://github.com/mpv-player/mpv/tree/af4a2cd74

mpv is free software. Its default build is licensed under the GNU General
Public License, version 2 or later (GPL-2.0-or-later). libmpv can also be built
under the GNU Lesser General Public License, version 2.1 or later
(LGPL-2.1-or-later) with `--enable-lgpl`. Both license texts are included:

- `LICENSE-GPL-2.0.txt`
- `LICENSE-LGPL-2.1.txt`
- `mpv-Copyright.txt`

The DLL is an unmodified upstream build. libmpv embeds FFmpeg and other
libraries; their notices are covered by the mpv `Copyright` file and the
upstream sources at the links above.

### Corresponding source

The corresponding source for mpv is the upstream tree at the commit above
(https://github.com/mpv-player/mpv) and FFmpeg (https://ffmpeg.org). Written
offer: the distributor of this binary will provide the complete corresponding
source and build configuration on request.

## xuper_mpv addon

`src/addon.cpp` is part of the Xpr-DL project. Copyright belongs to its
author. It is published here so the addon can be inspected and built locally.

## No warranty

The binaries are provided as-is, without warranty of any kind.
