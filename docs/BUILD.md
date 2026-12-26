# Building, signing and installing the module

astroagent is built from source by each user and signed with the user's own local signing identity. Nothing here needs a certificate from Pleiades Astrophoto, and no binary is downloaded. The steps below are for macOS on Apple silicon, the platform the module is built and used on.

## 1. Tools

- The Xcode Command Line Tools: `xcode-select --install`.
- PixInsight 1.9.6 installed in `/Applications/PixInsight`, with your licence activated on this Mac.

## 2. PCL, once

PixInsight ships the sources of PCL, its C++ development framework, but no prebuilt libraries. Build them once into `sdk/` at the repository's root (git-ignored).

1. Copy the sources:
   ```sh
   mkdir -p sdk/src sdk/lib
   cp -R /Applications/PixInsight/include sdk/include
   cp -R /Applications/PixInsight/src/pcl /Applications/PixInsight/src/3rdparty sdk/src/
   ```
2. PixInsight's makefiles expect a full Xcode. With only the Command Line Tools, point their `-isysroot` at the Command Line Tools SDK, in `sdk/src/pcl/macosx/g++/makefile-arm64` and in `sdk/src/3rdparty/{lz4,zstd,zlib,lcms}/macosx/g++/makefile-arm64`:
   ```sh
   for f in sdk/src/pcl/macosx/g++/makefile-arm64 sdk/src/3rdparty/*/macosx/g++/makefile-arm64; do
     sed -i '' 's|/Applications/Xcode.app/Contents/Developer/Platforms/MacOSX.platform/Developer/SDKs/MacOSX.sdk|/Library/Developer/CommandLineTools/SDKs/MacOSX.sdk|g' "$f"
   done
   ```
3. Build the four libraries PCL uses, then PCL itself (a few minutes):
   ```sh
   export SDK="$PWD/sdk"
   for lib in lz4 zstd zlib lcms; do
     (cd sdk/src/3rdparty/$lib/macosx/g++ && make -f makefile-arm64 PCLDIR="$SDK/src" PCLSRCDIR="$SDK/src" PCLINCDIR="$SDK/include" PCLLIBDIR64="$SDK/lib")
   done
   (cd sdk/src/pcl/macosx/g++ && make -f makefile-arm64 PCLDIR="$SDK/src" PCLSRCDIR="$SDK/src" PCLINCDIR="$SDK/include" PCLLIBDIR64="$SDK/lib")
   ```
   `sdk/lib` then holds `libPCL-pxi.a`, `liblz4-pxi.a`, `libzstd-pxi.a`, `libzlib-pxi.a` and `liblcms-pxi.a`.

Build PCL again when you update PixInsight.

## 3. The module

```sh
make
```

writes `build/Astroagent-pxm.dylib`. `make jobs-test` runs the tests that need no PixInsight.

## 4. Sign it with your local signing identity

PixInsight installs only signed modules. The local signing identity signs your own builds; its signatures are valid only on machines where your licence is activated.

1. *Script → Development → SigningKeys*, with *Local signing identity* checked: it writes a `.xssk` keys file protected by a password. Choose a strong password, keep the file out of the repository, and keep a backup.
2. *Edit → Local Signing Identity*: that `.xssk` file, its password, and *Make the local signing identity persistent*.
3. *Script → Development → CodeSign*: the keys file and its password, then `build/Astroagent-pxm.dylib`. It writes `build/Astroagent-pxm.xsgn` beside the module.

Every rebuild needs step 3 again.

## 5. Install

*Process → Modules → Install Modules*, then the dylib. The panel is *Process → Astroagent → Astroagent*. After a rebuild, close the panel, quit PixInsight, sign the new build and start PixInsight again.

## 6. Your agent's adapter

With Node.js installed, the panel fetches the ACP adapter of the agent you choose with `npx -y` at its first start (a minute, then npm's cache is used), so this step is optional. To install it yourself instead (a faster start, a version you choose), once, in a terminal:

```sh
npm install --prefix ~/.astroagent/adapters @agentclientprotocol/claude-agent-acp   # Claude
npm install --prefix ~/.astroagent/adapters @zed-industries/codex-acp              # Codex
npm install --prefix ~/.astroagent/adapters pi-acp                                 # Pi, fw
```

An installed adapter is always used first. The panel finds adapters in `~/.astroagent/adapters`, in the usual program folders (`npm install -g` works too; with asdf, run `asdf reshim nodejs` after it), or in Settings: *Programs folder*. Update an adapter by running the same command with `@latest` after its name.

## Keep a working PixInsight

The panel's tools run as PixInsight scripts, and a future PixInsight may stop running unsigned scripts: check the release notes before updating, and keep a copy of the version the module works with.
