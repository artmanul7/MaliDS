# MaliDS 0.0.2 · m07

An experimental Vulkan driver for **Mali-G52 with Arm kbase**, forked from
[MaliSX2 0.7.1](https://github.com/bmdhacks/malisx2/tree/11f03ca291aa19fe2c26e88abe80a50e3ba20859).
The target tested so far is the Anbernic RG Rotate running Android ARM64.

**[Read the experiment report →](https://github.com/artmanul7/MaliDS/tree/experiments)**

Eight game scenes, detailed measurement tables, patch origins, negative results and the Kirby regression.
The report lives on the separate `experiments` branch. Use `malids` for the driver.

| Change | Why it stayed |
| --- | --- |
| [Pipeline compilation](src/vk/mali_pipeline.c) and [Bifrost compiler](mesa-glue/malids-bifrost.patch) | On a cold cache in Kirby, median time to first display fell from 956 to 842 ms in the 0.0.1 comparison. Late stalls remained. |
| [NEON index scans](src/vk/mali_jm_cmd_draw_v7.c) | Less CPU time in a scene with many 8-bit indices. |
| [Two-level tiler](src/vk/mali_jm_cmd_render.c) | Encouraging results in Crazy Taxi and Gran Turismo. More repeats needed. |
| [Vertex constants](src/vk/mali_shader.c) | Uses spare FAU capacity for dynamic uniform loads. Small, provisional gain in Kirby. |

The selected preset excludes constant-block reuse and IDVS. No game-specific profiles.
No general FPS or RAM reduction is established. RG DS, RG DS Plus, BananaOS and
other GPU architectures have no validation from this project.

## Build the Android library

Start from an empty checkout under Linux with Git, Meson ≥1.7, Ninja,
Python 3 with Mako and PyYAML, Rust ≥1.85 with the Android ARM64 target,
bindgen 0.71.1, libclang and the Android NDK. These commands use API 29,
NDK 29.0.14206865 and a Linux x86-64 host. Set `ANDROID_NDK_HOME` to your NDK root.
Meson downloads the Rust crates on first use unless its cache is populated.

```bash
git clone --branch malids https://github.com/artmanul7/MaliDS.git
cd MaliDS
git init mesa
git -C mesa fetch --depth 1 https://github.com/bmdhacks/armsx2-turnip.git 2b7d7b56958ec5d5eecf30ca49df443085645fd1
git -C mesa checkout --detach FETCH_HEAD
git -C mesa apply --check ../mesa-glue/malids-bifrost.patch
git -C mesa apply ../mesa-glue/malids-bifrost.patch

rustup target add aarch64-linux-android
: "${ANDROID_NDK_HOME:?Set the path to the Android NDK first}"
NDK="$ANDROID_NDK_HOME/toolchains/llvm/prebuilt/linux-x86_64"
sed "s|^ndk = .*|ndk = '$ANDROID_NDK_HOME'|" cross/android-aarch64.ini > android-local.ini
export BINDGEN_EXTRA_CLANG_ARGS="-isystem $NDK/lib/clang/21/include -isystem $NDK/sysroot/usr/include/aarch64-linux-android --target=aarch64-linux-android29"
meson setup build-android --cross-file android-local.ini --buildtype=release -Dpoly=disabled
ninja -C build-android src/libvulkan_malids.so
```

The output is `build-android/src/libvulkan_malids.so`. This is a source snapshot.
Upstream release ZIPs contain upstream code. An emulator may require its own
driver packaging and metadata. No system driver replacement is required.

## Compare variants

The [switches](src/vk/options.h) are a decimal bit mask. The [default](src/vk/mali_physical_device.c)
is **7** (1 NEON + 2 tiler + 4 vertex FAU). Bit 8 enables experimental reuse.
For example, build the internal control in a separate directory after the setup above.

```bash
meson setup build-m00 --cross-file android-local.ini --buildtype=release -Dpoly=disabled -Dc_args=-DMD02_MASK=0
ninja -C build-m00 src/libvulkan_malids.so
```

**m00 retains the entire 0.0.1 compiler package.** For a stock comparison use the
[original 0.7.1 checkout](https://github.com/bmdhacks/malisx2/tree/11f03ca291aa19fe2c26e88abe80a50e3ba20859)
with its unmodified Mesa pin. Use separate caches for each build.

## Credits and scope

[MaliSX2](https://github.com/bmdhacks/malisx2) by ARMSX2 and bmdhacks provides
the driver and build system. The compiler work adapts TheGammaSqueeze's
[stage cache](https://github.com/TheGammaSqueeze/malisx2/commit/6065070e80174194fceb79701705384aaf15ac8d)
and [Bifrost changes](https://github.com/TheGammaSqueeze/malisx2/commit/55dd58abd6123ca563bb302a2c8e99f216da886b).
[mamaich](https://github.com/mamaich/malisx2-rg52mini) provided several of the ideas we tested.
The [report](https://github.com/artmanul7/MaliDS/tree/experiments) links to the individual changes.
See the [MIT license](LICENSE), source notices and the licenses in the pinned Mesa tree.
The [upstream manual](https://github.com/bmdhacks/malisx2/blob/11f03ca291aa19fe2c26e88abe80a50e3ba20859/README.md)
covers the original architecture, measurement options and upstream support matrix.
