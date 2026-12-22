# Giao thức Ma sói (client ↔ server)

> **Nguồn chuẩn là `common/protocol.h`.** Mọi tên lệnh, mã lỗi và chuỗi phản hồi được khai báo một lần ở đó; server và client cùng dùng file này. Tài liệu này mô tả đúng nội dung file đó. Khi thêm hoặc đổi lệnh, sửa `common/protocol.h` trước, rồi cập nhật tài liệu này.

Trạng thái: **Bước 4** — thêm tên vai/pha (mục 4.5), chưa có lệnh trong ván. Có `PING`, các lệnh tài khoản/phiên (`REGISTER`, `LOGIN`, `LOGOUT`, `CHPASS`, `PROFILE`, `LEADERBOARD`, `ONLINE`) và các lệnh phòng chơi (`ROOM_CREATE`, `ROOM_LIST`, `ROOM_INFO`, `ROOM_LEAVE`, `JOIN_REQ`, `JOIN_CANCEL`, `JOIN_ACCEPT`, `JOIN_REJECT`, `INVITE`, `INVITE_ACCEPT`, `INVITE_REJECT`, `KICK`, `ROLESET`). **Lệnh `START` chưa có** (Bước 5), nên phòng chưa vào được trạng thái `PLAYING`. Các bước sau sẽ thêm lệnh vào đây.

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
| `INTERNAL` (`E_INTERNAL`) | Lỗi nội bộ, ví dụ không ghi được `data/accounts.txt` hoặc hết chỗ cấp phòng/yêu cầu | `REGISTER`, `CHPASS`, lệnh phòng |

Mã lỗi của phòng (Bước 3) nằm ở mục 4.4.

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
| `ROOM_CREATE` | 1 (`name`, **tail**) | có |
| `ROOM_LIST` | 0 | có |
| `ROOM_INFO` | 0 | có |
| `ROOM_LEAVE` | 0 | có |
| `JOIN_REQ` | 1 (`roomId`) | có |
| `JOIN_CANCEL` | 0 | có |
| `JOIN_ACCEPT` | 1 (`u`) | có |
| `JOIN_REJECT` | 1 (`u`) | có |
| `INVITE` | 1 (`u`) | có |
| `INVITE_ACCEPT` | 1 (`roomId`) | có |
| `INVITE_REJECT` | 1 (`roomId`) | có |
| `KICK` | 1 (`u`) | có |
| `ROLESET` | 2 (`role`, `on/off`) | có |

**Cột `tail`:** chỉ `ROOM_CREATE` có `tail`=1: tham số cuối lấy hết phần còn lại của dòng, kể cả `|`. Vì vậy `ROOM_CREATE|a|b` có tên là `a|b` và bị từ chối với `BAD_ROOM_NAME` (không phải `BAD_FIELDS`). Với mọi lệnh khác, thừa tham số → `BAD_FIELDS`.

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
- Mất kết nối = đăng xuất. Giữ chỗ **giữa ván** và `RESYNC` là việc của Bước 7.
- **Phiên và phòng `WAITING`:** khi kết nối mất hoặc `LOGOUT`, người đó **rời phòng** (cả phòng nhận `EVT|ROOM_LEAVE|u|DISCONNECTED`), yêu cầu xin vào của họ và các lời mời gửi cho họ bị huỷ (không báo cho chính họ). Riêng **đăng nhập nơi khác** (kick phiên cũ) thì **giữ nguyên** chỗ trong phòng, quyền chủ phòng, yêu cầu và lời mời; phiên mới nhận thêm, sau `OK|LOGIN`: `EVT|ROOM_INFO` (nếu đang ở phòng), rồi `EVT|JOIN_REQ|u` cho từng yêu cầu đang chờ (nếu là chủ phòng), rồi `EVT|INVITED` cho từng lời mời đang chờ.

### 4.3 Sự kiện

| Sự kiện | Khi nào |
|---|---|
| `EVT\|KICKED\|<thông báo>` (`EV_KICKED`) | Gửi cho phiên cũ khi tài khoản đăng nhập nơi khác; ngay sau đó kết nối bị đóng |

Sự kiện phòng ở mục 4.4.

### 4.4 Phòng chơi

**Quy tắc chung**
- Phòng có trạng thái `WAITING` hoặc `PLAYING`. Ở Bước 3 chưa có `START` nên `PLAYING` chưa đạt tới được; các kiểm tra `ROOM_PLAYING` đã có sẵn cho Bước 5.
- Mỗi user ở tối đa 1 phòng (một hàm duy nhất kiểm tra), có tối đa 1 yêu cầu xin vào đang chờ. Tối đa `MAX_PLAYERS` = 12 người/phòng. Phòng đầu tiên có id 1; id tăng dần và **không bao giờ dùng lại**.
- **Tên phòng:** bỏ dấu cách hai đầu, rồi phải dài 1–32 byte (`ROOM_NAME_MAX`), không có `|`, không có byte điều khiển (< 0x20 hoặc 0x7F). UTF-8 được chấp nhận; tên **không cần duy nhất**. Sai → `BAD_ROOM_NAME`.
- **Tên vai** (`ROLESET`, không phân biệt hoa thường): `WOLFSEER`, `SEER`, `GUARD`, `WITCH`, `HUNTER`, `ELDER`, `IDIOT` (tức Sói tiên tri, Tiên tri, Bảo vệ, Phù thủy, Thợ săn, Già làng, Kẻ ngốc). Ma sói và Dân làng luôn có. Mặc định **bật hết** các vai đặc biệt. Giá trị `on`/`off` không phân biệt hoa thường; server trả và phát `ON`/`OFF`.
- **Id phòng** (`JOIN_REQ`, `INVITE_ACCEPT`, `INVITE_REJECT`) phải là số nguyên thập phân dương thuần (không dấu, không khoảng trắng, không chữ). Sai dạng → `NO_SUCH_ROOM` (`JOIN_REQ`) hoặc `NO_INVITE` (`INVITE_ACCEPT`/`INVITE_REJECT`).
- **Hết hạn:** yêu cầu xin vào và lời mời hết hạn sau `T_INVITE_EXPIRE` = 60 s × `WW_TIME_SCALE`. Server quét hạn trong vòng `poll` (timeout của `poll` = hạn gần nhất). (Hết hạn khi ván bắt đầu: Bước 5.)
- **Thứ tự sự kiện và `OK`:** sự kiện phòng được giao ngay trong lúc xử lý lệnh, nên có thể đến **trước** dòng `OK` của chính lệnh đó (ví dụ `EVT|ROOM_INFO` tới trước `OK|JOIN_ACCEPT`). Client **không được** giả định `OK` luôn đến đầu tiên.

**Thứ tự kiểm tra**
- Lệnh của chủ phòng (`JOIN_ACCEPT`, `JOIN_REJECT`, `INVITE`, `KICK`, `ROLESET`): `NOT_IN_ROOM` (ghi log `ACCESS_DENIED`) → `NOT_OWNER` (ghi log `ACCESS_DENIED`) → `ROOM_PLAYING` → kiểm tra đối tượng. Riêng `INVITE`: sau đó `USER_OFFLINE`, rồi các kiểm tra phòng.
- `JOIN_REQ`: `ALREADY_IN_ROOM` → `REQUEST_PENDING` → `NO_SUCH_ROOM` → `ROOM_PLAYING` → `ROOM_FULL`.

**Lệnh** (`<u>` trong phản hồi là tên gốc của tài khoản nếu đang online, nếu không thì đúng chuỗi đã gửi)

| Lệnh | Thành công | Mã lỗi |
|---|---|---|
| `ROOM_CREATE\|name` | `OK\|ROOM_CREATE\|<id>\|<tên đã chuẩn hoá>`; người tạo là chủ phòng | `ALREADY_IN_ROOM`, `BAD_ROOM_NAME`, `INTERNAL` |
| `ROOM_LIST` | nhiều dòng, xem dưới | |
| `ROOM_INFO` | `OK\|ROOM_INFO\|<id>\|<tên>\|<chủ>\|<WAITING/PLAYING>\|<n>/12\|<u1,u2,...>\|<vai bật>` (các vai bật cách nhau dấu phẩy; đúng ký tự `-` nếu tắt hết) | `NOT_IN_ROOM` |
| `ROOM_LEAVE` | `OK\|ROOM_LEAVE` | `NOT_IN_ROOM` |
| `JOIN_REQ\|roomId` | `OK\|JOIN_REQ\|<id>`; chủ phòng nhận `EVT\|JOIN_REQ\|u` | `ALREADY_IN_ROOM`, `REQUEST_PENDING`, `NO_SUCH_ROOM`, `ROOM_PLAYING`, `ROOM_FULL`, `INTERNAL` |
| `JOIN_CANCEL` | `OK\|JOIN_CANCEL` | `NO_REQUEST` |
| `JOIN_ACCEPT\|u` | `OK\|JOIN_ACCEPT\|<u>` | `NOT_IN_ROOM`, `NOT_OWNER`, `ROOM_PLAYING`, `NO_REQUEST`, `ROOM_FULL` |
| `JOIN_REJECT\|u` | `OK\|JOIN_REJECT\|<u>` | `NOT_IN_ROOM`, `NOT_OWNER`, `ROOM_PLAYING`, `NO_REQUEST` |
| `INVITE\|u` | `OK\|INVITE\|<u>`; người được mời nhận `EVT\|INVITED` | `NOT_IN_ROOM`, `NOT_OWNER`, `ROOM_PLAYING`, `BAD_TARGET` (tự mời), `USER_OFFLINE`, `TARGET_IN_ROOM`, `ALREADY_INVITED`, `INTERNAL` |
| `INVITE_ACCEPT\|roomId` | `OK\|INVITE_ACCEPT\|<id>` | `NO_INVITE`, `ALREADY_IN_ROOM`, `ROOM_PLAYING`, `ROOM_FULL` |
| `INVITE_REJECT\|roomId` | `OK\|INVITE_REJECT\|<id>` | `NO_INVITE` |
| `KICK\|u` | `OK\|KICK\|<u>` | `NOT_IN_ROOM`, `NOT_OWNER`, `ROOM_PLAYING`, `BAD_TARGET` (tự đuổi mình), `NOT_IN_THIS_ROOM` |
| `ROLESET\|role\|on/off` | `OK\|ROLESET\|<TÊN VAI>\|<ON/OFF>` | `NOT_IN_ROOM`, `NOT_OWNER`, `ROOM_PLAYING`, `BAD_ROLE`, `BAD_VALUE` |

Ghi chú hành vi:
- `JOIN_ACCEPT` khi phòng đã đủ 12 người → `ROOM_FULL` và yêu cầu **vẫn còn**. `INVITE_ACCEPT` vào phòng đã đầy hoặc đang chơi → lỗi tương ứng, lời mời **bị xoá** và chủ phòng nhận `EVT|INVITE_RESULT|u|CANCELLED`.
- `ROLESET` đặt đúng giá trị hiện có → `OK` nhưng **không** phát sự kiện. Đổi thật → cả phòng (kể cả chủ) nhận `EVT|ROLESET`.
- `INVITE` chỉ mời được người đang online và chưa ở phòng nào. Người nhận lời mời cũng nhận lại `EVT|INVITED` khi đăng nhập lại nơi khác (mục 4.2).
- Vào phòng bằng bất kỳ đường nào (tạo, `JOIN_ACCEPT`, `INVITE_ACCEPT`) thì yêu cầu xin vào khác và mọi lời mời còn lại của user đó bị huỷ (xem sự kiện `CANCELLED`).
- Chủ phòng rời (hoặc mất kết nối) → quyền chủ chuyển cho người vào phòng sớm nhất còn lại; phòng hết người thì bị xoá.
- Yêu cầu và lời mời **thuộc về phòng**: khi đổi chủ, chủ mới nhận lại `EVT|JOIN_REQ|u` cho mọi yêu cầu đang chờ. Khi phòng bị xoá, người xin vào nhận `JOIN_RESULT|<id>|CANCELLED` và người được mời nhận `INVITE_END|<id>|CANCELLED`.

**`ROOM_LIST`** — nhiều dòng, mỗi phòng một dòng, theo id tăng dần:

```
OK|ROOM_LIST|<i>/<n>|<id>|<tên>|<chủ>|<số người>/12|<WAITING/PLAYING>
```

Không có phòng nào: đúng một dòng `OK|ROOM_LIST|0/0`. Client gom đủ `n` dòng.

**Sự kiện phòng** (giao cho người nhận ghi trong cột 3)

| Sự kiện | Người nhận | Khi nào |
|---|---|---|
| `EVT\|JOIN_REQ\|<u>` (`EV_JOIN_REQ`) | chủ phòng | `u` xin vào phòng; gửi lại khi đổi chủ hoặc chủ đăng nhập lại nơi khác |
| `EVT\|JOIN_REQ_END\|<u>\|<lý do>` (`EV_JOIN_REQ_END`) | chủ phòng | yêu cầu của `u` kết thúc không phải do chủ xử lý: `CANCELLED` (u tự huỷ, u vào phòng khác, hoặc u mất kết nối/`LOGOUT`), `EXPIRED` |
| `EVT\|JOIN_RESULT\|<roomId>\|<lý do>` (`EV_JOIN_RESULT`) | người xin vào | `REJECTED`, `EXPIRED`, `CANCELLED` (phòng bị xoá). Khi được chấp nhận, người xin **không** nhận `JOIN_RESULT` mà nhận `EVT\|ROOM_INFO` |
| `EVT\|INVITED\|<roomId>\|<tên phòng>\|<chủ>` (`EV_INVITED`) | người được mời | có lời mời mới (hoặc gửi lại khi đăng nhập lại) |
| `EVT\|INVITE_END\|<roomId>\|<lý do>` (`EV_INVITE_END`) | người được mời | lời mời mất hiệu lực: `EXPIRED`, `CANCELLED` (phòng bị xoá, hoặc người đó vào phòng khác) |
| `EVT\|INVITE_RESULT\|<u>\|<kết quả>` (`EV_INVITE_RESULT`) | chủ phòng | `ACCEPTED`, `REJECTED`, `EXPIRED`, `CANCELLED` |
| `EVT\|ROOM_INFO\|...` (`EV_ROOM_INFO`) | người mới vào phòng; phiên đăng nhập lại | cùng định dạng với `OK\|ROOM_INFO\|...` |
| `EVT\|ROOM_JOIN\|<u>` (`EV_ROOM_JOIN`) | các thành viên đã có | `u` vào phòng |
| `EVT\|ROOM_LEAVE\|<u>\|<lý do>` (`EV_ROOM_LEAVE`) | các thành viên còn lại | `u` ra khỏi phòng: `LEFT`, `KICKED`, `DISCONNECTED` |
| `EVT\|ROOM_OWNER\|<u>` (`EV_ROOM_OWNER`) | cả phòng | `u` là chủ phòng mới |
| `EVT\|ROLESET\|<TÊN VAI>\|<ON/OFF>` (`EV_ROLESET`) | cả phòng | bộ vai đổi |
| `EVT\|KICKED_FROM_ROOM\|<roomId>` (`EV_KICKED_FROM_ROOM`) | người bị đuổi | bị chủ phòng đuổi (người còn lại nhận `ROOM_LEAVE\|u\|KICKED`) |

Giá trị lý do/kết quả (`RS_*`): `LEFT`, `KICKED`, `DISCONNECTED`, `CANCELLED`, `EXPIRED`, `REJECTED`, `ACCEPTED`. Giá trị bật/tắt: `ON`, `OFF`.

### 4.5 Tên vai và pha

Khai báo một lần trong `common/protocol.h`, dùng từ Bước 5.

- **Vai** (9): `WOLF`, `VILLAGER`, `WOLFSEER`, `SEER`, `GUARD`, `WITCH`, `HUNTER`, `ELDER`, `IDIOT` (Ma sói, Dân làng, Sói tiên tri, Tiên tri, Bảo vệ, Phù thủy, Thợ săn, Già làng, Kẻ ngốc).
- **Pha** (10): `ROLE_REVEAL`, `NIGHT`, `WITCH`, `DAY_ANNOUNCE`, `HUNTER`, `DISCUSS`, `NOMINATE`, `DEFENSE`, `FINAL_VOTE`, `ENDED`.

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
| `ACCESS_DENIED` | lệnh bị từ chối vì chưa đăng nhập, hoặc lệnh chủ phòng do người không phải chủ gửi (`<CMD> khong phai chu phong`) hoặc do người không ở phòng nào gửi (`<CMD> khong o phong nao`) |
| `ROOM_CREATE`, `ROOM_DELETE` | tạo phòng (`id= name=`); phòng bị xoá khi hết người (`id=`) |
| `ROOM_JOIN`, `ROOM_LEAVE` | thành viên vào phòng (`id=`); ra khỏi phòng (`id= reason=LEFT/KICKED/DISCONNECTED`) |
| `ROOM_OWNER` | chuyển chủ phòng (`id= new=`) |
| `ROLESET` | đổi bộ vai (`id= <VAI>=ON/OFF`) |
| `JOIN_REQ`, `JOIN_CANCEL`, `JOIN_ACCEPT`, `JOIN_REJECT`, `JOIN_EXPIRE` | xin vào, huỷ, chấp nhận, từ chối, hết hạn (`id=`, và `target=` với chấp nhận/từ chối) |
| `INVITE`, `INVITE_ACCEPT`, `INVITE_REJECT`, `INVITE_EXPIRE`, `INVITE_CANCEL` | mời, nhận, từ chối, hết hạn lời mời; `INVITE_CANCEL` (`id= target= reason=CANCELLED`) khi lời mời bị huỷ do người được mời vào phòng khác hoặc phòng đầy/đang chơi (`JOIN_CANCEL` cũng ghi khi yêu cầu bị huỷ kiểu này) |
| `KICK` | chủ phòng đuổi thành viên (`id= target=`) |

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
| `/rooms` | `ROOM_LIST` |
| `/create <tên phòng>` | `ROOM_CREATE\|<tên>`; **lấy hết phần còn lại của dòng** (có dấu cách) |
| `/info`, `/roles` | `ROOM_INFO` (cả hai cùng lệnh) |
| `/leave` | `ROOM_LEAVE` |
| `/join <id>` | `JOIN_REQ\|id` |
| `/cancel` | `JOIN_CANCEL` |
| `/accept <u>` | `JOIN_ACCEPT\|u` |
| `/reject <u>` | `JOIN_REJECT\|u` |
| `/invite <u>` | `INVITE\|u` |
| `/agree <id>` | `INVITE_ACCEPT\|id` |
| `/decline <id>` | `INVITE_REJECT\|id` |
| `/kick <u>` | `KICK\|u` |
| `/role <vai> on\|off` | `ROLESET\|vai\|on/off` |
| `/raw <dòng>` | `<dòng>` nguyên văn (để thử giao thức bằng tay) |
| `/help` | không gửi; client in trợ giúp |
| `/quit` | không gửi; client chờ thêm tối đa 500 ms để nhận nốt phản hồi rồi thoát với mã 0 |
| dòng không bắt đầu bằng `/` | `CHAT\|<dòng>` (chưa có lệnh `CHAT` nên server trả `ERR\|-\|UNKNOWN_CMD`) |
| `/<lệnh lạ>` | không gửi; client báo lỗi |

- Dòng kết quả dài hơn `MAX_LINE` không được gửi (không cắt cụt); client báo lỗi.
- Màu hiển thị: `OK` xanh lá, `ERR` đỏ, `EVT` vàng, thông báo của client xanh lam. Ký tự điều khiển trong dòng nhận được bị thay bằng `?`.
- EOF trên stdin cũng được xử lý như `/quit`. Server đóng kết nối khi chưa `/quit` → client in `Mat ket noi toi server` và thoát với mã 1.
