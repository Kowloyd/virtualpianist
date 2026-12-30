# Platform compatibility

| Platform | Core | Desktop app | Evidence |
|---|---|---|---|
| Linux x64 | Built and tested (GCC 13, Clang 18) | Built with GCC and run on a virtual display | See [VERIFICATION.md](../testing/VERIFICATION.md) |
| Windows x64 | Built and tested on GitHub (Visual Studio) | Built, interface tests passed; not yet started on a real computer | Run 52822407269 |
| macOS Apple Silicon | Not built yet | Not built yet | CI job written, not run |
| macOS Intel | Not built yet | Not built yet | No CI job |
| iOS/iPadOS | Not built yet | No app yet | CI job for the core written, not run |
| Android | Not built yet | No app yet | CI job for the core written, not run |

JUCE 9 minimum deployment targets: Windows 10 1607, macOS 10.11, iOS 12, Android 7. Ours will be higher and are set per release.
