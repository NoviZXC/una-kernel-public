# UNA Watch kernel

The firmware that runs on the UNA Watch. With it you can build the same kernel image that UNA Watch Ltd. releases, and install it on your watch.

Pull requests are welcome against `main`. To write apps for the watch, see the [UNA SDK](https://github.com/UNAWatch/una-sdk).

## What the build produces

| File | What it is | Install with |
| --- | --- | --- |
| `UnaWatch-Kernel_<version>.ota` | The kernel, encrypted for the watch's bootloader | The bootloader's USB drive, or the UNA app |
| `UnaWatch-Kernel_<version>.gld` | The same kernel, kept by the bootloader as the image to restore on a factory reset | The bootloader's USB drive |
| `UnaWatch-Kernel_<version>.hex` | Bootloader, shared C library and kernel together: the watch's whole flash | |

The `.ota` and `.gld` files are encrypted with the key in `una-bootloader/Software/Keys/SecurityKeys.pem`, which every UNA Watch's bootloader uses.

## Building

You need Docker and git. Clone the repository with its submodule, at the release you want:

```bash
git clone --recurse-submodules --branch v<version> https://github.com/UNAWatch/una-kernel-public.git
cd una-kernel-public
```

A fork may not have the release tags, and then `--branch v<version>` fails. To build from your fork, clone its default branch and fetch the tags from this repository:

```bash
git clone --recurse-submodules https://github.com/<your-account>/una-kernel-public.git
cd una-kernel-public
git fetch --tags https://github.com/UNAWatch/una-kernel-public.git
```

To build a release or another branch, check it out and update the submodule to match:

```bash
git checkout <tag or branch>
git submodule update --init --recursive
```

Then build it in the same container that UNA's releases are built in:

```bash
docker run --rm -v "$PWD:/workspace" xanderhendriks/stm32cubeide:16.0 bash -c \
    'apt-get update && apt-get install -y git && \
     git config --global --add safe.directory /workspace && \
     . /workspace/SDK/Utilities/Scripts/build-cube/find-cube.sh && \
     . /workspace/SDK/Utilities/Scripts/build-cube/una-version.sh \
       /workspace/Software/App/UnaWatch-CubeIDE/ && \
     /workspace/SDK/Utilities/Scripts/build-cube/build-cube.sh \
       /workspace/Software/App/UnaWatch-CubeIDE/'
```

The files above are written to `Exe/`. The build takes its version from git:

- With a release tag checked out, it is that release's version, such as `1.9.0`. If a release candidate and the final release are the same commit, it is the final release's version.
- After commits of your own, it is the nearest tag, the number of commits since it and your commit's hash, such as `1.9.0-2-4160d10`, then `-dirty` if you have uncommitted changes.

Commit your changes before you build. Changes made directly on a release tag may not show in the version, so the build can pass for the release.

Leave the version to the build: don't create tags of your own, which the build would use whatever their names, and don't set `BUILD_VERSION`. Crash reports are matched to releases by version, so a custom build with a release's version is mistaken for that release.

The build writes the version into `Software/App/UnaWatch-CubeIDE/.settings/org.eclipse.cdt.core.prefs` and rewrites `Software/App/UnaWatch-CubeIDE/.project`, and both count as changes; restore them with `git checkout -- Software/App/UnaWatch-CubeIDE/.settings Software/App/UnaWatch-CubeIDE/.project` before building again. That also discards your own changes to these files, such as a source file linked in `.project`, so commit those before you build.

A build of a release tag produces the same `.ota` as that release.

### Host unit tests

The kernel's unit tests run on your computer, without the watch. They need CMake and a C++17 compiler:

```bash
cmake -S Tests/Host -B build-host -DCMAKE_BUILD_TYPE=Debug
cmake --build build-host
ctest --test-dir build-host --output-on-failure
```

## Installing on the watch

1. Charge the watch. The bootloader won't install an update when the battery is low.
2. Turn the watch off. Then hold the power button for 4 seconds as it turns on, until the bootloader menu appears.
3. Connect the watch to your computer with its USB cable. The watch shows "USB connected", and a drive appears on the computer.
4. Copy the `.ota` file to the root of that drive. To change the image the watch restores on a factory reset, also replace the `.gld` file already on the drive with the new one; the bootloader uses the first `.gld` it finds, so keep only one.
5. Eject the drive, then unplug the cable. The bootloader menu appears again.
6. Choose **Continue**. The watch installs the update, showing its progress, then starts the new kernel.

Every update has to be installed this way or through the UNA app; the bootloader accepts any version, including an older one.

## Repository layout

| Path | What it holds |
| --- | --- |
| `Software/App/UnaWatch-CubeIDE/` | The STM32CubeIDE project that builds the kernel |
| `Software/App/TouchGFX-GUI/` | The kernel's own screens (TouchGFX) |
| `Software/Libs/` | The kernel's source |
| `Software/ThirdParty/` | Third-party code, including `VendorLib/`: vendor code UNA compiles into a library because its source is not public |
| `Software/Utilities/Scripts/firmware_packer/` | Packs the build into `.ota`, `.gld` and `.hex` files |
| `SDK/` | The UNA SDK (submodule), which the kernel and apps share |
| `una-libs/` | The shared C library that the kernel and apps use, as source and as the prebuilt image the firmware ships with |
| `una-bootloader/` | The bootloader image and the update key; the bootloader's source is not included |
| `Tests/Host/` | Unit tests that run on a computer |

## Licence

UNA Watch Ltd's own code is under the MIT licence in [`LICENSE`](LICENSE). Third-party code, including the vendor library, is under its own terms: see [`THIRD-PARTY-LICENSES.md`](THIRD-PARTY-LICENSES.md).
