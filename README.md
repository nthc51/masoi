# Ma sói trực tuyến

Trò chơi Ma sói cho 5 đến 12 người, chơi qua mạng TCP trong terminal. Đây là bài tập lớn môn Lập trình mạng (IT4062). Server và client viết bằng C11. Server chạy một luồng với `poll()`, giao tiếp bằng các dòng văn bản. Người chơi đăng ký tài khoản, lập phòng, chơi hết ván, được cộng trừ điểm và nhận file log của ván.

- Chi tiết giao thức: [PROTOCOL.md](PROTOCOL.md)

## 1. Yêu cầu

Ubuntu, hoặc Ubuntu trên WSL2. Cài các gói cần thiết:

```bash
sudo apt update
sudo apt install build-essential libcrypt-dev python3 valgrind
```

`python3` và `valgrind` chỉ cần khi chạy test. Bài đã được build và test trên Ubuntu 26.04 (WSL2), gcc 15.2.

## 2. Build

Chạy trong thư mục gốc của mã nguồn (thư mục có `Makefile`):

```bash
make
```

Kết quả nằm trong `bin/`: `bin/server`, `bin/client` và các file test. `make clean` xóa thư mục `bin/`.

## 3. Chạy

Server (cổng mặc định 5500, muốn đổi thì thêm số cổng, ví dụ `./bin/server 6000`):

```bash
./bin/server
```

Client, ở một cửa sổ terminal khác trên cùng máy:

```bash
./bin/client
```

Client chạy trên máy khác thì thêm địa chỉ IP của máy chạy server, và số cổng nếu không phải 5500:

```bash
./bin/client 192.168.1.10 5500
```

- Nếu server chạy trên Ubuntu cài thẳng vào máy, xem IP của máy đó bằng `hostname -I`. Nếu server chạy trong WSL2, xem phần "Server trong WSL2" ở cuối mục này.
- Hãy chạy server từ thư mục gốc: `data/` và `logs/` được tạo ở thư mục đang đứng. Client cũng tạo `downloads/` ở thư mục đang đứng.
- Dừng server bằng Ctrl+C. Thoát client bằng `/exit`.
- Server báo `net_listen: Address already in use` nghĩa là cổng đang có chương trình khác dùng. Hãy chọn cổng khác.

**Server trong WSL2, client ở máy khác.** WSL2 mặc định dùng mạng riêng (NAT), nên máy khác không vào thẳng được. Cần cho Windows chuyển tiếp cổng. Nếu server dùng cổng khác thì đổi mọi chỗ ghi 5500 trong phần này.

1. Trong WSL, chạy `hostname -I`. Địa chỉ đầu tiên là IP của WSL, chỉ dùng cho `connectaddress` ở bước 2. Máy khác không dùng được địa chỉ này.
2. Trên Windows, mở PowerShell bằng quyền quản trị rồi chạy:

   ```powershell
   netsh interface portproxy add v4tov4 listenport=5500 listenaddress=0.0.0.0 connectport=5500 connectaddress=<IP của WSL>
   New-NetFirewallRule -DisplayName masoi -Direction Inbound -Protocol TCP -LocalPort 5500 -Action Allow
   ```

3. Trên Windows, chạy `ipconfig` và lấy địa chỉ IPv4 của card Wi-Fi hoặc Ethernet. Máy khác nối tới địa chỉ này: `./bin/client <IP của Windows> 5500`.

IP của WSL có thể đổi sau khi khởi động lại máy hoặc WSL. Khi đó làm lại bước 1 và lệnh `netsh` ở bước 2. Chơi xong, gỡ cả hai quy tắc, cũng bằng PowerShell quyền quản trị:

```powershell
netsh interface portproxy delete v4tov4 listenport=5500 listenaddress=0.0.0.0
Remove-NetFirewallRule -DisplayName masoi
```

## 4. Chơi thử trong 5 phút

Một người làm được hết. Mở 6 cửa sổ terminal, tất cả đứng ở thư mục gốc: 1 cho server, 5 cho người chơi `ann`, `bob`, `cid`, `dan`, `eve`.

**Bước 1. Chạy server** ở cửa sổ thứ nhất:

```bash
./bin/server
```

**Bước 2. Mở client** ở mỗi cửa sổ trong 5 cửa sổ còn lại:

```bash
./bin/client
```

**Bước 3. Cửa sổ `ann`** đăng ký, đăng nhập và lập phòng. Người lập phòng là chủ phòng:

```text
/register ann matkhau1
/login ann matkhau1
/create Phong choi thu
```

Dòng `OK|ROOM_CREATE|1|Phong choi thu` cho biết phòng có số 1. Nếu server đã chạy từ trước và số khác 1 thì dùng số đó ở bước 4.

Tài khoản được giữ lại sau khi tắt server. Từ lần chơi thứ hai, bỏ dòng `/register` ở bước 3 và bước 4, chỉ cần `/login`. Nếu vẫn gõ `/register`, server trả `ERR|REGISTER|USER_EXISTS|Ten dang nhap da ton tai`; cứ gõ tiếp `/login`.

**Bước 4. Đưa từng người vào phòng.** Yêu cầu xin vào chỉ chờ 60 giây, nên hãy làm xong một người rồi mới sang người tiếp theo. Ở cửa sổ `bob`, đăng ký và xin vào phòng 1:

```text
/register bob matkhau1
/login bob matkhau1
/join 1
```

Sang ngay cửa sổ `ann` để nhận `bob`:

```text
/accept bob
```

Lặp lại hai việc trên cho `cid`, `dan`, `eve`, mỗi lần thay `bob` bằng tên tương ứng. Nếu quá 60 giây, người đó gõ lại `/join 1`.

**Bước 5. Bắt đầu ván.** Khi đã nhận đủ 4 người, ở cửa sổ `ann` gõ:

```text
/start
```

**Bước 6. Xem vai.** Vai được chia ngẫu nhiên, nên mỗi lần chơi một khác. Mỗi cửa sổ hiện một dòng như `EVT|ROLE|SEER|-`; chữ sau `ROLE` là vai của người đó. Ván 5 người luôn có 1 Ma sói. Trong các vai đặc biệt chỉ có Tiên tri và Bảo vệ xuất hiện, còn lại là 2 Dân làng.

**Bước 7. Đêm 1** bắt đầu sau 10 giây, khi hiện `EVT|PHASE|NIGHT|1|60`. Mỗi cửa sổ gõ theo vai của mình:

| Vai trên màn hình | Tên | Ban đêm gõ | Ghi chú |
|---|---|---|---|
| `WOLF` | Ma sói | `/bite <tên>` | cắn một người khác mình; đổi được tới khi hết đêm |
| `SEER` | Tiên tri | `/see <tên>` | biết ngay người đó là Sói (`WOLF`) hay không (`NOT_WOLF`) |
| `GUARD` | Bảo vệ | `/guard <tên>` | bảo vệ một người, không phải chính mình, không chọn cùng một người hai đêm liền |
| `VILLAGER` | Dân làng | không gõ gì | chờ trời sáng |

Cả ba vai trên gõ xong thì đêm kết thúc ngay. Nếu còn thiếu một lệnh, đêm kéo dài đủ 60 giây. Để thử, cho Tiên tri soi đúng Ma sói, và cho Bảo vệ chọn đúng người bị cắn thì không ai chết.

**Bước 8. Ban ngày** đi qua các pha sau. Người chết trong đêm bị lật vai và không còn bỏ phiếu được.

| Pha trên màn hình | Dài | Việc cần làm |
|---|---|---|
| `DAY_ANNOUNCE` | 5 giây | đọc xem đêm qua ai chết (`EVT\|DEATH\|...`) |
| `DISCUSS` | 120 giây | gõ chữ bình thường, không có `/`, để nói chuyện. Pha này luôn chạy hết giờ |
| `NOMINATE` | 30 giây | mỗi người còn sống gõ `/vote <tên>` để đưa một người lên giàn, hoặc `/skip` để bỏ qua. Không tự bầu mình. Bỏ phiếu rồi thì không đổi được |
| `DEFENSE` | 30 giây | chỉ người trên giàn nói được |
| `FINAL_VOTE` | 20 giây | người còn sống, trừ người trên giàn, gõ `/hang` (treo) hoặc `/spare` (tha) |

Muốn phe Dân thắng ngay ngày 1: ở `NOMINATE`, mọi cửa sổ trừ Ma sói gõ `/vote <tên của Ma sói>`, cửa sổ Ma sói gõ `/skip`. Ở `FINAL_VOTE`, mọi cửa sổ trừ Ma sói gõ `/hang`. Nếu hòa phiếu, được tha, hoặc treo nhầm người mà chưa bên nào thắng, trời tối và lặp lại từ bước 7.

**Ván từ 6 người trở lên** có thêm các lượt sau. Mỗi lượt chỉ có khi vai đó đang bật. Ván 5 người bỏ qua phần này.

*Phù thủy (từ 6 người).* Hết pha `NIGHT` là pha `WITCH`, dài 20 giây, mỗi đêm khi Phù thủy còn sống. Chỉ Phù thủy nhận dòng cho biết Sói chọn cắn ai, còn bình cứu không, còn bình độc không (1 là còn, 0 là hết). Dòng dưới là `eve` bị cắn, còn cả hai bình; nếu không ai bị cắn thì chỗ tên là `-`:

```text
EVT|WITCH_INFO|eve|1|1
EVT|PHASE|WITCH|1|20
```

- `/save` cứu người bị cắn, kể cả chính mình. `/poison <tên>` đầu độc một người khác. Mỗi bình dùng một lần cho cả ván, và có thể dùng cả hai trong một đêm.
- `/pass` kết thúc pha ngay. `/save` hay `/poison` chỉ kết thúc pha khi sau đó không còn bình nào dùng được trong đêm. Ví dụ cứu xong mà còn bình độc thì pha vẫn chờ: gõ `/poison <tên>` hoặc `/pass`. Không gõ gì thì hết 20 giây.
- Đã hết cả hai bình thì pha này vẫn có; Phù thủy gõ `/pass` để khỏi chờ.
- Người khác chỉ thấy `EVT|PHASE|WITCH|1|20` và chờ. Lúc này Sói vẫn chat riêng được, người chết chat với nhau được, còn lại thì chat bị từ chối (`WRONG_CHANNEL`).

*Thợ săn (từ 7 người).* Thợ săn chết vì bị cắn, bị đầu độc hoặc bị treo thì được bắn một người. Tự rời ván thì không được. Mọi người thấy:

```text
EVT|HUNTER_TURN|dan
EVT|PHASE|HUNTER|1|20
```

- Người có tên trong dòng đó có 20 giây để gõ `/shoot <tên>`. Bắn xong thì pha kết thúc ngay; người bị bắn chết và lật vai, ví dụ `EVT|DEATH|bob|WOLF|SHOT`. Hết giờ thì không ai bị bắn.
- Chết ban đêm thì lượt bắn đến sau `DAY_ANNOUNCE`, trước `DISCUSS`. Bị treo thì lượt bắn đến ngay sau khi treo. Trong lúc chờ, người còn sống chat công khai được.

*Sói tiên tri (từ 7 người).* Người có vai `WOLFSEER` vừa cắn cùng Sói bằng `/bite <tên>`, vừa soi một người mỗi đêm bằng `/wsee <tên>`. Kết quả hiện ngay, ví dụ `OK|WOLFSEER|gus|SEER` (là Tiên tri) hoặc `OK|WOLFSEER|ann|NOT_SEER`. Từ 7 người, pha `NIGHT` kết thúc sớm khi mọi Sói đã chọn cùng một người và Tiên tri, Bảo vệ, Sói tiên tri còn sống đều đã hành động.

**Bước 9. Kết thúc.** Mỗi cửa sổ hiện bên thắng, vai và điểm của mọi người, rồi báo đã lưu file log:

```text
EVT|GAME_END|VILLAGE
EVT|GAME_RESULT|ann|VILLAGER|WIN|+3|3
EVT|GAME_RESULT|bob|VILLAGER|WIN|+3|3
EVT|GAME_RESULT|cid|WOLF|LOSE|0|0
EVT|GAME_RESULT|dan|SEER|WIN|+3|3
EVT|GAME_RESULT|eve|GUARD|WIN|+3|3
Da luu log van vao downloads/game_1.log (1302 byte)
```

Gõ `/history`, `/profile`, `/top` để xem lịch sử, điểm và bảng xếp hạng. Phòng vẫn còn, `ann` gõ `/start` là chơi ván mới. Lúc nào cũng gõ được `/status` để xem tình hình:

```text
Pha DEFENSE (ngay 1), con 30 s. Vai: GUARD. Tren gian: cid. Song: ann, bob, cid, dan, eve. Chet: -
```

Màn hình hiện nguyên văn dòng giao thức của server. Cách đọc:

| Dòng | Nghĩa |
|---|---|
| `OK\|...` (xanh lá) | lệnh vừa gõ thành công |
| `ERR\|<lệnh>\|<mã>\|<lý do>` (đỏ) | lệnh bị từ chối, kèm lý do |
| `EVT\|...` (vàng) | tin server tự gửi |
| `EVT\|PHASE\|<pha>\|<ngày>\|<giây>` | pha mới, ngày thứ mấy, dài bao nhiêu giây |
| `EVT\|CHAT\|<kênh>\|<người>\|<nội dung>` | chat: công khai màu thường, kênh Sói đỏ, kênh người chết xám, trong phòng chờ xanh lơ |

## 5. Chế độ demo

Biến môi trường `WW_TIME_SCALE` nhân mọi thời gian của ván với một hệ số. Đặt khi chạy server:

```bash
WW_TIME_SCALE=0.2 ./bin/server
```

| Thời gian (giây) | Bình thường | `0.2` |
|---|---|---|
| Xem vai | 10 | 2 |
| Đêm | 60 | 12 |
| Phù thủy, Thợ săn, treo/tha | 20 | 4 |
| Công bố | 5 | 1 |
| Thảo luận | 120 | 24 |
| Bầu người lên giàn, biện hộ | 30 | 6 |
| Giữ chỗ khi mất kết nối | 90 | 18 |
| Yêu cầu xin vào, lời mời hết hạn; khóa đăng nhập | 60 | 12 |

Với `0.2`, mỗi người chỉ có 6 giây để bầu và 4 giây để chọn treo hay tha. Một người gõ cho cả 5 cửa sổ sẽ không kịp; khi đó nên dùng `0.5` hoặc để bình thường.

## 6. Lệnh của client

Gõ `/help` để xem danh sách ngay trong client. Dòng không bắt đầu bằng `/` được gửi thành chat. Client chỉ gửi lệnh, mọi kiểm tra luật là của server.

**Tài khoản**

| Lệnh | Tác dụng |
|---|---|
| `/register <tên> <mật khẩu>` | tạo tài khoản. Tên 3 đến 20 ký tự gồm chữ không dấu, số, `_`. Mật khẩu 6 đến 64 ký tự, không có dấu cách và dấu gạch đứng |
| `/login <tên> <mật khẩu>` | đăng nhập |
| `/logout` | đăng xuất. Đang trong ván thì tính là rời ván |
| `/chpass <cũ> <mới>` | đổi mật khẩu |
| `/profile [tên]` | điểm, số ván thắng, thua, tổng số ván của mình hoặc của người khác |
| `/top` | 10 người điểm cao nhất |
| `/online` | những người đang đăng nhập |
| `/history` | tối đa 10 ván gần nhất của mình |

**Phòng**

| Lệnh | Tác dụng |
|---|---|
| `/rooms` | danh sách phòng |
| `/create <tên phòng>` | lập phòng và làm chủ phòng |
| `/info`, `/roles` | thông tin phòng đang ở, gồm các vai đang bật |
| `/join <số phòng>` | xin vào phòng |
| `/cancel` | hủy yêu cầu xin vào |
| `/agree <số phòng>`, `/decline <số phòng>` | nhận hoặc từ chối lời mời |
| `/leave` | rời phòng. Đang trong ván thì tính là rời ván |
| `/accept <tên>`, `/reject <tên>` | chủ phòng: nhận hoặc từ chối người xin vào |
| `/invite <tên>` | chủ phòng: mời người đang online và chưa ở phòng nào |
| `/kick <tên>` | chủ phòng: đuổi người khỏi phòng, chỉ khi chưa chơi |
| `/role <vai> on\|off` | chủ phòng: bật tắt vai đặc biệt, ví dụ `/role witch off`. Tên vai ở mục 7 |
| `/start` | chủ phòng: bắt đầu ván, cần 5 đến 12 người |

**Trong ván**

| Lệnh | Ai dùng, khi nào |
|---|---|
| `/bite <tên>` | Sói, ban đêm: chọn người để cắn |
| `/wsee <tên>` | Sói tiên tri, ban đêm: soi xem có phải Tiên tri không |
| `/see <tên>` | Tiên tri, ban đêm: soi xem có phải Sói không |
| `/guard <tên>` | Bảo vệ, ban đêm |
| `/save` | Phù thủy: cứu người bị cắn |
| `/poison <tên>` | Phù thủy: đầu độc một người |
| `/pass` | Phù thủy: không làm gì thêm |
| `/shoot <tên>` | Thợ săn vừa chết: bắn một người |
| `/nominate <tên>`, `/noone` | người còn sống, pha `NOMINATE`: đưa một người lên giàn, hoặc không chọn ai |
| `/hang`, `/spare` | người còn sống trừ người trên giàn, pha `FINAL_VOTE`: treo hoặc tha |
| `/vote <tên>` | lệnh gõ tắt: ban đêm là `/bite`, lúc khác là `/nominate` |
| `/skip` | lệnh gõ tắt: pha Phù thủy là `/pass`, lúc khác là `/noone` |
| `/status` | pha, thời gian còn lại, vai của mình, ai trên giàn, ai sống, ai chết |
| `/quit` | rời ván (tính là thua) và rời luôn phòng, không thoát client. Muốn chơi tiếp thì đợi ván đó xong rồi `/join` hoặc được mời lại |

**Khác**

| Lệnh | Tác dụng |
|---|---|
| `/help` | danh sách lệnh |
| `/exit` | thoát client. Đang trong ván thì được giữ chỗ 90 giây |
| `/ping` | thử kết nối, server trả `OK\|PING\|PONG` |
| `/raw <dòng>` | gửi nguyên văn một dòng giao thức, để thử server |

## 7. Luật chơi tóm tắt

Mỗi đêm Sói cắn một người. Mỗi ngày cả làng bàn bạc rồi có thể treo cổ một người.

| Vai | Tên trong lệnh | Có từ | Khả năng |
|---|---|---|---|
| Ma sói | `WOLF` | 5 người | cùng các Sói khác chọn người để cắn, chat riêng ban đêm |
| Sói tiên tri | `WOLFSEER` | 7 người | là một trong các Sói, mỗi đêm soi một người có phải Tiên tri không |
| Tiên tri | `SEER` | 5 người | mỗi đêm soi một người có phải Sói không |
| Bảo vệ | `GUARD` | 5 người | mỗi đêm chặn vết cắn cho một người, không chọn mình, không chọn một người hai đêm liền |
| Phù thủy | `WITCH` | 6 người | một bình cứu và một bình độc cho cả ván, biết ai bị cắn |
| Thợ săn | `HUNTER` | 7 người | khi chết được bắn một người, trừ khi tự rời ván |
| Kẻ ngốc | `IDIOT` | 8 người | thắng một mình nếu bị treo cổ |
| Già làng | `ELDER` | 9 người | chịu được một lần bị cắn |
| Dân làng | `VILLAGER` | 5 người | không có khả năng riêng |

- Số Sói: 1 khi có 5 hoặc 6 người, 2 khi có 7 đến 9 người, 3 khi có 10 đến 12 người.
- Mặc định mọi vai đặc biệt đều bật. Vai bị tắt được thay bằng Dân làng (Sói tiên tri bị tắt thì thay bằng Ma sói).
- Hòa phiếu cắn thì không ai bị cắn. Hòa phiếu bầu thì không ai lên giàn. Chỉ treo khi phiếu treo nhiều hơn phiếu tha.
- **Phe Dân thắng** khi hết Sói. **Phe Sói thắng** khi số Sói còn sống bằng hoặc hơn số người còn lại. **Kẻ ngốc thắng** khi bị treo cổ.
- Thắng +3 điểm, thua −1 điểm, điểm không xuống dưới 0. Thắng thua tính theo phe, kể cả người đã chết. Kẻ ngốc chỉ thắng khi bị treo.

## 8. Mất kết nối, vào lại và những điều dễ bất ngờ

Client không tự kết nối lại. Khi bị rớt giữa ván, hoặc lỡ gõ `/exit`, hãy mở lại client rồi đăng nhập trong 90 giây:

```text
/login bob matkhau1
```

Server gửi lại vai, pha, thời gian còn lại, ai sống ai chết và các kết quả riêng đã có (ví dụ kết quả soi). Gõ `/status` để xem gọn.

- **Rời ván luôn tính là thua**, kể cả khi bạn đã chết từ trước hoặc phe bạn thắng. Rời ván gồm `/quit`, `/leave`, `/logout` giữa ván, và vắng mặt quá 90 giây. Nếu còn sống, bạn chết ngay và bị lật vai. Bạn cũng ra khỏi phòng: khi ván đó xong, phải `/join` hoặc được mời lại.
- Nếu ván kết thúc khi bạn đang vắng nhưng chưa quá 90 giây, điểm vẫn tính theo phe như bình thường. Bạn không nhận file log và bị đưa ra khỏi phòng.
- **Phiếu và hành động đã gửi trước khi mất kết nối vẫn được tính.** Trong lúc vắng, bạn vẫn là người còn sống, và pha không kết thúc sớm vì phải chờ bạn.
- **Sai mật khẩu 5 lần liên tiếp thì tài khoản bị khóa đăng nhập 60 giây**, với cả chủ tài khoản dù gõ đúng. Nếu bạn đang rớt giữa ván, 90 giây giữ chỗ vẫn chạy.
- Đăng nhập ở nơi khác thì phiên cũ bị ngắt, phiên mới tiếp quản chỗ trong phòng và trong ván, không tính là rời ván.
- Rút dây hay mất wifi thì server cần khoảng 30 giây mới phát hiện. 90 giây giữ chỗ tính từ lúc phát hiện.
- Gửi chat, phiếu cắn hoặc `/history` quá nhanh (hơn 10 lệnh dồn dập, sau đó 5 lệnh mỗi giây) thì bị từ chối với `RATE_LIMIT`.

## 9. Dữ liệu và log

| File | Nội dung |
|---|---|
| `data/accounts.txt` | tài khoản, mật khẩu đã băm SHA-512 có salt, điểm |
| `logs/server.log` | hoạt động server: kết nối, đăng nhập, thao tác phòng, ván, và các lần bị từ chối (`ACCESS_DENIED`) |
| `logs/games/game_<id>.log` | log từng ván: vai, hành động, phiếu bầu, người chết, điểm |
| `logs/games/index.txt` | kết quả các ván, dùng cho `/history` |
| `downloads/game_<id>.log` | phía client: log ván nhận từ server |

Các thư mục được tạo khi cần và không đưa lên git. Muốn làm lại từ đầu thì dừng server rồi xóa `data/` và `logs/`. Định dạng từng file ở mục 6 của [PROTOCOL.md](PROTOCOL.md).

Một đoạn log của ván ở mục 4:

```text
[00:50:44] --- DEM 1: NIGHT ---
[00:50:44] cid (WOLF) chon can ann
[00:50:44] dan (SEER) soi cid: WOLF
[00:50:44] eve (GUARD) bao ve ann
[00:50:44] KET QUA CAN: ann
[00:50:44] ann song (duoc bao ve hoac duoc cuu)
[00:50:44] --- NGAY 1: DAY_ANNOUNCE ---
...
[00:53:20] KET QUA TREO: cid | TREO 4 THA 0 | HANGED | ann:HANG,bob:HANG,dan:HANG,eve:HANG
[00:53:20] CHET: cid (WOLF) HANGED
=== KET THUC 2026-12-23 00:53:20 | THANG: VILLAGE ===
  ann VILLAGER WIN +3 -> 3
  bob VILLAGER WIN +3 -> 3
  cid WOLF LOSE 0 -> 0
  dan SEER WIN +3 -> 3
  eve GUARD WIN +3 -> 3
```

## 10. Test

```bash
make test
make -j4 test
make -j4 valgrind
```

- `make test` chạy lần lượt mọi bộ test. `make -j4 test` chạy 4 bộ cùng lúc, nhanh hơn.
- `make -j4 valgrind` chạy lại tất cả dưới valgrind; rò rỉ hay lỗi bộ nhớ đều làm test hỏng.
- Trên máy 16 nhân, ba lệnh trên mất khoảng 7 phút, 2 phút và 9 phút.
- Chạy riêng một bộ: `make run-test_game`, `make run-test_e2e.py`. Dưới valgrind: `make vg-test_game`.
- Mỗi bộ in dòng tổng kết dạng `test_game: 3335/3335 PASS`. Có bộ nào lỗi thì `make` trả mã khác 0.

| Bộ test | Kiểm tra gì |
|---|---|
| `test_protocol` | tách dòng, tách trường, lệnh gõ của client, `/status`, `/history` |
| `test_net_close` | đóng kết nối, hàng đợi gửi, giới hạn đọc mỗi vòng |
| `test_account` | đăng ký, băm mật khẩu, khóa đăng nhập, đọc ghi file tài khoản |
| `test_room` | luật phòng: xin vào, mời, đuổi, chuyển chủ, hết hạn, mỗi người 1 phòng |
| `test_game` | luật chơi: chia vai, tính kết quả đêm, bỏ phiếu, thắng thua, tính điểm |
| `test_session_takeover` | đăng nhập nơi khác tiếp quản chỗ, giới hạn tốc độ theo tài khoản |
| `test_timer` | hẹn giờ |
| `test_gamelog` | ghi log ván, lịch sử ván |
| `test_filerecv` | client nhận file theo số byte |
| `test_net.py` | gộp gói, chia gói, dòng quá dài, client không đọc, server đầy, client thật |
| `test_session.py` | lệnh tài khoản, đăng nhập một nơi, log server, khởi động lại |
| `test_room.py` | lệnh phòng qua mạng, quyền chủ phòng |
| `test_game_flow.py` | các pha, chat theo kênh, từ chối sai quyền, không lộ vai, trọn ván |
| `test_gamelog.py` | nội dung log ván, gửi file đủ byte, tắt server giữa ván |
| `test_resync.py` | giữ chỗ, vào lại, quá hạn |
| `test_e2e.py` | 5 client thật từ đăng ký tới nhận log; 6 ván ngẫu nhiên từ 5 đến 12 người; người chơi không đọc dữ liệu; tài liệu khớp với code |

`test_e2e.py` in ra seed của các ván ngẫu nhiên. Đặt lại seed bằng `WW_E2E_SEED=<seed> make run-test_e2e.py`. Seed lặp lại cách chọn hành động, còn vai vẫn do server chia ngẫu nhiên.

## 11. Cấu trúc thư mục

```
Makefile
common/
  config.h          hằng số: cổng, giới hạn, thời gian các pha
  protocol.h, .c    tên mọi lệnh, sự kiện, mã lỗi; tách dòng và trường
  util.h, .c        đồng hồ, WW_TIME_SCALE, số ngẫu nhiên
server/
  main.c            khởi động và vòng poll
  net.c             kết nối, bộ đệm vào và ra
  dispatch.c        bảng lệnh, kiểm tra số trường và đăng nhập
  timer.c           hẹn giờ
  account.c         tài khoản, băm mật khẩu, lưu file
  account_cmd.c     lệnh tài khoản, /history
  session.c         phiên, đăng nhập một nơi, giới hạn tốc độ
  room.c            luật phòng
  room_cmd.c        lệnh phòng, xử lý khi một phiên kết thúc
  game.c            luật chơi thuần, không đụng tới mạng
  game_flow.c       chạy các pha theo giờ, gửi sự kiện và file log, giữ chỗ, RESYNC
  game_cmd.c        lệnh trong ván, chat
  flow_log.c        định dạng các dòng log ván
  gamelog.c         đọc ghi file log ván và lịch sử
  logger.c          logs/server.log
client/
  main.c            vòng poll trên bàn phím và socket
  commands.c        đổi lệnh gõ thành dòng giao thức
  ui.c              in màu
  online.c          gom danh sách online nhiều dòng
  game_view.c       theo dõi ván: /status, đếm ngược
  history.c         trình bày /history
  filerecv.c        nhận file log
tests/              unit test (C) và test tích hợp (Python)
docs/plans/         kế hoạch từng bước làm
reference/          code bài đấu giá cũ, chỉ để tham khảo, không build
PROTOCOL.md         mô tả giao thức
```

## 12. Đối chiếu với barem

Các mục được đánh dấu "barem" trong đặc tả. Cột điểm chỉ ghi số có trong đặc tả.

| Yêu cầu | Điểm | Mã nguồn | Test |
|---|---|---|---|
| Quản lý tài khoản (mục 3) | 2 | `server/account.c`, `server/account_cmd.c` | `test_account`, `test_session.py` |
| Phiên (mục 3) | 2 | `server/session.c`, `server/dispatch.c`; giữ chỗ ở `server/game_flow.c` | `test_session_takeover`, `test_session.py`, `test_resync.py` |
| Phòng chơi (mục 5, barem mục 6 và 7) | không ghi | `server/room.c`, `server/room_cmd.c` | `test_room`, `test_room.py` |
| Kiểm soát quyền truy cập (mục 7) | 1 | `server/dispatch.c`, `server/room.c`, `server/game_cmd.c`, `server/game.c` | `test_auth_required` trong `test_session.py`; `t_access_denied` trong `test_room.py` và `test_game_flow.py`; `t_chat_channels` |
| Gửi log ván (mục 8) | 1 | `server/gamelog.c`, `server/flow_log.c`, `server/game_flow.c`, `client/filerecv.c` | `test_gamelog`, `test_filerecv`, `test_gamelog.py`, `t_five_real_clients` trong `test_e2e.py` |

## 13. Giới hạn đã biết

- Mật khẩu đi qua mạng ở dạng rõ, vì đặc tả không dùng TLS. Đừng dùng mật khẩu thật. Mật khẩu cũng hiện trên màn hình khi gõ.
- Tắt server giữa ván thì ván bị hủy, không tính điểm. Client chỉ thấy `Mat ket noi toi server`.
- Phòng chỉ nằm trong bộ nhớ, mất khi tắt server. Tài khoản, điểm và lịch sử ván thì còn.
- Client không tự kết nối lại.
- Ván kết thúc khi bạn vắng mặt thì không có thông báo khi vào lại. Xem kết quả bằng `/history`.
- `downloads/game_<id>.log` bị ghi đè nếu trùng số ván, ví dụ khi chơi trên một server khác.
- `logs/server.log` không tự xoay vòng, sẽ lớn dần.
- Một client cố ý gửi dồn thật nhiều lệnh `REGISTER` hoặc `CHPASS` có thể làm cả server chậm vài giây, vì mỗi lệnh phải băm mật khẩu mà server chỉ có một luồng.
- Server chỉ nghe IPv4, tối đa 200 kết nối cùng lúc.
