# Giao thức Ma sói (client ↔ server)

> **Nguồn chuẩn là `common/protocol.h`.** Mọi tên lệnh, mã lỗi và chuỗi phản hồi được khai báo một lần ở đó; server và client cùng dùng file này. Tài liệu này mô tả đúng nội dung file đó. Khi thêm hoặc đổi lệnh, sửa `common/protocol.h` trước, rồi cập nhật tài liệu này.

Trạng thái: **Bước 2**. Có `PING` và các lệnh tài khoản/phiên (`REGISTER`, `LOGIN`, `LOGOUT`, `CHPASS`, `PROFILE`, `LEADERBOARD`, `ONLINE`). Các bước sau sẽ thêm lệnh vào đây.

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
| `EVT\|<LOẠI>\|...` | Sự kiện server tự đẩy (hiện có `KICKED`, mục 4.3) |

Khi server không xác định được lệnh (tên lệnh lạ, dòng quá dài, server đầy), trường `<CMD>` là **`-`** (`PROTO_NO_CMD`).

## 3. Mã lỗi chung

| Mã (`common/protocol.h`) | Khi nào | `<CMD>` |
|---|---|---|
| `UNKNOWN_CMD` (`E_UNKNOWN_CMD`) | Tên lệnh không có trong bảng lệnh | `-` |
| `BAD_FIELDS` (`E_BAD_FIELDS`) | Số tham số không nằm trong khoảng cho phép của lệnh | tên lệnh |
| `LINE_TOO_LONG` (`E_LINE_TOO_LONG`) | Dòng dài hơn `MAX_LINE` byte | `-` |
| `SERVER_FULL` (`E_SERVER_FULL`) | Server đã có `MAX_CLIENTS` = 200 kết nối. Server gửi dòng này **ngay khi accept rồi đóng kết nối** | `-` |
| `AUTH_REQUIRED` (`E_AUTH_REQUIRED`) | Lệnh cần đăng nhập nhưng kết nối chưa đăng nhập. Server ghi log `ACCESS_DENIED` | tên lệnh |
| `BAD_USERNAME` (`E_BAD_USERNAME`) | Username không đúng ràng buộc (mục 4.1) | `REGISTER` |
| `BAD_PASSWORD` (`E_BAD_PASSWORD`) | Mật khẩu không đúng ràng buộc (mục 4.1) | `REGISTER`, `CHPASS` |
| `USER_EXISTS` (`E_USER_EXISTS`) | Username đã tồn tại (không phân biệt hoa thường) | `REGISTER` |
| `LOGIN_FAILED` (`E_LOGIN_FAILED`) | Sai tên hoặc sai mật khẩu; hai trường hợp trả **cùng một dòng** (không khẳng định tên tài khoản được giấu: `LOCKED`, `USER_EXISTS` và thời gian xử lý vẫn cho biết) | `LOGIN` |
| `LOCKED` (`E_LOCKED`) | Tài khoản đang bị khóa sau 5 lần sai liên tiếp; thông báo có dạng `... thu lai sau N giay` | `LOGIN` |
| `ALREADY_LOGGED_IN` (`E_ALREADY_LOGGED_IN`) | Kết nối này đã đăng nhập, cần `LOGOUT` trước | `LOGIN` |
| `WRONG_PASSWORD` (`E_WRONG_PASSWORD`) | Mật khẩu cũ không đúng | `CHPASS` |
| `NO_SUCH_USER` (`E_NO_SUCH_USER`) | Không có tài khoản được hỏi | `PROFILE` |
| `INTERNAL` (`E_INTERNAL`) | Lỗi nội bộ, ví dụ không ghi được `data/accounts.txt` | `REGISTER`, `CHPASS` |

**Thứ tự kiểm tra của server:** tên lệnh lạ → `UNKNOWN_CMD` (`<CMD>` = `-`); số tham số sai → `BAD_FIELDS`; cần đăng nhập mà chưa → `AUTH_REQUIRED`; sau đó mới đến kiểm tra riêng của từng lệnh.

Ví dụ:

```
> foo
< ERR|-|UNKNOWN_CMD|Lenh khong ton tai
> PING|x
< ERR|PING|BAD_FIELDS|So truong khong hop le
```

`PING||` cũng bị từ chối vì có 2 tham số (đều rỗng). Trường rỗng vẫn được tính là một trường.

## 4. Lệnh

Bảng lệnh là X-macro `PROTO_COMMANDS` trong `common/protocol.h`, dạng `X(TÊN, số_tham_số_tối_thiểu, số_tham_số_tối_đa, auth, tail)`; `tail`=1 nghĩa là tham số cuối lấy hết phần còn lại của dòng (kể cả `|`). Số tham số không tính tên lệnh.

| Lệnh | Tham số | Cần đăng nhập |
|---|---|---|
| `PING` | 0 | **không** (ngoại lệ so với đặc tả mục 3, đã được duyệt: client dùng `PING` trước khi đăng nhập) |
| `REGISTER` | 2 (`u`, `p`) | không |
| `LOGIN` | 2 (`u`, `p`) | không |
| `LOGOUT` | 0 | có |
| `CHPASS` | 2 (`old`, `new`) | có |
| `PROFILE` | 0..1 (`[u]`) | có |
| `LEADERBOARD` | 0 | có |
| `ONLINE` | 0 | có |

Mọi lệnh khác ngoài `PING`, `REGISTER`, `LOGIN` đều cần đăng nhập; chưa đăng nhập thì nhận `ERR|<CMD>|AUTH_REQUIRED|...` và server ghi log `ACCESS_DENIED`. Danh tính luôn lấy từ phiên của kết nối, không bao giờ tin tên do client gửi.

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

Không cần đăng nhập.

### 4.1 Tài khoản

Ràng buộc: username 3–20 ký tự `[A-Za-z0-9_]`, **không phân biệt hoa thường** khi kiểm tra trùng và khi `LOGIN`; server hiển thị tên gốc lúc đăng ký. Mật khẩu 6–64 ký tự, không có `|` và không có dấu cách. Mật khẩu băm bằng `crypt_r` chuẩn `$6$` (SHA-512, salt 16 ký tự từ `/dev/urandom`).

**`REGISTER|u|p`** — tạo tài khoản; **không** tự đăng nhập.

| | |
|---|---|
| Thành công | `OK\|REGISTER\|<u>` |
| Lỗi | `BAD_USERNAME`, `BAD_PASSWORD`, `USER_EXISTS`, `INTERNAL` |

**`LOGIN|u|p`** — đăng nhập kết nối này.

| | |
|---|---|
| Thành công | `OK\|LOGIN\|<tên gốc>` |
| Lỗi | `ALREADY_LOGGED_IN`, `LOGIN_FAILED`, `LOCKED` |

Sai mật khẩu **5 lần liên tiếp** → khóa tài khoản đó `T_LOGIN_LOCK` = 60 s × `WW_TIME_SCALE`. Trong lúc khóa, kể cả mật khẩu đúng cũng nhận `LOCKED` (`thu lai sau N giay`). Bộ đếm sai chỉ nằm trong bộ nhớ, **mất khi server khởi động lại**. Đăng nhập đúng đặt lại bộ đếm.

**`LOGOUT`** — thành công: `OK|LOGOUT`. Kết nối **vẫn mở**, trở về trạng thái chưa đăng nhập.

**`CHPASS|old|new`** — đổi mật khẩu của chính phiên này.

| | |
|---|---|
| Thành công | `OK\|CHPASS` |
| Lỗi | `WRONG_PASSWORD` (không tính vào bộ đếm khóa), `BAD_PASSWORD`, `INTERNAL` |

**`PROFILE[|u]`** — không có `u` thì xem chính mình.

| | |
|---|---|
| Thành công | `OK\|PROFILE\|<tên>\|<điểm>\|<thắng>\|<thua>\|<số ván>` |
| Lỗi | `NO_SUCH_USER` |

**`LEADERBOARD`** — top `LEADERBOARD_SIZE` = 10 theo điểm.

| | |
|---|---|
| Thành công | `OK\|LEADERBOARD\|<n>\|<tên:điểm:thắng:ván>,<tên:điểm:thắng:ván>,...` (`n` mục; `n` = 0 thì trường cuối rỗng) |

**`ONLINE`** — danh sách người đang đăng nhập, sắp xếp không phân biệt hoa thường. Vì có thể tới 200 tên (vượt `MAX_LINE`), kết quả chia **nhiều dòng**, mỗi dòng ≤ 2048 byte:

```
OK|ONLINE|<i>/<n>|<tên1>,<tên2>,...
```

`i` là số thứ tự dòng (từ 1), `n` là tổng số dòng. Client gom đủ `n` dòng rồi mới hiện.

### 4.2 Phiên

- Mỗi tài khoản chỉ có **một** phiên. Đăng nhập ở nơi khác thì phiên cũ nhận `EVT|KICKED|...` rồi bị đóng; phiên mới đăng nhập bình thường.
- Gửi `KICKED` là **cố gắng hết sức**: nếu client cũ không đọc (tồn đọng nhiều dữ liệu chưa đọc hoặc chạm giới hạn 256 KB hàng đợi) thì có thể bị ngắt mà không thấy sự kiện này.
- Ở Bước 2, mất kết nối = đăng xuất. Giữ chỗ giữa ván và tiếp quản phiên là việc của Bước 7.

### 4.3 Sự kiện

| Sự kiện | Khi nào |
|---|---|
| `EVT\|KICKED\|<thông báo>` (`EV_KICKED`) | Gửi cho phiên cũ khi tài khoản đăng nhập nơi khác; ngay sau đó kết nối bị đóng |

## 5. Hành vi kết nối

- **Hàng đợi ra:** mỗi kết nối có hàng đợi gửi riêng, và server chỉ `send()` khi socket báo `POLLOUT`. Nếu hàng đợi vượt `OUTQ_LIMIT` = **256 KB** (client không đọc dữ liệu), server **ngắt kết nối đó**. Các client khác không bị chậm.
- **Đọc công bằng:** mỗi vòng `poll`, server đọc tối đa `READ_BUDGET` = 64 KB từ một kết nối.
- **Đóng kết nối:** khi server chủ động đóng, nó cố gửi hết hàng đợi ra trước khi đóng. Client nên in cả dòng cuối nếu dòng đó không có `\n`.
- Client rớt đột ngột (RST) không làm server dừng: server bỏ qua `SIGPIPE`.

## 6. Lưu trữ và log server

**`data/accounts.txt`** — mỗi dòng `username:crypt_hash:score:wins:losses:games:created_unix`. Ghi ra `accounts.txt.tmp` rồi `rename()`; file có quyền `0600`. Nếu file tồn tại nhưng không đọc được thì server **từ chối khởi động**. Dòng hỏng bị bỏ qua và được đếm (`bad=` trong log `ACCOUNTS_LOADED`).

**`logs/server.log`** — mỗi dòng:

```
[YYYY-mm-dd HH:MM:SS] [ip:port] [user] ACTION chi tiết
```

`ip:port` hoặc `user` không có thì ghi `-`. Mật khẩu **không bao giờ** xuất hiện trong log; ký tự điều khiển trong chi tiết bị thay bằng `?`. Các `ACTION` hiện có:

| ACTION | Ý nghĩa |
|---|---|
| `SERVER_START`, `SERVER_STOP`, `ACCOUNTS_LOADED`, `ACCOUNTS_ERROR` | vòng đời server và nạp tài khoản |
| `CONNECT`, `DISCONNECT`, `DROP_SLOW` | kết nối, ngắt, ngắt vì hàng đợi vượt giới hạn |
| `REGISTER`, `REGISTER_FAIL` | đăng ký (kèm mã lỗi) |
| `LOGIN`, `LOGIN_FAIL`, `LOGIN_LOCKED` | đăng nhập; trường hợp `ALREADY_LOGGED_IN` ghi là `LOGIN_FAIL ALREADY_LOGGED_IN <u>` |
| `LOGOUT`, `CHPASS`, `CHPASS_FAIL` | đăng xuất, đổi mật khẩu |
| `KICK_OLD_SESSION` | phiên cũ bị đá vì đăng nhập nơi khác |
| `ACCESS_DENIED` | lệnh bị từ chối vì chưa đăng nhập |

## 7. Client terminal (`./bin/client [host] [port]`)

Client không tự kiểm tra luật, chỉ đổi lệnh gõ thành dòng giao thức rồi hiện phản hồi. Mặc định kết nối `127.0.0.1` cổng `5500`.

| Gõ | Gửi đi |
|---|---|
| `/ping` | `PING` |
| `/register <u> <p>` | `REGISTER\|u\|p` |
| `/login <u> <p>` | `LOGIN\|u\|p` |
| `/logout` | `LOGOUT` |
| `/chpass <cũ> <mới>` | `CHPASS\|cũ\|mới` |
| `/profile [u]` | `PROFILE[\|u]` |
| `/top` | `LEADERBOARD` |
| `/online` | `ONLINE`; client gom các dòng và in `Online (k): ...` |
| `/raw <dòng>` | `<dòng>` nguyên văn (để thử giao thức bằng tay) |
| `/help` | không gửi; client in trợ giúp |
| `/quit` | không gửi; client chờ thêm tối đa 500 ms để nhận nốt phản hồi rồi thoát với mã 0 |
| dòng không bắt đầu bằng `/` | `CHAT\|<dòng>` (chưa có lệnh `CHAT` nên server trả `ERR\|-\|UNKNOWN_CMD`) |
| `/<lệnh lạ>` | không gửi; client báo lỗi |

- Dòng kết quả dài hơn `MAX_LINE` không được gửi (không cắt cụt); client báo lỗi.
- Màu hiển thị: `OK` xanh lá, `ERR` đỏ, `EVT` vàng, thông báo của client xanh lam. Ký tự điều khiển trong dòng nhận được bị thay bằng `?`.
- EOF trên stdin cũng được xử lý như `/quit`. Server đóng kết nối khi chưa `/quit` → client in `Mat ket noi toi server` và thoát với mã 1.
