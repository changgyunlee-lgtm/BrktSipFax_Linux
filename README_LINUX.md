# BrktSipFax_Linux (Rocky Linux 9.x 포팅 및 운영 가이드)

Windows VS2010 프로젝트(`BrktSipFax_windows_20240320`)를 **Rocky Linux 9.x (GCC 11.2 / Brooktrout SR140)** 환경으로 포팅하고, 삼성 SCM Express 연동 및 운영 기능을 추가한 소스입니다.

---

## 1. 주요 포팅 변경 내역

| 항목 | Windows (기존) | Rocky Linux (포팅 후) |
| :--- | :--- | :--- |
| **문자 인코딩 / 개행** | CP949 / CRLF | UTF-8 / LF |
| **스레드** | `_beginthreadex`, `HANDLE`, `CloseHandle` | `pthread_create`, `pthread_t`, `pthread_join` (`g_stPort[nCh].nIdx` 안전 전달) |
| **동기화** | `CRITICAL_SECTION` | `pthread_mutex_t` (발신 제어 및 로그 파일 동시 쓰기 보호 추가) |
| **시간 / 대기** | `Sleep()`, `SYSTEMTIME`, `GetLocalTime()`, `_ftime()` | `SleepMs()` (`nanosleep`), `gettimeofday()` + `localtime_r()` (glibc 2.34+ 호환) |
| **INI 설정 읽기/쓰기** | `GetPrivateProfileInt/String`, `WritePrivateProfileString` | `linux_compat.h`에 POSIX 호환 함수 직접 구현 |
| **파일 / 디렉토리** | `GetCurrentDirectory`, `CreateDirectory`, `_fsopen`, `\\` | `getcwd`, `mkdir(..., 0755)`, `fopen`, `/` |
| **시그널** | `SIGBREAK` 포함 | `#ifdef SIGBREAK` 분기 + `SIGPIPE` 무시(`SIG_IGN`) |
| **설정 파일 경로** | `C:\Program Files (x86)\Brooktrout\config\...` | `/usr/sys/brooktrout/boston/config/btcall.cfg` (`global_param.h`) |
| **테스트/사용자 설정** | `C:\Brooktrout\Test\TestData.cfg`, `RcvTif` | `./Config/TestData.cfg`, `./Config/UserSetParm.cfg`, `./RcvTif` |

---

## 2. Rocky Linux 추가 구현 및 검증 사항

1. **32비트 빌드 기본 설정 (`Makefile`)**
   - `/usr/sys/brooktrout/boston/bfv.api/linux/bin/11.2/Bostsrv` 및 `bostlib_mt.so`가 32비트(ELF 32-bit)이므로 `BITS ?= 32`로 기본 설정되어 있습니다.
   - `lib` 접두사가 없는 `/usr/sys/brooktrout/boston/bfv.api/linux/lib/11.2/bostlib_mt.so`를 직접 링크합니다.
2. **Multi-GW SIP OPTIONS 상태 감시 (`BrktIpGWStateChkTh`)**
   - Linux `Bostsrv` 6.18.4에서 `BfvIPCallControlNotify` 호출 시 크래시가 발생하므로, POSIX UDP 소켓(ephemeral port) 기반 `SIP OPTIONS` 헬스 체크로 교체했습니다.
   - `Config/TestData.cfg`의 `[GATEWAYS]` 섹션에 최대 16개 VoIP 게이트웨이를 등록할 수 있으며, 활성 GW 중 Round-Robin(`SelectActiveGateway()`)으로 자동 선택합니다.
3. **삼성 SCM Express 발신 연동 (`183 Session Progress` 대응)**
   - 삼성 SCM Express가 `180 Ringing` 없이 `183 Session Progress`를 전송하므로 `Brkt_FaxMakeCall()`에서 `BfvCallWaitForAlerting()`을 생략하고 `Brkt_WaitFaxCallConnect()`(`BfvCallWaitForComplete()`)로 직행합니다.
4. **동적 T.30 파라미터 및 호별 전송 프로토콜 설정 (`Config/UserSetParm.cfg`)**
   - `BT_CPARM.CFG`는 Windows `configtool.exe`로만 편집 가능한 5,104바이트 바이너리 파일이므로, Linux에서 텍스트로 수정 가능한 `Config/UserSetParm.cfg`를 추가했습니다.
   - 송신/수신 팩스 호마다 `ApplyUserSetT30Params()` → `Brkt_SetT30ParamEx()`를 통해 `BfvFaxT30Params()`의 7개 전체 항목과 `UseEcm`을 동적 적용합니다.
   - `FaxTransport` (`DEFAULT`, `RTP_PREFERRED`, `RTP_ONLY`) 설정으로 `per_call_fax_transport_protocol`을 발신(`BfvCallSetup`)·수신(`BfvCallWaitForAccept`) 모두 호 단위로 제어합니다. (`callctrl.cfg`가 `t38_first` 등 T.38 허용 상태여야 전환 가능)
5. **수신 대기 채널의 안전한 발신 전환 (Glare/충돌 방지)**
   - `dowork()` 진입 시 `Brkt_SetRingDetect(RING_STATIC_ON)`을 1회만 설정하고, `BfvCallWaitForSetup()` 타임아웃을 `500ms`로 단축해 수신 대기 중에도 0.5초 이내에 발신으로 전환합니다.
   - 발신 전환 직전 `Brkt_ClearRingDetect(RING_DETECT_ON_STATIC_OFF)`로 정적 링 감지를 해제하고, `BST_CALL_DETECTED` 또는 `DIAL_CALL_COLLISION` 발생 시 `[MAKECALL] FLAG`를 자동 복원해 발신 요청이 유실되지 않도록 처리합니다.
6. **C/C++ 보안 및 안전성 강화 (Hardening)**
   - `BrktFaxApi.cpp`, `tfax.cpp` 전체의 `sprintf`/`strcpy`/`strcat`을 경계 검사 기반 `snprintf`/`safe_strcpy`/`safe_strcat` 및 NULL 포인터 가드로 전면 교체했습니다.
   - `BrktIpFaxTh`의 `sprintf("BfvLineAttach: %s", ...)` 버퍼 누락 크래시 버그를 수정하고, `szErrMsg`/`szFaxHangup` 버퍼 크기를 `MAX_SIZE_256`으로 통일했습니다.
   - `volatile sig_atomic_t g_interrupted`, async-signal-safe `stop_handler()`, `pthread_cancel` 제거(mutex 데드락 방지), `printandlog()` 인덱스 범위 검증을 적용했습니다.
   - `Makefile`에 `-D_FORTIFY_SOURCE=2`, `-fstack-protector-strong`, `-Wformat -Wformat-security`, `-Wl,-z,relro,-z,now` 컴파일/링크 보안 옵션을 활성화했습니다.
7. **비동기 TCP JSON 발신 인터페이스 및 장애 복구 후처리 (`FaxSocketIf.h` / `FaxSocketIf.cpp`)**
   - `Config/TestData.cfg` `[SOCKET]` 설정(`ListenPort = 9100`, `RecoveryDir = ./Recovery`, `RetryMaxCount = 3`, `RetryIntervalSec = 180`)으로 비동기 TCP 서버를 구동합니다.
   - `\n` 구분 JSON(NDJSON)으로 `REQ`(`fax_id`, `caller_num`, `callee_num`, `tiff_file`, `start_page`)를 수신해 즉시 `ACK`를 회신하고 즉시 발신을 시도합니다.
   - **실패 시 지연 재시도 및 멀티페이지 이어보내기**: 발신 실패 시 `RetryIntervalSec`(기본 180초 = 3분) 간격으로 최대 `RetryMaxCount`(기본 3회)까지 자동 재시도하며(대기 중에도 신규 소켓 요청은 막히지 않고 즉시 실행), 멀티페이지 일부 성공(`SENDFAX_PARTIAL`) 시 성공한 다음 페이지(`start_page + sent_pages`)부터 자동으로 이어서 전송하고 누적 성공 페이지 수를 합산 보고합니다.
   - **장애/종료 복구**: 접수된 건은 `Recovery/inflight_jobs.jsonl`에 기록(`fsync`)되며, 프로그램 비정상 종료 후 재기동 시 미완료 건을 `FAIL (INTERRUPTED_BY_RESTART, recovered:1)`로 `Recovery/pending_results.jsonl`에 자동 전환합니다. 클라이언트 재접속 시(또는 `{"type":"SYNC"}` 요청 시) 미전송/복구 결과를 모두 자동 재전송하여 후처리 업데이트를 보장합니다.

---

## 3. 삼성 SCM Express ↔ SR140 필수 `callctrl.cfg` 설정

- `[module.41/ethernet.1]`
  - `ip_interface=ens160` *(IP 주소가 아니라 Linux NIC 장치명 지정 필수)*
- `[host_module.1/rtp]`
  - `rtp_codec=pcmu` *(단일 코덱만 지정: `pcma` 중복 지정 시 SDP에 `m=audio`가 2개 생성되어 삼성 SCM이 거절함)*
- `[host_module.1/t38parameters]`
  - `fax_transport_protocol=t38_first` *(또는 `t38_never`)*
  - `t38_max_bit_rate=14400`
  - `t38_fax_version=0`
  - `media_renegotiate_delay_outbound=500` *(발신 시 SR140이 T.38 Re-INVITE를 주도하도록 필수 설정)*

---

## 4. Rocky Linux에서 빌드하기

```bash
cd /root/BrktSipFax_Linux

# 32비트 빌드 (기본, Bostsrv 32비트와 일치)
make clean && make
```

---

## 5. 실행 전 확인 및 구동 방법

1. **`Bostsrv` 데몬 구동 확인**:
   ```bash
   # 드라이버 및 Bostsrv가 실행 중인지 확인
   pgrep -fl Bostsrv

   # 미실행 시 구동
   /usr/sys/brooktrout/boston/bfv.api/linux/bin/11.2/Bostsrv \
     -c /usr/sys/brooktrout/boston/config/btcall.cfg \
     -f /usr/sys/brooktrout/boston/fw -D
   ```
2. **설정 파일 확인**:
   - `Config/TestData.cfg`: `[INFO]` (`OutPrefix`: 목적지 `@` 앞 번호가 7자리 초과 시 외부 발신 Prefix 자동 부착), `[GATEWAYS]`, `[MAKECALL]`, `[SOCKET]` (`RetryMaxCount`, `RetryIntervalSec`)
   - `Config/UserSetParm.cfg`: `[T30_PARAMS]` (`Enable = 1`일 때 송수신 채널에 동적 적용)
3. **프로그램 실행**:
   ```bash
   # 로컬 IP를 실행 아규먼트로 지정 (권장)
   ./tfax 192.168.0.81
   # 또는 옵션 형식
   ./tfax -i 192.168.0.81

   # 아규먼트 생략 시 Config/TestData.cfg의 MyFaxNum(@IP) 또는 기본값(192.168.0.81) 사용
   ./tfax
   ```
   - 수신된 팩스 파일은 `./RcvTif/`에 저장됩니다.
   - 로그는 `./Log/YYYYMMDD/` 아래에 채널별(`BrktCh001.log`, `MediaGW.log`)로 기록됩니다.
