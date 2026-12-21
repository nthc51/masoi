# Giao thức Ma sói (client ↔ server)

> **Nguồn chuẩn là `common/protocol.h`.** Mọi tên lệnh, mã lỗi và chuỗi phản hồi được khai báo một lần ở đó; server và client cùng dùng file này. Tài liệu này mô tả đúng nội dung file đó. Khi thêm hoặc đổi lệnh, sửa `common/protocol.h` trước, rồi cập nhật tài liệu này.

Trạng thái: **Bước 1**. Hiện chỉ có lệnh `PING`. Các bước sau sẽ thêm lệnh vào đây.

## 1. Khung thông điệp

- Kết nối TCP, cổng mặc định `5500` (`./bin/server [port]`).
- Mỗi thông điệp là **một dòng** kết thúc bằng `\n`. Server chấp nhận cả `\r\n`; ký tự `\r` ở cuối dòng bị bỏ.
- **Dòng rỗng** (kể cả dòng chỉ có `\r`) bị bỏ qua, không có phản hồi.
- Các trường ngăn cách bởi `|`. Một lệnh có tối đa `PROTO_MAX_FIELDS` = 8 trường, tính cả tên lệnh. **Trường cuối lấy hết phần còn lại của dòng**, nên có thể chứa `|` (dùng cho các lệnh chat ở bước sau).
- Tên lệnh **phân biệt hoa thường**: `PING` hợp lệ, `ping` thì không.
- Độ dài tối đa của một dòng là `MAX_LINE` = **2048 byte**, không tính `\n` nhưng có tính `\r`.
  - Dòng dài hơn → server trả **đúng một** `ERR|-|LINE_TOO_LONG|...` rồi bỏ cả dòng đó, kể cả khi dòng đến trong nhiều gói TCP. **Server không ngắt kết nối.**
- Server gom byte vào bộ đệm riêng của từng kết nối rồi tách theo `\n`. Vì vậy một lệnh có thể chia ra nhiều gói, và nhiều lệnh có thể nằm chung một gói.
- Server trả lời các lệnh của một kết nối theo đúng thứ tự nhận.

## 2. Ba loại thông điệp server gửi

| Dạng | Ý nghĩa |
|---|---|
| `OK\|<CMD>\|...` | Lệnh `<CMD>` thành công, sau đó là các trường kết quả |
| `ERR\|<CMD>\|<mã>\|<thông báo>` | Lệnh `<CMD>` bị từ chối. `<mã>` là chuỗi chữ hoa (mục 3). `<thông báo>` là câu cho người đọc, có thể đổi giữa các phiên bản, client không nên dựa vào nó |
| `EVT\|<LOẠI>\|...` | Sự kiện server tự đẩy (chưa có ở bước 1) |

Khi server không xác định được lệnh (tên lệnh lạ, dòng quá dài, server đầy), trường `<CMD>` là **`-`** (`PROTO_NO_CMD`).

## 3. Mã lỗi chung

| Mã (`common/protocol.h`) | Khi nào | `<CMD>` |
|---|---|---|
| `UNKNOWN_CMD` (`E_UNKNOWN_CMD`) | Tên lệnh không có trong bảng lệnh | `-` |
| `BAD_FIELDS` (`E_BAD_FIELDS`) | Số tham số không nằm trong khoảng cho phép của lệnh | tên lệnh |
| `LINE_TOO_LONG` (`E_LINE_TOO_LONG`) | Dòng dài hơn `MAX_LINE` byte | `-` |
| `SERVER_FULL` (`E_SERVER_FULL`) | Server đã có `MAX_CLIENTS` = 200 kết nối. Server gửi dòng này **ngay khi accept rồi đóng kết nối** | `-` |

Ví dụ:

```
> foo
< ERR|-|UNKNOWN_CMD|Lenh khong ton tai
> PING|x
< ERR|PING|BAD_FIELDS|So truong khong hop le
```

`PING||` cũng bị từ chối vì có 2 tham số (đều rỗng). Trường rỗng vẫn được tính là một trường.

## 4. Lệnh

Bảng lệnh là X-macro `PROTO_COMMANDS` trong `common/protocol.h`, dạng `X(TÊN, số_tham_số_tối_thiểu, số_tham_số_tối_đa)`. Số tham số không tính tên lệnh.

### `PING` — kiểm tra kết nối

| | |
|---|---|
| Tham số | không có (0..0) |
| Thành công | `OK\|PING\|PONG` (`R_PONG`) |
| Lỗi | `ERR\|PING\|BAD_FIELDS\|...` nếu có tham số |

```
> PING
< OK|PING|PONG
```

Chưa cần đăng nhập (kiểm tra đăng nhập sẽ có từ bước 2).

## 5. Hành vi kết nối

- **Hàng đợi ra:** mỗi kết nối có hàng đợi gửi riêng, và server chỉ `send()` khi socket báo `POLLOUT`. Nếu hàng đợi vượt `OUTQ_LIMIT` = **256 KB** (client không đọc dữ liệu), server **ngắt kết nối đó**. Các client khác không bị chậm.
- **Đọc công bằng:** mỗi vòng `poll`, server đọc tối đa `READ_BUDGET` = 64 KB từ một kết nối.
- **Đóng kết nối:** khi server chủ động đóng, nó cố gửi hết hàng đợi ra trước khi đóng. Client nên in cả dòng cuối nếu dòng đó không có `\n`.
- Client rớt đột ngột (RST) không làm server dừng: server bỏ qua `SIGPIPE`.

## 6. Client terminal (`./bin/client [host] [port]`)

Client không tự kiểm tra luật, chỉ đổi lệnh gõ thành dòng giao thức rồi hiện phản hồi. Mặc định kết nối `127.0.0.1` cổng `5500`.

| Gõ | Gửi đi |
|---|---|
| `/ping` | `PING` |
| `/raw <dòng>` | `<dòng>` nguyên văn (để thử giao thức bằng tay) |
| `/help` | không gửi; client in trợ giúp |
| `/quit` | không gửi; client chờ thêm tối đa 500 ms để nhận nốt phản hồi rồi thoát với mã 0 |
| dòng không bắt đầu bằng `/` | `CHAT\|<dòng>` (ở bước 1 server trả `ERR\|-\|UNKNOWN_CMD`) |
| `/<lệnh lạ>` | không gửi; client báo lỗi |

- Dòng kết quả dài hơn `MAX_LINE` không được gửi (không cắt cụt); client báo lỗi.
- Màu hiển thị: `OK` xanh lá, `ERR` đỏ, `EVT` vàng, thông báo của client xanh lam. Ký tự điều khiển trong dòng nhận được bị thay bằng `?`.
- EOF trên stdin cũng được xử lý như `/quit`. Server đóng kết nối khi chưa `/quit` → client in `Mat ket noi toi server` và thoát với mã 1.
