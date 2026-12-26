# ZenEditor

Trình xem và sửa file nhẹ cho macOS và Windows (C++, wxWidgets 3.4, Scintilla).

## Cài trên macOS (Apple Silicon)
Mở `ZenEditor-<version>-arm64.dmg`, kéo ZenEditor vào Applications. App chưa ký số: lần đầu
macOS sẽ chặn, vào **System Settings > Privacy & Security** và chọn **Open Anyway**.

Lệnh dùng trong Terminal (tùy chọn):

```sh
sudo ln -s /Applications/ZenEditor.app/Contents/Resources/bin/zeneditor /usr/local/bin/zeneditor
```

## Build
Cần Xcode Command Line Tools, CMake 3.28+ và Ninja.

```sh
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=MinSizeRel
cmake --build build
ctest --test-dir build --output-on-failure
bash packaging/macos/make-dmg.sh
```

Lần build đầu tự tải wxWidgets, md4c, KaTeX và Catch2 (có kiểm checksum).
Kế hoạch và tiến độ: [docs/PLAN.md](docs/PLAN.md).
