# AUR packaging

Two packages are prepared, mirroring each other:

| Directory | AUR package | Source |
|---|---|---|
| `v4w4l/` | `v4w4l` | release tarball of the git tag `v1.0.0-rc2` |
| `v4w4l-git/` | `v4w4l-git` | `git+https://github.com/MC-DALIU/v4w4l.git` |

Both build with CMake/Ninja, run the CTest suite in `check()` and install with
`-DCMAKE_INSTALL_PREFIX=/usr`.

## Publishing (needs an AUR account with an SSH key)

```bash
# one-time: register your SSH public key at https://aur.archlinux.org/account
# then, for the release package:
git clone ssh://aur@aur.archlinux.org/v4w4l.git
cp packaging/aur/v4w4l/{PKGBUILD,v4w4l.install,.SRCINFO} v4w4l/
cd v4w4l
git add -A && git commit -m "initial upload: v4w4l 1.0.0rc2"
git push

# and the VCS package:
git clone ssh://aur@aur.archlinux.org/v4w4l-git.git
cp packaging/aur/v4w4l-git/{PKGBUILD,v4w4l-git.install,.SRCINFO} v4w4l-git/
cd v4w4l-git
git add -A && git commit -m "initial upload: v4w4l-git"
git push
```

Update `.SRCINFO` after any PKGBUILD change with `makepkg --printsrcinfo > .SRCINFO`.

## Verified locally

- `makepkg -f` for `v4w4l` produced `v4w4l-1.0.0rc2-1-x86_64.pkg.tar.zst` (362 KB) with
  `/usr/bin/{v4wd,v4w-gui}`, the systemd user unit, desktop entry, icon, AppStream
  metadata and docs.
- `ctest` inside the package build tree: 15/15 passed.
