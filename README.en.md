# Cay

A small AUR helper written in C. Only needs `libcurl` and `libgit2` at runtime.

## Features

- `-Ss` search the AUR (version, votes, popularity, description)
- `-Si` show package information, multiple packages at once
- `-S` install/reinstall (fresh PKGBUILD, shown before building)
- `-Syu` upgrade every installed AUR package; `--dry-run` previews the list
- `-G` download a PKGBUILD into the current directory only
- `-R` uninstall via `sudo pacman -Rns`
- `-Q` list foreign (AUR / manually installed) packages
- `-Sc` clean the build cache

### Options

| Option | Meaning |
| --- | --- |
| `--noconfirm` | never ask (also forwarded to makepkg/pacman) |
| `--no-review` | do not show PKGBUILD / diff before building |
| `--dry-run` | only print what would be done |
| `-h`, `--help` | help |
| `-V`, `--version` | version |

## Dependencies

- Arch Linux (`pacman`, `makepkg`)
- `libcurl`, `libgit2`, `gcc`, `make`

```bash
sudo pacman -S base-devel curl libgit2
```

## Build and install

```bash
make
sudo make install     # installs /opt/cay/cay
export PATH="/opt/cay:$PATH"
```

Or use the installer, which also sets up PATH:

```bash
./install.sh
```

Uninstall:

```bash
sudo ./uninstall.sh
```

## Usage

```bash
cay -Ss yay              # search
cay -Si yay paru         # package info
cay -S yay               # install / rebuild
cay -Syu                 # upgrade all AUR packages
cay -Syu --dry-run       # only list pending upgrades
cay -G yay               # download PKGBUILD to ./yay
cay -R yay               # uninstall
cay -Q                   # list foreign packages
cay -Sc                  # clean the cache
```

## Environment

| Variable | Default | Meaning |
| --- | --- | --- |
| `CAY_CACHE` | `$XDG_CACHE_HOME/cay` or `~/.cache/cay` | build directory |
| `CAY_AUR_URL` | `https://aur.archlinux.org` | AUR base URL (used by tests) |
| `NO_COLOR` | unset | disable colored output |

## Notes

- Packages are cloned into `~/.cache/cay/<name>` instead of the current directory;
  use `-G` when you want the PKGBUILD in the current directory.
- Every install/upgrade re-clones the repository, so the PKGBUILD is never stale.
- Before building, cay prints the PKGBUILD (new package) or a diff of the
  PKGBUILD and `.install` files against the cached copy (upgrade); `src/`, `pkg/`
  and other build artifacts are ignored. `--noconfirm` / `--no-review` skip
  the review.
- Requests identify themselves with a User-Agent. If the AUR answers with an
  HTML challenge page, cay reports an error instead of silently showing zero
  results.
- cay refuses to run as root; `makepkg` does not support it either.

## Limitations

- AUR dependencies are not resolved automatically (`makepkg -s` only handles
  repository dependencies). Install them with cay first.
- Versions are compared as strings, so VCS packages (`-git`, ...) are offered
  for an upgrade every time.
- `-Syu` matches `pacman -Qm` package names against the AUR; split/`-debug`
  packages without their own AUR entry are skipped.
- The PKGBUILD is only as trustworthy as your review of it.

## Tests

```bash
make test
```

The test suite uses `tests/mock_aur.py` to emulate the AUR RPC endpoint, so it
needs no network access and installs nothing.

## License

MIT
