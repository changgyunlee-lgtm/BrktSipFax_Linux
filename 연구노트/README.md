# Brooktrout SR140 Linux IP-Fax 연구노트

Rocky Linux 9.x 환경에서 Dialogic Brooktrout SR140 기반 SIP/T.38 IP-Fax 서버를 구축·포팅·고도화하며 정리한 날짜별 연구 및 개발 기록입니다.

---

## 시스템 기본 환경
- **IP-Fax 서버**: Rocky Linux 9.x (VMware), `192.168.0.81`, NIC `ens160`
- **교환기 (PBX)**: 삼성 SCM Express (`192.168.0.33`, Media/MGI `192.168.0.6`)
- **VoIP 게이트웨이**: 삼성 IPX-G500 (`192.168.0.4`)
- **SR140 데몬**: `/usr/sys/brooktrout/boston/bfv.api/linux/bin/11.2/Bostsrv` (32-bit ELF)
- **BFV 라이브러리**: `/usr/sys/brooktrout/boston/bfv.api/linux/lib/11.2/bostlib_mt.so` (32-bit)
- **Git 저장소**: https://github.com/changgyunlee-lgtm/BrktSipFax_Linux.git (`main`)

---

## 날짜별 연구노트 목차

| 날짜 | 파일 | 핵심 내용 | 주요 커밋 |
| :--- | :--- | :--- | :--- |
| **2026-12-07** | [2026-12-07_SR140_환경구축_및_포팅기초.md](./2026-12-07_SR140_환경구축_및_포팅기초.md) | SR140 Linux 환경 설정, 삼성 SCM/IPX-G500 연동(SIP/T.38/SNMP/TLS/SRTP), Windows→Linux 포팅, Multi-GW UDP OPTIONS, 송수신 검증 | `22f4dc2` |
| **2026-12-08** | [2026-12-08_Git구축_T30제어_수발신전환_보안강화.md](./2026-12-08_Git구축_T30제어_수발신전환_보안강화.md) | GitHub 구축, `UserSetParm.cfg` 동적 T.30/전송모드 제어, 수신→발신 전환 및 Glare 복구, T.38 vs IAF, C/C++ 보안 강화(Hardening) | `22f4dc2` ~ `b3ec270` |
| **2026-12-09** | [2026-12-09_버퍼길이리팩토링_포인터유효성강화.md](./2026-12-09_버퍼길이리팩토링_포인터유효성강화.md) | `BfvFaxBeginSendTiff` vs `BfvFaxSendPageTiff` 정리, 전 API 명시적 버퍼 길이 인자 리팩토링, 전 포인터 NULL 유효성 검사 | `4a70f17` ~ `47c847f` |
| **2026-12-10** | [2026-12-10_비동기TCP_JSON인터페이스_및_윈도우클라이언트.md](./2026-12-10_비동기TCP_JSON인터페이스_및_윈도우클라이언트.md) | 비동기 TCP JSON 발신 인터페이스(`FaxSocketIf`), 장애/재기동 복구 저널(`Recovery/`), Windows GUI 클라이언트(`WinClient/`) | `fd43e03`, `45fbd3f` |
| **2026-12-14** | [2026-12-14_연결검증보강_및_systemd자동실행.md](./2026-12-14_연결검증보강_및_systemd자동실행.md) | 실전 연동 디버깅(`BST_CONNECTED` 검증 & Glare `RING_STATIC_ON` 재설정), `Brkt_GetCallInfo` 보강, `/etc/startbost` + `Bostsrv` `systemd` 자동 실행 구축 | `8c30f8c`, `428e53f` |
| **2026-12-15** | [2026-12-15_대시보드UI_로컬IP검증_재시도_이어보내기.md](./2026-12-15_대시보드UI_로컬IP검증_재시도_이어보내기.md) | 다크 대시보드 Windows GUI 리디자인, 로컬 IP 인자/NIC 검증, 3분 지연 재시도, 외부 발신 Prefix, 실패사유·시도횟수 표시, 멀티페이지 이어보내기, 수신 실시간 통보 및 송수신 이미지 파일명 표시 | `a698e72` ~ `0e74cad` |
