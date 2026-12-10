#ifndef _FAX_SOCKET_IF_H_
#define _FAX_SOCKET_IF_H_

#include <time.h>

#define FAX_SOCK_MAX_QUEUE      1024
#define FAX_SOCK_MAX_RETRIES    3

struct OutFaxJob {
	char   szFaxId[64];
	char   szCallerNum[128];
	char   szCalleeNum[128];
	char   szTiffFile[256];
	int    nStartPage;
	int    nRetryCount;
	time_t tQueuedAt;
};

struct OutFaxResult {
	char   szFaxId[64];
	int    nChannel;          // 1-based channel number (0 if recovery)
	int    nResult;           // 0: SUCCESS, 1: PARTIAL, -1: FAIL
	int    nRecovered;        // 0: normal, 1: recovered/replayed after restart or disconnect
	int    nTotalPages;
	int    nSentPages;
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

// 소켓 인터페이스 초기화 + 기동 시 미완료/미전송 오류 기록 복구 + 수신 스레드 시작
int  FaxSock_Init(int nListenPort, const char* pszRecoveryDir);

// 소켓 인터페이스 정상 종료 (스레드 join + 리소스 정리)
void FaxSock_Shutdown(void);

// 채널 스레드가 발신 큐에서 작업 1건을 꺼냄 (성공: 1, 큐 비어있음: 0)
int  FaxSock_PopJob(struct OutFaxJob* pOutJob);

// Glare(DIAL_CALL_COLLISION) 등 일시 충돌 시 재시도 큐에 재삽입 (성공: 1, 재시도 초과/실패: 0)
int  FaxSock_RequeueJob(const struct OutFaxJob* pJob);

// 발신 완료 시 inflight 기록 제거 후 클라이언트로 JSON 결과 전송 (미접속/전송실패 시 pending 파일에 저장)
void FaxSock_CompleteJob(const struct OutFaxJob* pJob, const struct OutFaxResult* pResult);

#endif /* _FAX_SOCKET_IF_H_ */
