# Polyblock Player

Windows x64 client for Polyblock. Open a published solo place or join a two-player Team Arena match from the website. This repository contains the client, rendering and physics runtime, sample arena, and installer. The online service runs separately. A working network connection is required to redeem a Play ticket.

## Play

Install the x64 .NET 9 Desktop Runtime and use a Direct3D 11 capable device. Review [privacy and installation changes](PRIVACY.txt) before running setup. Select Play on the website and allow the browser to launch the installed client. The app uses a single-use link. Never post a Play URL in a bug report. Remove the client through Windows Settings.

Move with WASD, jump with Space, rotate the camera with the right mouse button, and zoom with the wheel. In Team Arena press 1 to equip the sword and click to swing. Solo places support parts, terrain, water and spawn locations. Creator scripts are excluded.

## Build

Use Windows x64, Visual Studio 2022 with Desktop development with C++, Windows SDK, CMake 3.28 or newer, Git, .NET 9 SDK, PowerShell and Inno Setup 6. Run these commands in this folder.

~~~powershell
./build.ps1
./test.ps1
~~~

The first build fetches a pinned Luau revision and restores the locked Jitter2 package. For an existing clean Luau checkout pass -LuauSource with its path. Use -SkipInstaller for ZIP-only builds. Outputs appear in out. The smoke test extracts a fresh copy, checks metadata, reads the arena and checks native exports without changing Windows associations.

## Code signing policy

This preview is unsigned. No certificate or signing service has been approved. The release maintainer reviews source changes and must manually approve each future signing request. Builds must come from a reviewed tag and the automated build, with matching version metadata. Only project-owned artifacts may be submitted for signing. Third-party libraries retain their original signatures or remain unsigned. See [release preparation](SIGNING.md) and [privacy](PRIVACY.txt).

## License

[MIT](LICENSE) for original contributions. See [component notices](NOTICES.md) for other licenses.
