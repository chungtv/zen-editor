# ZenEditor: thiết kế

Trình xem và sửa file mã nguồn, text: mở nhanh, ít tốn bộ nhớ, không plugin, không trình biên dịch.

## Công nghệ
C++20, wxWidgets 3.4 (liên kết tĩnh), Scintilla/Lexilla, md4c, KaTeX. Build bằng CMake.

## Bố cục mã nguồn
| Thư mục | Nội dung |
|---|---|
| `src/document` | Đọc, lưu an toàn (file tạm rồi đổi tên), nhận dạng encoding |
| `src/editor` | Bọc Scintilla, giao diện màu, nhận dạng ngôn ngữ, lệnh sửa |
| `src/app` | Cửa sổ chính, menu, thanh công cụ, cài đặt, cập nhật |
| `src/workspace` | Cây thư mục, phiên làm việc |
| `src/search` | Tìm, thay, tìm trong thư mục |
| `src/preview` | Xem trước Markdown, LaTeX và CSV |
| `src/update` | Đọc thông tin bản phát hành, so phiên bản, SHA-256 |

`document`, `update`, bảng ngôn ngữ và `Session` không phụ thuộc giao diện.

## Hành vi đáng chú ý
- Chỉ bản chạy đầu tiên giữ phiên làm việc; nội dung chưa lưu được ghi mỗi 3 giây.
- File trên 20 MB tắt tô màu, gập code và ngắt dòng.
- Xem trước không chạy HTML/script của tài liệu và không tải gì từ mạng.
- CSV hiện bằng bảng gốc của hệ điều hành, chỉ tách ô của dòng đang hiển thị; không dùng web view.
  Ký tự phân cách (`,` `;` Tab `|`) được đoán từ 50 dòng đầu; hiện tối đa 200 cột, file đến 20 MB.
- Cập nhật: app đọc `update.txt` của Release mới nhất, hỏi người dùng, tải bộ cài, kiểm SHA-256,
  cài rồi mở lại. SHA-256 chỉ phát hiện file tải hỏng; bộ cài chưa được ký số.

## Số đo trên macOS (Apple Silicon)
| Chỉ số | Đo được |
|---|---|
| Đến khi hiện cửa sổ | khoảng 0,4 giây |
| RAM với cửa sổ mặc định | 115 đến 135 MB |
| File 111 MB | hiện sau 0,57 giây, RAM 351 MB |
| Bộ cài .dmg | 3,5 MB |

## Hạn chế
- Bộ cài chưa ký số nên lần mở đầu có cảnh báo Gatekeeper hoặc SmartScreen.
- Tìm trong thư mục chỉ bỏ qua hoa thường với chữ không dấu.
- Xem trước LaTeX là gần đúng, không dùng bộ TeX.
- Ngôn ngữ đoán từ nội dung dán vào chỉ là ước lượng; đổi tay được ở thanh trạng thái.
