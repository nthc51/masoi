# Giao thức Ma sói (client ↔ server)

> **Nguồn chuẩn là `common/protocol.h`.** Mọi tên lệnh, mã lỗi và chuỗi phản hồi được khai báo một lần ở đó; server và client cùng dùng file này. Tài liệu này mô tả đúng nội dung file đó. Khi thêm hoặc đổi lệnh, sửa `common/protocol.h` trước, rồi cập nhật tài liệu này.

Trạng thái: **Bước 8** (hoàn thành) — chơi được trọn một ván, có log ván và gửi file log khi ván kết thúc (mục 4.6.8, 6), lịch sử ván `HISTORY` (mục 4.1), giới hạn tốc độ (mục 4.7), giữ chỗ khi mất kết nối giữa ván và khối `RESYNC` khi đăng nhập lại (mục 4.6.9).

## 1. Khung thông điệp

- Kết nối TCP, cổng mặc định `5500` (`./bin/server [port]`).
- Mỗi thông điệp là **một dòng** kết thúc bằng `\n`. Server chấp nhận cả `\r\n`; ký tự `\r` ở cuối dòng bị bỏ.
- **Dòng rỗng** (kể cả dòng chỉ có `\r`) bị bỏ qua, không có phản hồi.
- Các trường ngăn cách bởi `|`. Một lệnh có tối đa `PROTO_MAX_FIELDS` = 8 trường, tính cả tên lệnh. **Trường cuối lấy hết phần còn lại của dòng**, nên có thể chứa `|` (chỉ với lệnh có `tail`=1: `ROOM_CREATE`, `CHAT`).
- Tên lệnh **phân biệt hoa thường**: `PING` hợp lệ, `ping` thì không.
- Độ dài tối đa của một dòng là `MAX_LINE` = **2048 byte**, không tính `\n` nhưng có tính `\r`.
  - Dòng dài hơn → server trả **đúng một** `ERR|-|LINE_TOO_LONG|...` rồi bỏ cả dòng đó, kể cả khi dòng đến trong nhiều gói TCP. **Server không ngắt kết nối.**
- Server gom byte vào bộ đệm riêng của từng kết nối rồi tách theo `\n`. Vì vậy một lệnh có thể chia ra nhiều gói, và nhiều lệnh có thể nằm chung một gói.
- Ngoại lệ duy nhất với khung dòng: sau dòng `EVT|FILE_BEGIN` server gửi **byte thô** của file (mục 4.6.8). Chỉ chiều server → client có byte thô.
- Server trả lời các lệnh của một kết nối theo đúng thứ tự nhận.

## 2. Ba loại thông điệp server gửi

| Dạng | Ý nghĩa |
|---|---|
| `OK\|<CMD>\|...` | Lệnh `<CMD>` thành công, sau đó là các trường kết quả |
| `ERR\|<CMD>\|<mã>\|<thông báo>` | Lệnh `<CMD>` bị từ chối. `<mã>` là chuỗi chữ hoa (mục 3). `<thông báo>` là câu cho người đọc, có thể đổi giữa các phiên bản, client không nên dựa vào nó |
| `EVT\|<LOẠI>\|...` | Sự kiện server tự đẩy (mục 4.3, 4.4, 4.6) |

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
| `INTERNAL` (`E_INTERNAL`) | Lỗi nội bộ, ví dụ không ghi được `data/accounts.txt`, hết chỗ cấp phòng/yêu cầu, hoặc không khởi tạo được ván | `REGISTER`, `CHPASS`, lệnh phòng, `START` |
| `RATE_LIMIT` (`E_RATE_LIMIT`) | Gửi quá nhanh (mục 4.7); lệnh không có tác dụng | `CHAT`, `WOLF_VOTE`, `HISTORY` |

Mã lỗi của phòng nằm ở mục 4.4, mã lỗi trong ván ở mục 4.6.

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
| `HISTORY` | 0 | có |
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
| `START` | 0 | có |
| `CHAT` | 1 (`text`, **tail**) | có |
| `WOLF_VOTE` | 1 (`u`) | có |
| `WOLFSEER` | 1 (`u`) | có |
| `SEE` | 1 (`u`) | có |
| `GUARD` | 1 (`u`) | có |
| `WITCH_SAVE` | 0 | có |
| `WITCH_POISON` | 1 (`u`) | có |
| `WITCH_SKIP` | 0 | có |
| `NOMINATE` | 1 (`u`) | có |
| `NOMINATE_SKIP` | 0 | có |
| `FINAL` | 1 (`HANG/SPARE`) | có |
| `SHOOT` | 1 (`u`) | có |
| `QUIT_GAME` | 0 | có |

**Cột `tail`:** chỉ `ROOM_CREATE` và `CHAT` có `tail`=1: tham số cuối lấy hết phần còn lại của dòng, kể cả `|`. Vì vậy `ROOM_CREATE|a|b` có tên là `a|b` và bị từ chối với `BAD_ROOM_NAME` (không phải `BAD_FIELDS`), còn `CHAT|a|b` gửi nội dung `a|b`. Với mọi lệnh khác, thừa tham số → `BAD_FIELDS`.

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

**`HISTORY`** — tối đa `HISTORY_SIZE` = 10 ván gần nhất **của chính người gửi** (tên lấy từ phiên, không phân biệt hoa thường), mới nhất trước.

| | |
|---|---|
| Thành công | `OK\|HISTORY\|<n>\|<id>:<end_unix>:<VILLAGE/WOLVES/IDIOT>:<vai>:<WIN/LOSE>:<thay đổi điểm>,...` (`n` mục; `n` = 0 thì trường cuối rỗng) |
| Lỗi | `RATE_LIMIT` (mục 4.7) |

`<id>` là mã ván, `<end_unix>` là giờ kết thúc (giây Unix), ba trường sau là bên thắng, vai và kết quả của người gửi. `<thay đổi điểm>` viết như trong `GAME_RESULT`: `+3`, `-1`, `0`.

```
> HISTORY
< OK|HISTORY|2|2:1797925502:VILLAGE:SEER:WIN:+3,1:1797925439:WOLVES:VILLAGER:LOSE:0
```

Ván đã rời giữa chừng vẫn có trong lịch sử (tính `LOSE`). Ván bị hủy do tắt server không có. Dữ liệu lấy từ `logs/games/index.txt` (mục 6) nên còn qua các lần khởi động lại; server chỉ đọc `HISTORY_TAIL` = 256 KB cuối file, ván cũ hơn phần đó không hiện.

### 4.2 Phiên

- Mỗi tài khoản chỉ có **một** phiên. Đăng nhập ở nơi khác thì phiên cũ nhận `EVT|KICKED|...` rồi bị đóng; phiên mới đăng nhập bình thường.
- Gửi `KICKED` là **cố gắng hết sức**: nếu client cũ không đọc (tồn đọng nhiều dữ liệu chưa đọc hoặc chạm giới hạn 256 KB hàng đợi) thì có thể bị ngắt mà không thấy sự kiện này.
- Mất kết nối **ngoài ván** = đăng xuất. Mất kết nối **giữa ván** thì người đó được giữ chỗ `T_RECONNECT` giây (mục 4.6.9). `LOGOUT` giữa ván vẫn là rời ván ngay (mục 4.6.5).
- **Phiên và phòng:** khi `LOGOUT`, hoặc khi mất kết nối mà không ở trong ván, người đó **rời phòng** (cả phòng nhận `EVT|ROOM_LEAVE|u|DISCONNECTED`; `LOGOUT` giữa ván thì rời ván trước), yêu cầu xin vào của họ và các lời mời gửi cho họ bị huỷ (không báo cho chính họ). Người mất kết nối giữa ván **vẫn là thành viên phòng**, kể cả quyền chủ phòng, cho tới khi hết hạn giữ chỗ hoặc ván kết thúc. **Đăng nhập nơi khác** (kick phiên cũ) thì giữ nguyên chỗ trong phòng và trong ván, quyền chủ phòng, yêu cầu và lời mời. Mọi phiên mới của người đang ở phòng (đăng nhập lại hoặc tiếp quản) nhận thêm, sau `OK|LOGIN`: `EVT|ROOM_INFO`, rồi `EVT|JOIN_REQ|u` cho từng yêu cầu đang chờ (nếu là chủ phòng); người có lời mời đang chờ nhận `EVT|INVITED` cho từng lời mời; người đang trong ván nhận tiếp khối `RESYNC` (mục 4.6.9).

### 4.3 Sự kiện

| Sự kiện | Khi nào |
|---|---|
| `EVT\|KICKED\|<thông báo>` (`EV_KICKED`) | Gửi cho phiên cũ khi tài khoản đăng nhập nơi khác; ngay sau đó kết nối bị đóng |

Sự kiện phòng ở mục 4.4, sự kiện ván ở mục 4.6.

### 4.4 Phòng chơi

**Quy tắc chung**
- Phòng có trạng thái `WAITING` hoặc `PLAYING`. `START` chuyển sang `PLAYING`; ván kết thúc thì về `WAITING`. Khi `PLAYING`, `JOIN_REQ`, `JOIN_ACCEPT`, `JOIN_REJECT`, `INVITE`, `KICK`, `ROLESET`, `START` bị từ chối với `ROOM_PLAYING`.
- Mỗi user ở tối đa 1 phòng (một hàm duy nhất kiểm tra), có tối đa 1 yêu cầu xin vào đang chờ. Tối đa `MAX_PLAYERS` = 12 người/phòng. Phòng đầu tiên có id 1; id tăng dần và **không bao giờ dùng lại**.
- **Tên phòng:** bỏ dấu cách hai đầu, rồi phải dài 1–32 byte (`ROOM_NAME_MAX`), không có `|`, không có byte điều khiển (< 0x20 hoặc 0x7F). UTF-8 được chấp nhận; tên **không cần duy nhất**. Sai → `BAD_ROOM_NAME`.
- **Tên vai** (`ROLESET`, không phân biệt hoa thường): `WOLFSEER`, `SEER`, `GUARD`, `WITCH`, `HUNTER`, `ELDER`, `IDIOT` (tức Sói tiên tri, Tiên tri, Bảo vệ, Phù thủy, Thợ săn, Già làng, Kẻ ngốc). Ma sói và Dân làng luôn có. Mặc định **bật hết** các vai đặc biệt. Giá trị `on`/`off` không phân biệt hoa thường; server trả và phát `ON`/`OFF`.
- **Id phòng** (`JOIN_REQ`, `INVITE_ACCEPT`, `INVITE_REJECT`) phải là số nguyên thập phân dương thuần (không dấu, không khoảng trắng, không chữ). Sai dạng → `NO_SUCH_ROOM` (`JOIN_REQ`) hoặc `NO_INVITE` (`INVITE_ACCEPT`/`INVITE_REJECT`).
- **Hết hạn:** yêu cầu xin vào và lời mời hết hạn sau `T_INVITE_EXPIRE` = 60 s × `WW_TIME_SCALE`. Server quét hạn trong vòng `poll` (timeout của `poll` = hạn gần nhất). Khi ván bắt đầu, mọi yêu cầu và lời mời của phòng bị huỷ ngay (mục 4.6.1).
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
- Chủ phòng rời (hoặc mất kết nối khi không ở trong ván; giữa ván thì chỉ khi hết hạn giữ chỗ hoặc ván kết thúc mà họ chưa quay lại) → quyền chủ chuyển cho người vào phòng sớm nhất còn lại; phòng hết người thì bị xoá.
- Yêu cầu và lời mời **thuộc về phòng**: khi đổi chủ, chủ mới nhận lại `EVT|JOIN_REQ|u` cho mọi yêu cầu đang chờ. Khi phòng bị xoá hoặc ván bắt đầu, người xin vào nhận `JOIN_RESULT|<id>|CANCELLED` và người được mời nhận `INVITE_END|<id>|CANCELLED` (chủ phòng không nhận gì thêm).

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
| `EVT\|JOIN_RESULT\|<roomId>\|<lý do>` (`EV_JOIN_RESULT`) | người xin vào | `REJECTED`, `EXPIRED`, `CANCELLED` (phòng bị xoá hoặc ván bắt đầu). Khi được chấp nhận, người xin **không** nhận `JOIN_RESULT` mà nhận `EVT\|ROOM_INFO` |
| `EVT\|INVITED\|<roomId>\|<tên phòng>\|<chủ>` (`EV_INVITED`) | người được mời | có lời mời mới (hoặc gửi lại khi đăng nhập lại) |
| `EVT\|INVITE_END\|<roomId>\|<lý do>` (`EV_INVITE_END`) | người được mời | lời mời mất hiệu lực: `EXPIRED`, `CANCELLED` (phòng bị xoá, ván bắt đầu, hoặc người đó vào phòng khác) |
| `EVT\|INVITE_RESULT\|<u>\|<kết quả>` (`EV_INVITE_RESULT`) | chủ phòng | `ACCEPTED`, `REJECTED`, `EXPIRED`, `CANCELLED` |
| `EVT\|ROOM_INFO\|...` (`EV_ROOM_INFO`) | người mới vào phòng; phiên đăng nhập lại | cùng định dạng với `OK\|ROOM_INFO\|...` |
| `EVT\|ROOM_JOIN\|<u>` (`EV_ROOM_JOIN`) | các thành viên đã có | `u` vào phòng |
| `EVT\|ROOM_LEAVE\|<u>\|<lý do>` (`EV_ROOM_LEAVE`) | các thành viên còn lại | `u` ra khỏi phòng: `LEFT`, `KICKED`, `DISCONNECTED` |
| `EVT\|ROOM_OWNER\|<u>` (`EV_ROOM_OWNER`) | cả phòng | `u` là chủ phòng mới |
| `EVT\|ROLESET\|<TÊN VAI>\|<ON/OFF>` (`EV_ROLESET`) | cả phòng | bộ vai đổi |
| `EVT\|KICKED_FROM_ROOM\|<roomId>` (`EV_KICKED_FROM_ROOM`) | người bị đuổi | bị chủ phòng đuổi (người còn lại nhận `ROOM_LEAVE\|u\|KICKED`) |

Giá trị lý do/kết quả (`RS_*`): `LEFT`, `KICKED`, `DISCONNECTED`, `CANCELLED`, `EXPIRED`, `REJECTED`, `ACCEPTED`. Giá trị bật/tắt: `ON`, `OFF`.

### 4.5 Tên vai và pha

Khai báo một lần trong `common/protocol.h`.

- **Vai** (9): `WOLF`, `VILLAGER`, `WOLFSEER`, `SEER`, `GUARD`, `WITCH`, `HUNTER`, `ELDER`, `IDIOT` (Ma sói, Dân làng, Sói tiên tri, Tiên tri, Bảo vệ, Phù thủy, Thợ săn, Già làng, Kẻ ngốc).
- **Pha** (10): `ROLE_REVEAL`, `NIGHT`, `WITCH`, `DAY_ANNOUNCE`, `HUNTER`, `DISCUSS`, `NOMINATE`, `DEFENSE`, `FINAL_VOTE`, `ENDED`.

### 4.6 Trong ván

`user` luôn lấy từ phiên của kết nối; tham số client gửi chỉ là **đối tượng** của lệnh. Tên đối tượng không phân biệt hoa thường; server trả tên gốc.

#### 4.6.1 Bắt đầu ván — `START`

Chỉ chủ phòng. Thứ tự kiểm tra:

| # | Kiểm tra | Lỗi |
|---|---|---|
| 1 | đang ở phòng | `NOT_IN_ROOM` (ghi `ACCESS_DENIED`) |
| 2 | là chủ phòng | `NOT_OWNER` (ghi `ACCESS_DENIED`) |
| 3 | phòng đang `WAITING` | `ROOM_PLAYING` |
| 4 | có ít nhất `MIN_PLAYERS` = 5 người | `NOT_ENOUGH_PLAYERS` (`E_NOT_ENOUGH_PLAYERS`) |
| 5 | mọi thành viên đang có phiên | `PLAYER_OFFLINE` (`E_PLAYER_OFFLINE`; hiện không xảy ra vì phòng `WAITING` tự bỏ người mất kết nối) |
| 6 | chia vai, tạo ván được | `INTERNAL` |

Khi bắt đầu được: mọi yêu cầu xin vào và lời mời của phòng bị huỷ (`JOIN_RESULT|<id>|CANCELLED` cho người xin, `INVITE_END|<id>|CANCELLED` cho người được mời; chủ phòng không nhận gì), rồi mỗi người chơi nhận `EVT|GAME_START`, `EVT|ROLE` (riêng), `EVT|PHASE|ROLE_REVEAL`. Chủ phòng nhận `OK|START` **sau** ba dòng này, nên client không được giả định `OK` đến trước sự kiện.

`game_id` là mã ván, tăng dần từ 1 và **không trùng qua các lần khởi động**: lúc khởi động server quét `logs/games/`, mã đầu = mã lớn nhất trong các tên `game_<id>.log` cộng 1 (không có file nào thì 1). Log ván mở ở chế độ tạo mới, file đã tồn tại thì tăng mã, không bao giờ ghi đè. Thứ tự tên trong `GAME_START` là thứ tự chỗ ngồi (thứ tự vào phòng).

#### 4.6.2 Lệnh

Mọi lệnh trong bảng đều có thể bị từ chối trước đó ở tầng chung: `BAD_FIELDS`, `AUTH_REQUIRED` (mục 3). Các lỗi dưới đây liệt kê **theo thứ tự kiểm tra**.

| Lệnh | Ai, khi nào | Thành công | Lỗi (theo thứ tự) |
|---|---|---|---|
| `WOLF_VOTE\|u` | Sói còn sống (cả Sói tiên tri), `NIGHT`; đổi phiếu được tới hết pha | `OK\|WOLF_VOTE\|<u>`, rồi `EVT\|WOLF_VOTE` cho mọi Sói còn sống | `NOT_IN_GAME`, `RATE_LIMIT`, `BAD_TARGET` (tên không có trong ván), `DEAD`, `WRONG_PHASE`, `WRONG_ROLE`, `BAD_TARGET` (mục tiêu đã chết hoặc là Sói) |
| `WOLFSEER\|u` | Sói tiên tri, `NIGHT`, 1 lần/đêm | `OK\|WOLFSEER\|<u>\|SEER` hoặc `NOT_SEER` | `NOT_IN_GAME`, `BAD_TARGET` (tên lạ), `DEAD`, `WRONG_PHASE`, `WRONG_ROLE`, `ALREADY_ACTED`, `BAD_TARGET` (đã chết hoặc chính mình) |
| `SEE\|u` | Tiên tri, `NIGHT`, 1 lần/đêm | `OK\|SEE\|<u>\|WOLF` hoặc `NOT_WOLF` | như `WOLFSEER` |
| `GUARD\|u` | Bảo vệ, `NIGHT`, 1 lần/đêm | `OK\|GUARD\|<u>` | `NOT_IN_GAME`, `BAD_TARGET` (tên lạ), `DEAD`, `WRONG_PHASE`, `WRONG_ROLE`, `ALREADY_ACTED`, `BAD_TARGET` (đã chết, chính mình, hoặc người đã bảo vệ đêm trước) |
| `WITCH_SAVE` | Phù thủy, `WITCH` | `OK\|WITCH_SAVE\|<người bị cắn>` | `NOT_IN_GAME`, `DEAD`, `WRONG_PHASE`, `WRONG_ROLE`, `ALREADY_ACTED` (đã `WITCH_SKIP`), `NO_POTION`, `NO_BITE` |
| `WITCH_POISON\|u` | Phù thủy, `WITCH` | `OK\|WITCH_POISON\|<u>` | `NOT_IN_GAME`, `BAD_TARGET` (tên lạ), `DEAD`, `WRONG_PHASE`, `WRONG_ROLE`, `ALREADY_ACTED`, `NO_POTION`, `BAD_TARGET` (đã chết hoặc chính mình) |
| `WITCH_SKIP` | Phù thủy, `WITCH` | `OK\|WITCH_SKIP` | `NOT_IN_GAME`, `DEAD`, `WRONG_PHASE`, `WRONG_ROLE`, `ALREADY_ACTED` |
| `NOMINATE\|u` | người còn sống, `NOMINATE`, 1 lần (không đổi) | `OK\|NOMINATE\|<u>` | `NOT_IN_GAME`, `BAD_TARGET` (tên lạ), `DEAD`, `WRONG_PHASE`, `ALREADY_ACTED`, `BAD_TARGET` (đã chết hoặc chính mình) |
| `NOMINATE_SKIP` | như `NOMINATE` | `OK\|NOMINATE_SKIP` | `NOT_IN_GAME`, `DEAD`, `WRONG_PHASE`, `ALREADY_ACTED` |
| `FINAL\|HANG/SPARE` | người còn sống trừ người trên giàn, `FINAL_VOTE`, 1 lần; giá trị không phân biệt hoa thường | `OK\|FINAL\|HANG` hoặc `OK\|FINAL\|SPARE` | `NOT_IN_GAME`, `BAD_VALUE`, `DEAD`, `WRONG_PHASE`, `WRONG_ROLE` (là người trên giàn), `ALREADY_ACTED`, `BAD_TARGET` (người trên giàn không còn sống) |
| `SHOOT\|u` | Thợ săn vừa chết, `HUNTER`, 1 lần | `OK\|SHOOT\|<u>` | `NOT_IN_GAME`, `BAD_TARGET` (tên lạ), `WRONG_PHASE`, `WRONG_ROLE`, `ALREADY_ACTED`, `BAD_TARGET` (đã chết hoặc chính mình) |
| `CHAT\|text` | xem 4.6.7 | `EVT\|CHAT\|...` rồi `OK\|CHAT` | `RATE_LIMIT`, `NOT_IN_ROOM`, `BAD_VALUE` (rỗng hoặc toàn dấu cách/tab), `WRONG_CHANNEL` |
| `QUIT_GAME` | người đang trong ván, kể cả đã chết | `OK\|QUIT_GAME` | `NOT_IN_GAME` |

- `NOT_IN_GAME`: người gửi không ở phòng đang chơi, hoặc ván đã sang `ENDED`.
- **Mọi** lần từ chối lệnh trong ván (mọi lệnh trên, và `CHAT` sai kênh) đều ghi `ACCESS_DENIED <CMD> <mã>`. Riêng `CHAT` bị `NOT_IN_ROOM` hoặc `BAD_VALUE` thì không ghi. `RATE_LIMIT` không phải `ACCESS_DENIED` (mục 4.7).

Mã lỗi mới: `NOT_IN_GAME` (`E_NOT_IN_GAME`), `DEAD` (`E_DEAD`), `WRONG_PHASE` (`E_WRONG_PHASE`), `WRONG_ROLE` (`E_WRONG_ROLE`), `ALREADY_ACTED` (`E_ALREADY_ACTED`), `NO_POTION` (`E_NO_POTION`), `NO_BITE` (`E_NO_BITE`), `WRONG_CHANNEL` (`E_WRONG_CHANNEL`). Dùng lại `BAD_TARGET`, `BAD_VALUE`, `NOT_IN_ROOM`, `INTERNAL`.

#### 4.6.3 Sự kiện

"Người chơi còn trong phòng" = người trong ván (sống và chết) chưa rời ván.

| Sự kiện | Người nhận | Khi nào |
|---|---|---|
| `EVT\|GAME_START\|<game_id>\|<n>\|u1,u2,...` (`EV_GAME_START`) | mọi người chơi | bắt đầu ván |
| `EVT\|ROLE\|<vai>\|<đồng đội Sói u1,u2 hoặc ->` (`EV_ROLE`) | từng người (riêng) | sau `GAME_START`; người không phải Sói luôn là `-` |
| `EVT\|PHASE\|<pha>\|<ngày>\|<giây>` (`EV_PHASE`) | người chơi còn trong phòng | vào mỗi pha; `ENDED` có giây = 0; cũng là dòng cuối khối `RESYNC`, khi đó `<giây>` là thời gian **còn lại** (mục 4.6.9) |
| `EVT\|WOLF_VOTE\|<sói>\|<mục tiêu>` (`EV_WOLF_VOTE`) | Sói còn sống | mỗi lần một Sói chọn hoặc đổi phiếu |
| `EVT\|WITCH_INFO\|<người bị cắn hoặc ->\|<bình cứu 0/1>\|<bình độc 0/1>` (`EV_WITCH_INFO`) | Phù thủy (riêng) | vào pha `WITCH`; báo cả khi người bị cắn đang được bảo vệ |
| `EVT\|DEATH\|<u>\|<vai>\|<nguyên nhân>` (`EV_DEATH`) | người chơi còn trong phòng | công bố cái chết, lật vai |
| `EVT\|NOMINATE_RESULT\|<người lên giàn hoặc ->\|v1:t1,v2:-,...` (`EV_NOMINATE_RESULT`) | người chơi còn trong phòng | hết pha `NOMINATE`; `-` sau dấu `:` = bỏ qua; người không bầu không có trong danh sách (danh sách có thể rỗng) |
| `EVT\|FINAL_RESULT\|<người lên giàn>\|<số TREO>\|<số THA>\|<HANGED/SPARED>\|v1:HANG,v2:SPARE,...` (`EV_FINAL_RESULT`) | người chơi còn trong phòng | hết pha `FINAL_VOTE` |
| `EVT\|HUNTER_TURN\|<thợ săn>` (`EV_HUNTER_TURN`) | người chơi còn trong phòng | vào pha `HUNTER` |
| `EVT\|CHAT\|<kênh>\|<người gửi>\|<nội dung>` (`EV_CHAT`) | xem 4.6.7 | mỗi `CHAT` hợp lệ |
| `EVT\|GAME_END\|<VILLAGE/WOLVES/IDIOT>` (`EV_GAME_END`) | người chơi còn trong phòng | ván kết thúc |
| `EVT\|GAME_RESULT\|<u>\|<vai>\|<WIN/LOSE>\|<thay đổi>\|<điểm mới>` (`EV_GAME_RESULT`) | người chơi còn trong phòng | ngay sau `GAME_END`, mỗi người trong ván một dòng (kể cả người đã rời) |
| `EVT\|FILE_BEGIN\|<tên>\|<số byte>` (`EV_FILE_BEGIN`) | người chơi còn trong phòng | sau các `GAME_RESULT`; theo sau là byte thô của file log (mục 4.6.8) |
| `EVT\|FILE_END\|<tên>` (`EV_FILE_END`) | người chơi còn trong phòng | ngay sau byte cuối của file |
| `EVT\|PLAYER_DC\|<u>` (`EV_PLAYER_DC`) | người chơi còn trong phòng | `u` mất kết nối giữa ván, đang được giữ chỗ; có thể đến muộn (mục 4.6.9) |
| `EVT\|PLAYER_BACK\|<u>` (`EV_PLAYER_BACK`) | người chơi còn trong phòng, trừ `u` | `u` đã đăng nhập lại trong hạn giữ chỗ; chỉ khi trước đó đã gửi `PLAYER_DC` |
| `EVT\|RESYNC\|...`, `EVT\|RESYNC_INFO\|...`, `EVT\|POTIONS\|...` (`EV_RESYNC`, `EV_RESYNC_INFO`, `EV_POTIONS`) | phiên mới của người đang trong ván (riêng) | trong khối `RESYNC` (mục 4.6.9) |

**Giá trị**

| Trường | Giá trị (`common/protocol.h`) |
|---|---|
| nguyên nhân chết | `NIGHT` (`CAUSE_NIGHT`: chết trong đêm, không nói bị cắn hay bị độc), `HANGED` (`CAUSE_HANGED`), `SHOT` (`CAUSE_SHOT`), `QUIT` (`CAUSE_QUIT`) |
| kênh chat | `PUBLIC` (`CHAN_PUBLIC`), `WOLF` (`CHAN_WOLF`), `DEAD` (`CHAN_DEAD`), `ROOM` (`CHAN_ROOM`) |
| bên thắng | `VILLAGE` (`WINNER_VILLAGE`), `WOLVES` (`WINNER_WOLVES`), `IDIOT` (`WINNER_IDIOT`) |
| kết quả từng người | `WIN` (`RESULT_WIN`), `LOSE` (`RESULT_LOSE`) |
| kết quả soi | `SEE`: `WOLF` (`SEE_WOLF`), `NOT_WOLF` (`SEE_NOT_WOLF`); `WOLFSEER`: `SEER` (`WSEE_SEER`), `NOT_SEER` (`WSEE_NOT_SEER`) |
| phiếu cuối / phán quyết | `HANG` (`FINAL_HANG`), `SPARE` (`FINAL_SPARE`); `HANGED` (`VERDICT_HANGED`), `SPARED` (`VERDICT_SPARED`) |

`<thay đổi>` là điểm mới − điểm cũ: `+3`, `-1`, hoặc `0` (đang 0 điểm mà thua). Điểm được ghi vào `data/accounts.txt` ngay khi ván kết thúc; người rời ván luôn là `LOSE`.

**Bí mật vai.** Vai của người khác chỉ xuất hiện trong `EVT|DEATH`, `EVT|GAME_RESULT`, danh sách đồng đội trong `EVT|ROLE` của Sói, kết quả soi gửi riêng cho người soi (gửi lại trong `RESYNC_INFO` cho đúng người đó), vai người đã chết trong `EVT|RESYNC`, và nội dung file log ván (chỉ gửi **sau** `GAME_END`). `EVT|WITCH_INFO`, `EVT|POTIONS` và `EVT|WOLF_VOTE` chỉ gửi đúng người.

#### 4.6.4 Pha, hẹn giờ và thứ tự dòng

Thời gian: `ROLE_REVEAL` 10 s, `NIGHT` 60, `WITCH` 20, `DAY_ANNOUNCE` 5, `HUNTER` 20, `DISCUSS` 120, `NOMINATE` 30, `DEFENSE` 30, `FINAL_VOTE` 20, đều × `WW_TIME_SCALE`. `<giây>` trong `EVT|PHASE` là thời lượng đã nhân, làm tròn lên; riêng trong khối `RESYNC` là thời gian còn lại của pha.

Kết thúc sớm (server đổi pha ngay, hẹn giờ cũ bị huỷ):

| Pha | Kết thúc sớm khi |
|---|---|
| `NIGHT` | mọi Sói còn sống chọn cùng một người, và Tiên tri, Sói tiên tri, Bảo vệ còn sống đã hành động |
| `WITCH` | Phù thủy `WITCH_SKIP`, đã dùng bình và không còn việc gì làm được, hoặc Phù thủy không còn sống (đã rời ván) |
| `HUNTER` | Thợ săn đã bắn, không còn Thợ săn chờ bắn (đã rời ván), hoặc không còn ai để bắn |
| `NOMINATE` | mọi người còn sống đã `NOMINATE` hoặc `NOMINATE_SKIP` |
| `DEFENSE` | người trên giàn không còn sống (đã rời ván) |
| `FINAL_VOTE` | mọi người có quyền đã bỏ phiếu, hoặc người trên giàn không còn sống |

`ROLE_REVEAL`, `DAY_ANNOUNCE`, `DISCUSS` luôn chạy hết giờ.

**Người mất kết nối** (đang được giữ chỗ) vẫn tính là còn sống và còn việc phải làm: pha **không** kết thúc sớm vì họ vắng, và nếu họ chưa làm gì khi hết giờ thì tính là bỏ qua. Phiếu và hành động đã gửi **trước khi** mất kết nối vẫn được tính.

- Pha `WITCH` có mỗi đêm khi Phù thủy còn sống, kể cả khi đã hết bình.
- Người chết ban đêm được công bố (`DEATH`) trước `PHASE|DAY_ANNOUNCE`; nếu đã đủ điều kiện thắng thì ván kết thúc khi hết `DAY_ANNOUNCE` (có Thợ săn vừa chết thì bắn trước, xét sau).
- Thợ săn chết trong đêm: `DAY_ANNOUNCE` → `HUNTER` → `DISCUSS`. Thợ săn bị treo: `FINAL_VOTE` → `HUNTER` → `NIGHT`.
- Nếu người trên giàn đã chết hoặc rời ván khi đang `DEFENSE`, server chuyển **thẳng sang `NIGHT`**: không có `FINAL_VOTE` và không có `FINAL_RESULT`.

**Thứ tự dòng khi một pha kết thúc:**

1. `NOMINATE_RESULT` hoặc `FINAL_RESULT` (nếu vừa hết pha đó)
2. các `DEATH`
3. `HUNTER_TURN` (nếu vào `HUNTER`)
4. `WITCH_INFO` (riêng, nếu vào `WITCH`)
5. `PHASE` của pha mới
6. nếu pha mới là `ENDED`: `GAME_END`, các `GAME_RESULT`, file log (`FILE_BEGIN`, byte thô, `FILE_END`), rồi `ROOM_LEAVE|u|DISCONNECTED` (và `ROOM_OWNER` nếu là chủ) cho người đang mất kết nối, rồi `ROOM_INFO` (phòng đã về `WAITING`) — **trừ khi có người rời làm ván kết thúc**, khi đó theo thứ tự dưới đây

**Thứ tự khi việc rời ván làm ván kết thúc:** `DEATH` (`QUIT`; không có nếu người rời đã chết) → `ROOM_LEAVE` (và `ROOM_OWNER` nếu chủ rời) → `PHASE|ENDED` → `GAME_END` → `GAME_RESULT`… → file log → `ROOM_LEAVE|DISCONNECTED` của người đang mất kết nối → `ROOM_INFO`. Phần từ `PHASE|ENDED` chạy ở vòng server kế tiếp, sau khi người rời đã ra khỏi phòng. Nếu việc rời ván làm xong sớm một pha, các dòng của lần đổi pha đó (ví dụ `NOMINATE_RESULT`) đến trước `ROOM_LEAVE`.

**Ván kết thúc khi có người đang mất kết nối:** họ **không** bị tính là rời ván, được chấm điểm theo phe như mọi người, không nhận file, và bị đưa ra khỏi phòng với lý do `DISCONNECTED` sau khối file, trước `ROOM_INFO`. "Đang mất kết nối" ở đây là tài khoản không có phiên nào lúc đó.

#### 4.6.5 Rời ván

`QUIT_GAME`, `ROOM_LEAVE`, `LOGOUT` giữa ván và **mất kết nối quá `T_RECONNECT`** đều là **rời ván**. Mất kết nối chưa quá hạn thì chỉ là giữ chỗ (mục 4.6.9).

- Người đó chết ngay (nếu còn sống): người chơi còn lại nhận `EVT|DEATH|u|<vai>|QUIT`, sau đó server xét thắng thua. Người rời không nhận dòng nào của ván nữa, kể cả `DEATH` của chính mình.
- Người đó **rời phòng** luôn (`EVT|ROOM_LEAVE|u|LEFT` với `QUIT_GAME`/`ROOM_LEAVE`, `DISCONNECTED` với `LOGOUT`/hết hạn giữ chỗ) và vào phòng khác được ngay. Phản hồi: `OK|QUIT_GAME`, `OK|ROOM_LEAVE` hoặc `OK|LOGOUT`.
- Bị tính **thua** khi chấm điểm, kể cả khi đã chết từ trước và phe mình thắng.
- **Ngoại lệ:** khi ván đã sang `ENDED` (đang chờ gửi phần kết thúc), rời phòng chỉ là rời phòng: không tính là rời ván, điểm chấm theo phe, không ghi `QUIT_GAME`.

#### 4.6.6 Đăng nhập nơi khác giữa ván

Phiên mới **tiếp quản chỗ**: không có `DEATH`, `PLAYER_DC` hay `PLAYER_BACK`, phiên cũ nhận `KICKED`, phiên mới nhận `EVT|ROOM_INFO`, khối `RESYNC` (mục 4.6.9), rồi các sự kiện tiếp theo và gửi được lệnh trong ván.

#### 4.6.7 Chat theo kênh

`EVT|CHAT|<kênh>|<người gửi>|<nội dung>`: nội dung là trường cuối, có thể chứa `|`. Người gửi cũng nhận lại dòng của mình. Nếu cả dòng dài hơn `MAX_LINE` thì nội dung bị cắt ở ranh giới ký tự UTF-8.

| Trạng thái người gửi | Kênh | Người nhận |
|---|---|---|
| phòng `WAITING` | `ROOM` | mọi thành viên phòng |
| đã chết (mọi pha) | `DEAD` | người đã chết còn trong phòng |
| còn sống, Sói, `ROLE_REVEAL`/`NIGHT`/`WITCH` | `WOLF` | Sói còn sống |
| còn sống, không phải Sói, `ROLE_REVEAL`/`NIGHT`/`WITCH` | — | `WRONG_CHANNEL` |
| còn sống, `DEFENSE` | `PUBLIC` cho người trên giàn; người khác `WRONG_CHANNEL` | mọi người chơi còn trong phòng |
| còn sống, các pha khác | `PUBLIC` | mọi người chơi còn trong phòng |

Người chết vẫn đọc kênh công khai nhưng không đọc kênh Sói; người sống không bao giờ nhận kênh người chết. Trong khoảng rất ngắn ván đã `ENDED` mà phòng chưa về `WAITING`, `CHAT` nhận `WRONG_CHANNEL`.

#### 4.6.8 Gửi file log ván

Khi ván kết thúc, sau các `GAME_RESULT` và trước `ROOM_INFO`, server gửi file log của ván (mục 6):

```
EVT|FILE_BEGIN|game_7.log|<số byte>\n
<đúng <số byte> byte thô>EVT|FILE_END|game_7.log\n
```

- Sau `\n` của `FILE_BEGIN` là **đúng** `<số byte>` byte nội dung file. Server không chèn gì: `FILE_END` bắt đầu ngay sau byte cuối. Nội dung có nhiều `\n` và có thể chứa dòng trông như thông điệp giao thức, nên **client phải đọc theo số byte**, không tách dòng.
- Ba phần được xếp vào hàng đợi ra liền nhau, không dòng nào chen giữa. Một lần `recv` có thể chứa cả dòng trước, byte file và dòng sau, hoặc chỉ một mẩu của chúng.
- **Ai nhận:** người chơi còn trong phòng và đang có kết nối lúc ván kết thúc, kể cả người đã chết. Người đã rời ván và người đang mất kết nối không nhận.
- **Không gửi file** khi không mở, ghi hoặc đọc lại được log, hoặc khi file lớn hơn `GAMELOG_SEND_MAX` = 192 KB (`server.log` có dòng `ERROR`); `GAME_END`, `GAME_RESULT`, `ROOM_INFO` vẫn gửi như thường. Ván bị hủy do tắt server cũng không gửi.
- **Tên hợp lệ:** `[A-Za-z0-9_.-]{1,64}`, không bắt đầu bằng `.`; server luôn đặt `game_<id>.log`.
- File nằm trong hàng đợi ra nên chịu giới hạn `OUTQ_LIMIT` = 256 KB (mục 5); `GAMELOG_SEND_MAX` chừa 64 KB cho các dòng kết quả. Phiếu cắn và các dòng rớt/vào lại đã được chặn ở 64 KB (mục 6) nên chỉ ván dài bất thường mới tới mức đó.

**Client đi kèm** (`client/filerecv.c`) ghi vào `downloads/<tên>.part.<pid>` (tính từ thư mục đang chạy client), thấy `FILE_END` đúng tên mới đổi thành `downloads/<tên>` (ghi đè file cùng tên):

| Tình huống | Client làm gì |
|---|---|
| tên không hợp lệ, hoặc không mở/ghi được file | vẫn đọc bỏ đúng `<số byte>` byte, báo lỗi ở `FILE_END`, chạy tiếp |
| `FILE_BEGIN` sai định dạng, `<số byte>` không phải số hoặc lớn hơn 16 MiB | không biết ranh giới → ngắt kết nối, thoát mã 1 |
| dòng ngay sau byte thô không phải `FILE_END` | luồng đã lệch → xóa file tạm, ngắt kết nối, thoát mã 1 |
| `FILE_END` khác tên | xóa file tạm, báo lỗi, chạy tiếp |
| mất kết nối hoặc `/exit` khi đang nhận | xóa file tạm |

Client bị dừng bằng Ctrl+C giữa lúc nhận có thể để lại file `.part.<pid>`.

#### 4.6.9 Giữ chỗ khi mất kết nối và `RESYNC`

**Giữ chỗ.** Khi một người đang trong ván (sống hoặc đã chết, chưa rời ván) mất kết nối:

- Người chơi còn lại nhận `EVT|PLAYER_DC|u` (có hạn mức, xem dưới). Người đó vẫn là thành viên phòng (vẫn là chủ phòng nếu đang là chủ) và vẫn được tính như trước: còn sống thì vẫn còn sống.
- Hạn giữ chỗ là `T_RECONNECT` = 90 s × `WW_TIME_SCALE`. **Mỗi lần** mất kết nối được trọn hạn mới.
- Đăng nhập lại trong hạn: người khác nhận `EVT|PLAYER_BACK|u` (nếu đã nhận `PLAYER_DC`), người quay lại nhận `OK|LOGIN`, `EVT|ROOM_INFO` và khối `RESYNC`.
- **Hạn mức thông báo:** mỗi người chơi trong ván có `DC_NOTICE_BURST` = 5 token, mỗi `DC_NOTICE_SEC` = 5 giây **thật** hồi 1 (không nhân `WW_TIME_SCALE`); kết nối lại không làm đầy lại. Mỗi `PLAYER_DC` tốn 1 token. Hết token thì server chưa báo gì; khi có token mà người đó vẫn vắng thì gửi `PLAYER_DC` lúc đó, còn nếu đã quay lại thì không có cả `PLAYER_DC` lẫn `PLAYER_BACK`. Vì vậy hai dòng này xen kẽ nhau (ngoại lệ hiếm: `u` rớt tiếp đúng lúc server đang gửi `PLAYER_BACK` thì có người nhận hai `PLAYER_DC` liền); dòng cuối cùng nhận được luôn là trạng thái đã báo mới nhất. Hạn giữ chỗ không đổi: vẫn tính từ lúc mất kết nối.
- Quá hạn: như chủ động rời ván (mục 4.6.5): `EVT|DEATH|u|<vai>|QUIT` (nếu còn sống), xét thắng thua, `EVT|ROOM_LEAVE|u|DISCONNECTED`, tính thua.
- Ván kết thúc trước khi họ quay lại: xem mục 4.6.4. Đăng nhập trong khoảng rất ngắn ván đã `ENDED` mà chưa gửi phần kết thúc thì không có `PLAYER_BACK` và không có `RESYNC`, nhưng vẫn tính là đang kết nối.
- Người rớt đúng lúc server đang gửi `GAME_START` có thể khiến người khác thấy `PLAYER_DC` trước `GAME_START`.
- Khóa đăng nhập (mục 4.1) áp dụng cả lúc quay lại: tài khoản đang bị khóa thì phải đợi, hạn giữ chỗ vẫn chạy.

**Khối `RESYNC`.** Gửi cho **mọi phiên mới** của người đang trong ván (kết nối lại và tiếp quản), sau `OK|LOGIN` và `EVT|ROOM_INFO`, các dòng liền nhau theo đúng thứ tự:

| Dòng | Khi nào |
|---|---|
| `EVT\|RESYNC\|<game_id>\|<n>\|<tâm điểm>\|<u>:<ALIVE/DEAD>:<vai/->:<ON/OFF>,...` | luôn có; người chơi theo thứ tự chỗ ngồi. `<vai>` chỉ có khi `DEAD`, người còn sống (kể cả chính mình) là `-`. `OFF` = đã báo `PLAYER_DC` mà chưa báo `PLAYER_BACK`, còn lại `ON` (người vừa rớt mà `PLAYER_DC` còn bị hoãn vẫn là `ON`); người nhận luôn là `ON`; người đã rời ván: `ON` nếu tài khoản đang có phiên, `OFF` nếu không. `<tâm điểm>`: người trên giàn ở `DEFENSE`/`FINAL_VOTE`, Thợ săn đang chờ bắn ở `HUNTER`, còn lại `-` |
| `EVT\|ROLE\|<vai>\|<đồng đội/->` | luôn có, như lúc bắt đầu ván |
| `EVT\|RESYNC_INFO\|<đêm>\|<nội dung>` | mỗi kết quả riêng của người nhận, theo thứ tự có, kể cả kết quả có trong lúc họ vắng mặt; nội dung là dòng gốc bỏ tiền tố `OK\|`/`EVT\|`: `SEE\|u\|WOLF`, `WOLFSEER\|u\|SEER`, `WITCH_INFO\|u\|1\|1` |
| `EVT\|POTIONS\|<cứu 0/1>\|<độc 0/1>` | người nhận là Phù thủy còn sống: số bình còn **hiện tại** |
| `EVT\|WOLF_VOTE\|<sói>\|<mục tiêu>` | pha `NIGHT`, người nhận là Sói còn sống: phiếu đêm nay của từng Sói còn sống (mục tiêu còn sống) |
| `EVT\|PHASE\|<pha>\|<ngày>\|<giây còn lại>` | luôn có, dòng **cuối** khối; giây làm tròn lên, tối thiểu 0 |

Giá trị: `ALIVE` (`VAL_ALIVE`), `DEAD` (`VAL_DEAD`), `ON`/`OFF` (`VAL_ON`/`VAL_OFF`).

Ví dụ lấy từ server thật (ván 7 người, đêm 2, `gus` đã chết). `ann` là Sói tiên tri, đồng đội `bob` đã chọn cắn `dan`:

```
OK|LOGIN|ann
EVT|ROOM_INFO|1|G|ann|PLAYING|7/12|ann,bob,cid,dan,eve,fay,gus|WOLFSEER,SEER,GUARD,WITCH,HUNTER,ELDER,IDIOT
EVT|RESYNC|1|7|-|ann:ALIVE:-:ON,bob:ALIVE:-:ON,cid:ALIVE:-:ON,dan:ALIVE:-:ON,eve:ALIVE:-:ON,fay:ALIVE:-:ON,gus:DEAD:VILLAGER:ON
EVT|ROLE|WOLFSEER|bob
EVT|RESYNC_INFO|1|WOLFSEER|fay|SEER
EVT|WOLF_VOTE|bob|dan
EVT|PHASE|NIGHT|2|3
```

Cùng ván đó, Phù thủy `cid`:

```
OK|LOGIN|cid
EVT|ROOM_INFO|1|G|ann|PLAYING|7/12|ann,bob,cid,dan,eve,fay,gus|WOLFSEER,SEER,GUARD,WITCH,HUNTER,ELDER,IDIOT
EVT|RESYNC|1|7|-|ann:ALIVE:-:ON,bob:ALIVE:-:ON,cid:ALIVE:-:ON,dan:ALIVE:-:ON,eve:ALIVE:-:ON,fay:ALIVE:-:ON,gus:DEAD:VILLAGER:ON
EVT|ROLE|WITCH|-
EVT|RESYNC_INFO|1|WITCH_INFO|gus|1|1
EVT|POTIONS|1|1
EVT|PHASE|NIGHT|2|3
```

**`RESYNC` không chứa:**

- mình đã hành động hay bỏ phiếu trong pha này chưa (làm lại việc chỉ được làm một lần thì bị từ chối, thường là `ALREADY_ACTED`, Phù thủy dùng lại bình đã dùng thì `NO_POTION`; `WOLF_VOTE` vẫn đổi được, và Sói thấy phiếu hiện tại của mình trong khối);
- những người Bảo vệ đã chọn (kể cả đêm trước);
- Phù thủy đã cứu hay đầu độc ai;
- kết quả các lần đề cử, treo/tha đã qua và nguyên nhân chết;
- chat và các sự kiện khác đã lỡ trong lúc vắng mặt (server không phát lại).

### 4.7 Giới hạn tốc độ

`CHAT`, `WOLF_VOTE` và `HISTORY` dùng **chung một xô token** cho mỗi tài khoản: chứa tối đa `RATE_BURST` = 10, hồi `RATE_PER_SEC` = 5 token mỗi giây **thật** (không nhân `WW_TIME_SCALE`). Mỗi lệnh qua được bước này tốn 1 token, kể cả khi sau đó bị từ chối vì lý do khác. Hết token → `ERR|<CMD>|RATE_LIMIT|...`, lệnh không có tác dụng, kết nối không bị ngắt.

- Xô đi theo **tài khoản**: đăng nhập nơi khác (tiếp quản) thì phiên mới nhận lại xô của phiên cũ; ngắt kết nối hoặc `LOGOUT` rồi đăng nhập lại cũng không được đầy lại (server nhớ xô của `MAX_CLIENTS` = 200 phiên kết thúc gần nhất, trong bộ nhớ). Xô chỉ hồi theo thời gian.
- Vị trí trong thứ tự kiểm tra (sau `BAD_FIELDS`, `AUTH_REQUIRED`): `CHAT` và `HISTORY` kiểm tra hạn mức trước mọi kiểm tra riêng; `WOLF_VOTE` kiểm tra sau `NOT_IN_GAME` (người không ở trong ván không tốn token) và trước `BAD_TARGET`.
- `server.log` chỉ ghi `RATE_LIMIT <CMD>` ở lần từ chối đầu của mỗi đợt (đợt mới bắt đầu sau khi lại có lệnh được nhận).

## 5. Hành vi kết nối

- **Hàng đợi ra:** mỗi kết nối có hàng đợi gửi riêng, và server chỉ `send()` khi socket báo `POLLOUT`. Có hai ngoại lệ, mỗi trường hợp gửi một lần và không chờ: lần gửi nốt khi đóng kết nối, và dòng `SERVER_FULL` cho kết nối bị từ chối vì server đầy (kết nối này chưa có hàng đợi). Nếu hàng đợi vượt `OUTQ_LIMIT` = **256 KB** (client không đọc dữ liệu), server **ngắt kết nối đó**. Các client khác không bị chậm.
- **Đọc công bằng:** mỗi vòng `poll`, server đọc tối đa `READ_BUDGET` = 64 KB từ một kết nối.
- **Đóng kết nối:** khi server chủ động đóng, nó gửi nốt hàng đợi ra một lần, không chờ, rồi đóng (phần socket chưa nhận kịp thì mất). Kết nối bị ngắt vì hàng đợi vượt giới hạn thì không gửi nốt. Client nên in cả dòng cuối nếu dòng đó không có `\n`.
- Client rớt đột ngột (RST) không làm server dừng: server bỏ qua `SIGPIPE`.
- **Rớt mạng không có FIN** (rút dây, mất wifi): server bật TCP keepalive trên mỗi kết nối (`KEEPALIVE_IDLE` = 15 s, `KEEPALIVE_INTVL` = 5 s, `KEEPALIVE_CNT` = 3) và `TCP_USER_TIMEOUT` = 30 s cho dữ liệu chưa được xác nhận, nên phát hiện trong khoảng 30 giây (giây thật, không nhân `WW_TIME_SCALE`). Một client còn sống nhưng dừng đọc quá lâu (ví dụ Ctrl+Z) khi cửa sổ TCP đã đầy cũng có thể bị ngắt theo cách này.

## 6. Lưu trữ và log server

**`data/accounts.txt`** — mỗi dòng `username:crypt_hash:score:wins:losses:games:created_unix`. Ghi ra `accounts.txt.tmp` rồi `rename()`; file có quyền `0600`. Nếu file tồn tại nhưng không đọc được thì server **từ chối khởi động**. Dòng hỏng bị bỏ qua và được đếm (`bad=` trong log `ACCOUNTS_LOADED`).

**`logs/games/game_<id>.log`** — log của một ván, ghi ngay khi sự kiện xảy ra và `fflush` từng dòng (server chết giữa ván vẫn còn phần đã ghi). Ví dụ một ván 5 người (lấy từ server thật; `ann`, `bob`, ... là tên tài khoản):

```
=== VAN 1 | phong 1 | bat dau 2026-12-22 14:43:51 ===
BO VAI: WOLFSEER=ON SEER=ON GUARD=ON WITCH=ON HUNTER=ON ELDER=ON IDIOT=ON
NGUOI CHOI (5):
  ann 127.0.0.1:49414 VILLAGER
  bob 127.0.0.1:49418 GUARD
  cid 127.0.0.1:49424 WOLF
  dan 127.0.0.1:49438 VILLAGER
  eve 127.0.0.1:49452 SEER
[14:43:51] --- DEM 1: NIGHT ---
[14:43:51] cid (WOLF) chon can dan
[14:43:51] cid (WOLF) chon can ann
[14:43:51] bob (GUARD) bao ve ann
[14:43:51] eve (SEER) soi cid: WOLF
[14:43:51] KET QUA CAN: ann
[14:43:51] ann song (duoc bao ve hoac duoc cuu)
[14:43:51] --- NGAY 1: DAY_ANNOUNCE ---
[14:43:51] --- NGAY 1: DISCUSS ---
[14:43:57] --- NGAY 1: NOMINATE ---
[14:43:57] ann de cu cid
[14:43:57] bob de cu cid
[14:43:57] cid de cu ann
[14:43:57] dan bo phieu trang
[14:43:57] eve de cu cid
[14:43:57] KET QUA DE CU: cid | ann:cid,bob:cid,cid:ann,dan:-,eve:cid
[14:43:57] --- NGAY 1: DEFENSE ---
[14:43:59] --- NGAY 1: FINAL_VOTE ---
[14:43:59] ann bo phieu HANG
[14:43:59] bob bo phieu HANG
[14:43:59] dan bo phieu SPARE
[14:43:59] eve bo phieu HANG
[14:43:59] KET QUA TREO: cid | TREO 3 THA 1 | HANGED | ann:HANG,bob:HANG,dan:SPARE,eve:HANG
[14:43:59] CHET: cid (WOLF) HANGED
=== KET THUC 2026-12-22 14:43:59 | THANG: VILLAGE ===
  ann VILLAGER WIN +3 -> 3
  bob GUARD WIN +3 -> 3
  cid WOLF LOSE 0 -> 0
  dan VILLAGER WIN +3 -> 3
  eve SEER WIN +3 -> 3
```

Các dòng khác, cũng lấy từ server thật (ván 7 người):

```
[14:44:00] dan (WOLFSEER) soi eve: SEER
[14:44:00] --- DEM 1: WITCH ---
[14:44:00] bob (WITCH) cuu ann
[14:44:00] bob (WITCH) dau doc fay
[14:44:00] CHET: fay (HUNTER) POISONED
[14:44:01] --- THO SAN: fay ---
[14:44:01] fay (HUNTER) ban cid
[14:44:01] CHET: cid (WOLF) SHOT
[14:44:01] ann roi van
[14:44:01] CHET: ann (VILLAGER) QUIT
```

- Phần đầu và phần `KET THUC` không có giờ ở đầu dòng. Bộ vai theo thứ tự `ROLE_SPECIALS`; IP:port là của phiên lúc bắt đầu ván.
- Nguyên nhân chết là nguyên nhân **thật**: `BITTEN`, `POISONED`, `HANGED`, `SHOT`, `QUIT` (khác `EVT|DEATH`).
- Còn có: `<u> (WITCH) bo qua`, `KET QUA CAN: -` (hòa hoặc không ai bỏ phiếu), `Gia lang <u> mat 1 mang`, `KET QUA DE CU: - | ...` (không ai lên giàn).
- Phiếu đề cử cho người đã chết/rời ván trước khi kiểm ghi `<người bầu>:<mục tiêu>(huy)`. Phiếu của người rời ván sau khi đã bầu không còn trong dòng kết quả (dòng hành động của họ vẫn còn).
- Người trên giàn rời ván giữa `FINAL_VOTE`: dòng `KET QUA TREO` có thêm ` | da roi van` ở cuối.
- Phiếu cắn lặp lại đúng mục tiêu cũ trong đêm không ghi. Khi log đã đạt `GAMELOG_VOTE_MAX` = 64 KB thì ghi một dòng `(log qua dai: luoc bo bot cac dong lap lai)` và bỏ các dòng phiếu cắn, `mat ket noi`, `ket noi lai` sau đó; mọi dòng khác vẫn ghi. File lớn hơn `GAMELOG_SEND_MAX` = 192 KB thì không gửi cho ai (`server.log` có một dòng `ERROR`), kết quả vẫn gửi đủ.
- Rớt và vào lại giữa ván ghi `<u> mat ket noi` và `<u> ket noi lai` (có giờ ở đầu dòng như các dòng khác); quá hạn giữ chỗ thì ghi như rời ván (`<u> roi van`). Tiếp quản không ghi.
- Ký tự điều khiển bị thay bằng `?`. Chat **không** ghi vào log ván.

**`logs/games/index.txt`** — mỗi ván kết thúc thêm một dòng `id|end_unix|bên thắng|u:VAI:WIN/LOSE:thay đổi,...` (mọi người trong ván, kể cả người đã rời):

```
1|1797925439|VILLAGE|ann:VILLAGER:WIN:+3,bob:GUARD:WIN:+3,cid:WOLF:LOSE:0,dan:VILLAGER:WIN:+3,eve:SEER:WIN:+3
```

Dòng cuối bị cắt dở và dòng hỏng bị bỏ qua khi đọc; trước khi ghi thêm, server xuống dòng nếu dòng cuối dở.

**Tắt server khi còn ván** (`SIGINT`/`SIGTERM`): ván đang chạy bị hủy — log ván thêm dòng `VAN BI HUY: server dung`, `server.log` ghi `GAME_ABORT`, **không** tính điểm, không vào `index.txt`, không gửi `DEATH`, `GAME_END` hay file, không tính ai rời ván. Ván đã `ENDED` đang chờ gửi phần kết thúc thì hoàn tất bình thường (có điểm).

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
| `PLAYER_DC`, `PLAYER_BACK` | mất kết nối giữa ván / đăng nhập lại trong hạn giữ chỗ (`room=`) |
| `ACCESS_DENIED` | lệnh bị từ chối vì chưa đăng nhập; lệnh chủ phòng (kể cả `START`) do người không phải chủ gửi (`<CMD> khong phai chu phong`) hoặc do người không ở phòng nào gửi (`<CMD> khong o phong nao`); lệnh trong ván bị từ chối (`<CMD> <mã>`, mục 4.6.2) |
| `ROOM_CREATE`, `ROOM_DELETE` | tạo phòng (`id= name=`); phòng bị xoá khi hết người (`id=`) |
| `ROOM_JOIN`, `ROOM_LEAVE` | thành viên vào phòng (`id=`); ra khỏi phòng (`id= reason=LEFT/KICKED/DISCONNECTED`) |
| `ROOM_OWNER` | chuyển chủ phòng (`id= new=`) |
| `ROLESET` | đổi bộ vai (`id= <VAI>=ON/OFF`) |
| `JOIN_REQ`, `JOIN_CANCEL`, `JOIN_ACCEPT`, `JOIN_REJECT`, `JOIN_EXPIRE` | xin vào, huỷ, chấp nhận, từ chối, hết hạn (`id=`, và `target=` với chấp nhận/từ chối) |
| `INVITE`, `INVITE_ACCEPT`, `INVITE_REJECT`, `INVITE_EXPIRE`, `INVITE_CANCEL` | mời, nhận, từ chối, hết hạn lời mời; `INVITE_CANCEL` (`id= target= reason=CANCELLED`) khi lời mời bị huỷ do người được mời vào phòng khác hoặc phòng đầy/đang chơi (`JOIN_CANCEL` cũng ghi khi yêu cầu bị huỷ kiểu này) |
| `KICK` | chủ phòng đuổi thành viên (`id= target=`) |
| `GAME_START` | bắt đầu ván (`room= game= n= players=`; `user` là chủ phòng) |
| `GAME_END` | ván kết thúc (`room= game= winner=`) |
| `QUIT_GAME` | rời ván (`room=`; thêm `via=ROOM_LEAVE`, `via=SESSION_END` hoặc `via=RECONNECT_TIMEOUT` khi không dùng lệnh `QUIT_GAME`) |
| `GAME_ABORT` | ván bị hủy do tắt server (`room= game=`) |
| `RATE_LIMIT` | lần từ chối đầu của mỗi đợt gửi quá nhanh (chi tiết là tên lệnh, mục 4.7) |
| `ERROR` | không ghi được điểm; không đặt được hẹn giờ; không tạo được thư mục `logs/games`; không mở, ghi hoặc đọc lại được log ván; không ghi được `index.txt` (lịch sử ván); log ván quá lớn nên không gửi; hết bộ nhớ khi dựng khối `RESYNC` |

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
| `/history` | `HISTORY`; client đổi kết quả thành mỗi ván một dòng (`#<id>`, giờ kết thúc theo múi giờ của máy chạy client, bên thắng, vai, kết quả, điểm), hoặc in `Chua co van nao`. Dòng sai định dạng thì in nguyên văn |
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
| `/start` | `START` |
| `/bite <u>` | `WOLF_VOTE\|u` |
| `/wsee <u>` | `WOLFSEER\|u` |
| `/see <u>` | `SEE\|u` |
| `/guard <u>` | `GUARD\|u` |
| `/save` | `WITCH_SAVE` |
| `/poison <u>` | `WITCH_POISON\|u` |
| `/pass` | `WITCH_SKIP` |
| `/nominate <u>` | `NOMINATE\|u` |
| `/noone` | `NOMINATE_SKIP` |
| `/hang`, `/spare` | `FINAL\|HANG`, `FINAL\|SPARE` |
| `/shoot <u>` | `SHOOT\|u` |
| `/quit` | `QUIT_GAME` (rời ván; **không** thoát client) |
| `/vote <u>` | `WOLF_VOTE\|u` khi pha là `NIGHT`, ngược lại `NOMINATE\|u` |
| `/skip` | `WITCH_SKIP` khi pha là `WITCH`, ngược lại `NOMINATE_SKIP` |
| `/status` | không gửi; client in pha, ngày, số giây còn lại, vai của mình (kèm đồng đội nếu là Sói), người trên giàn (chỉ trong `DEFENSE` và `FINAL_VOTE`), danh sách sống/chết (người sống đang mất kết nối có ghi chú `(mat ket noi)`) |
| `/exit` | không gửi; client chờ thêm tối đa 500 ms để nhận nốt phản hồi rồi thoát với mã 0 |
| dòng không bắt đầu bằng `/` | `CHAT\|<dòng>` |
| `/<lệnh lạ>` | không gửi; client báo lỗi |

- Dòng kết quả dài hơn `MAX_LINE` không được gửi (không cắt cụt); client báo lỗi.
- File log ván nhận được lưu vào `downloads/game_<id>.log` (mục 4.6.8); client in `Da luu log van vao downloads/game_<id>.log (<n> byte)` thay cho hai dòng `FILE_BEGIN`/`FILE_END`.
- Màu hiển thị: `OK` xanh lá, `ERR` đỏ, `EVT` vàng, thông báo của client xanh lơ. Riêng `EVT|CHAT`: `PUBLIC` màu mặc định, `WOLF` đỏ, `DEAD` xám, `ROOM` xanh lơ. Ký tự điều khiển trong dòng nhận được bị thay bằng `?`.
- **Theo dõi ván:** client nhớ pha, vai, sống/chết, người trên giàn từ `GAME_START`/`ROLE`/`PHASE`/`DEATH`/`NOMINATE_RESULT`/`PLAYER_DC`/`PLAYER_BACK` (hoặc nạp lại từ khối `RESYNC`), tự đếm ngược theo `<giây>` của `PHASE` và in nhắc khi còn 30, 10, 5 giây (mốc không nhỏ hơn độ dài pha thì không nhắc). Client quên ván khi nhận `GAME_END`, `OK|QUIT_GAME`, `OK|ROOM_LEAVE` hoặc `OK|LOGOUT`. Ngoài ván `/status` in `Khong trong van nao`. Sau `RESYNC`, `/status` vẫn cho biết ai đang trên giàn (lấy từ `<tâm điểm>`). Client **không tự kết nối lại**: mở lại client rồi `/login`.
- EOF trên stdin (Ctrl-D) cũng được xử lý như `/exit`. Server đóng kết nối khi client chưa thoát → client in `Mat ket noi toi server` và thoát với mã 1.
