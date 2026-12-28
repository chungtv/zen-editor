# ZenEditor

Trình xem và sửa file nhẹ cho macOS và Windows (C++, wxWidgets 3.4, Scintilla).

## Xem PDF
File PDF mở thành tab chỉ xem, dùng thành phần có sẵn của hệ điều hành (PDFKit trên macOS, trình
xem của Edge WebView2 trên Windows) nên không làm bộ cài nặng thêm. Trên macOS chưa tìm được chữ
trong PDF.

## Cài trên macOS (Apple Silicon)
Mở `ZenEditor-<version>-arm64.dmg`, kéo ZenEditor vào Applications. App chưa ký số: lần đầu
macOS sẽ chặn, vào **System Settings > Privacy & Security** và chọn **Open Anyway**.

Lệnh dùng trong Terminal (tùy chọn):

```sh
sudo ln -s /Applications/ZenEditor.app/Contents/Resources/bin/zeneditor /usr/local/bin/zeneditor
```

## Cập nhật
App kiểm tra bản mới khi mở (tối đa một lần mỗi ngày, tắt được trong Cài đặt) hoặc qua menu
**Trợ giúp > Kiểm tra cập nhật**. Bản portable trên Windows chỉ được dẫn tới trang tải.

## Phát hành
1. Tăng `VERSION` trong `CMakeLists.txt` và thêm mục cùng số vào `CHANGELOG.md`.
2. `git tag v<version>` rồi `git push origin v<version>`.

GitHub Actions build hai nền tảng, đăng Release kèm `update.txt`. Ai đẩy được tag là đưa được
bản cài tới mọi máy, vì vậy cần giữ kỹ tài khoản GitHub (bật xác thực hai bước).

## Build
Cần Xcode Command Line Tools, CMake 3.28+ và Ninja.

```sh
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=MinSizeRel
cmake --build build
ctest --test-dir build --output-on-failure
bash packaging/macos/make-dmg.sh
```

Lần build đầu tự tải wxWidgets, md4c, KaTeX và Catch2 (có kiểm checksum).
Thiết kế và hạn chế: [docs/DESIGN.md](docs/DESIGN.md).

## Giấy phép
Mã nguồn theo [giấy phép MIT](LICENSE), © 2026 ZENTECH. Tên ZenEditor, logo và thương hiệu
ZENTECH không nằm trong giấy phép này. Thư viện đi kèm: [THIRD-PARTY-NOTICES.txt](THIRD-PARTY-NOTICES.txt).

