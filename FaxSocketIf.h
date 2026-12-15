#ifndef _FAX_SOCKET_IF_H_
#define _FAX_SOCKET_IF_H_

#include <time.h>

#define FAX_SOCK_MAX_QUEUE          1024
#define FAX_SOCK_DEFAULT_RETRIES    3
#define FAX_SOCK_DEFAULT_RETRY_SEC  180   // 기본 재시도 간격: 3분 (180초)

struct OutFaxJob {
	char   szFaxId[64];
	char   szCallerNum[128];
	char   szCalleeNum[128];
	char   szTiffFile[256];
	int    nStartPage;
	int    nSentPagesTotal;   // 멀티페이지 부분성공 재전송 시 누적 성공 페이지 수
	int    nRetryCount;
	time_t tQueuedAt;
	time_t tNextTryAt;        // 0이면 즉시 실행, >0이면 해당 시각 이후 재실행
};

struct OutFaxResult {
	char   szFaxId[64];
	int    nChannel;          // 1-based channel number (0 if recovery)
	int    nResult;           // 0: SUCCESS, 1: PARTIAL, -1: FAIL
	int    nAttempt;          // 현재/최종 시도 회차 (1-based: 1 = 최초 시도, 2 = 1차 재시도...)
	int    nMaxAttempts;      // 최대 허용 시도 횟수 (1 + RetryMaxCount)
	int    nRecovered;        // 0: normal, 1: recovered/replayed after restart or disconnect
	int    nTotalPages;
	int    nSentPages;
	char   szTiffFile[256];   // 송신 TIFF 파일명/경로
	char   szRemoteId[128];
	char   szMediaType[64];
	char   szSpeed[64];
	int    nEcm;
	char   szFormat[32];
	int    nIsdnCause;
	int    nSipCause;
	char   szT30Hangup[256];
	int    nErrCode;
	char   szErrMsg[256];
	int    nDurationSec;
};

struct InFaxResult {
	char   szFaxId[64];       // 수신 세션 ID (YYYYMMDDHHMMSS_CHxx)
	int    nChannel;          // 1-based channel number
	int    nResult;           // 0: SUCCESS, 1: PARTIAL, -1: FAIL
	int    nRecovered;        // 0: 실시간 수신, 1: 미접속 중 수신 후 재접속 시 복구 통보
	char   szCallerNum[128];  // 발신자 번호 (ANI)
	char   szCalleeNum[128];  // 착신 번호 (DNIS)
	char   szTiffFile[256];   // 저장된 수신 TIFF 경로
	int    nRcvdPages;        // 수신 완료 페이지 수
	char   szRemoteId[128];   // 상대방 CSI
	char   szMediaType[64];
	char   szSpeed[64];
	int    nEcm;
	char   szFormat[32];
	int    nIsdnCause;
	int    nSipCause;
	char   szT30Hangup[256];
	int    nErrCode;
	char   szErrMsg[256];
	int    nDurationSec;
};

// 소켓 인터페이스 초기화 + 기동 시 미완료/미전송 오류 기록 복구 + 수신 스레드 시작
int  FaxSock_Init(int nListenPort, const char* pszRecoveryDir,
	int nRetryMaxCount = FAX_SOCK_DEFAULT_RETRIES,
	int nRetryIntervalSec = FAX_SOCK_DEFAULT_RETRY_SEC);

// 소켓 인터페이스 정상 종료 (스레드 join + 리소스 정리)
void FaxSock_Shutdown(void);

// 채널 스레드가 실행 가능한(tNextTryAt <= now) 작업 1건을 꺼냄 (성공: 1, 없음: 0)
int  FaxSock_PopJob(struct OutFaxJob* pOutJob);

// Glare(DIAL_CALL_COLLISION) 등 일시 충돌 시 즉시 재시도 큐에 재삽입 (성공: 1, 초과/실패: 0)
int  FaxSock_RequeueJob(const struct OutFaxJob* pJob);

// 발신 실패 시 일정 간격(nDelaySec < 0이면 TestData.cfg 설정값, 기본 180초) 후 재시도 예약 (성공: 1, 횟수 초과: 0)
int  FaxSock_ScheduleRetry(const struct OutFaxJob* pJob, int nDelaySec, const char* pszReason);

// 발신 완료 시 inflight 기록 제거 후 클라이언트로 JSON 결과 전송 (미접속/전송실패 시 pending 파일에 저장)
void FaxSock_CompleteJob(const struct OutFaxJob* pJob, const struct OutFaxResult* pResult);

// 수신 완료 시 클라이언트로 JSON 수신 결과(INBOUND) 전송 (미접속/전송실패 시 pending 파일에 저장)
void FaxSock_NotifyInbound(const struct InFaxResult* pResult);

// 최대 허용 시도 횟수(1 + RetryMaxCount) 반환
int  FaxSock_GetMaxAttempts(void);

#endif /* _FAX_SOCKET_IF_H_ */
