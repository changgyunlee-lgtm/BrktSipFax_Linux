#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ctype.h>
#include <unistd.h>
#include <errno.h>
#include <signal.h>
#include <pthread.h>
#include <sys/types.h>
#include <sys/stat.h>
#include <sys/socket.h>
#include <sys/select.h>
#include <netinet/in.h>
#include <arpa/inet.h>

#include "linux_compat.h"
#include "global_param.h"
#include "FaxSocketIf.h"

extern volatile sig_atomic_t g_interrupted;
extern void printandlog(int index, const char * pszFuncName, int log_type, const char *msg_str);
extern void CreateDir(char* Path);

static pthread_mutex_t g_csJobQueue   = PTHREAD_MUTEX_INITIALIZER;
static pthread_mutex_t g_csRecovery   = PTHREAD_MUTEX_INITIALIZER;
static pthread_mutex_t g_csClientSock = PTHREAD_MUTEX_INITIALIZER;

static struct OutFaxJob g_stJobQueue[FAX_SOCK_MAX_QUEUE];
static int g_nQueueCount = 0;

static int g_nListenPort       = 9100;
static int g_nRetryMaxCount    = FAX_SOCK_DEFAULT_RETRIES;
static int g_nRetryIntervalSec = FAX_SOCK_DEFAULT_RETRY_SEC;
static int g_nListenFd         = -1;
static int g_nActiveClient = -1;
static int g_bServerRunning = 0;
static pthread_t g_hSockServerTh;

static char g_szRecoveryDir[256]     = "./Recovery";
static char g_szInflightFile[512]    = "./Recovery/inflight_jobs.jsonl";
static char g_szPendingResFile[512]  = "./Recovery/pending_results.jsonl";

// JSON 문자열 이스케이프 (" \ 제어문자 처리)
static void JsonEscape(const char* pszSrc, char* pszDst, size_t nDstSize)
{
	if (!pszDst || nDstSize == 0) {
		return;
	}
	if (!pszSrc) {
		pszDst[0] = '\0';
		return;
	}

	size_t j = 0;
	for (size_t i = 0; pszSrc[i] != '\0' && j + 2 < nDstSize; i++) {
		unsigned char c = (unsigned char)pszSrc[i];
		if (c == '"' || c == '\\') {
			if (j + 2 >= nDstSize) break;
			pszDst[j++] = '\\';
			pszDst[j++] = (char)c;
		} else if (c == '\n') {
			if (j + 2 >= nDstSize) break;
			pszDst[j++] = '\\';
			pszDst[j++] = 'n';
		} else if (c == '\r') {
			if (j + 2 >= nDstSize) break;
			pszDst[j++] = '\\';
			pszDst[j++] = 'r';
		} else if (c == '\t') {
			if (j + 2 >= nDstSize) break;
			pszDst[j++] = '\\';
			pszDst[j++] = 't';
		} else if (c < 0x20) {
			pszDst[j++] = ' ';
		} else {
			pszDst[j++] = (char)c;
		}
	}
	pszDst[j] = '\0';
}

// 경량 JSON 문자열 값 추출 ("key":"value")
static int JsonGetString(const char* pszJson, const char* pszKey, char* pszOut, size_t nOutSize)
{
	if (!pszJson || !pszKey || !pszOut || nOutSize == 0) {
		return 0;
	}
	pszOut[0] = '\0';

	char szPattern[128];
	snprintf(szPattern, sizeof(szPattern), "\"%s\"", pszKey);
	const char* p = strstr(pszJson, szPattern);
	if (!p) {
		return 0;
	}
	p += strlen(szPattern);
	while (*p && isspace((unsigned char)*p)) p++;
	if (*p != ':') {
		return 0;
	}
	p++;
	while (*p && isspace((unsigned char)*p)) p++;
	if (*p != '"') {
		return 0;
	}
	p++;

	size_t j = 0;
	while (*p && *p != '"' && j + 1 < nOutSize) {
		if (*p == '\\' && *(p + 1) != '\0') {
			p++;
			if (*p == 'n')      pszOut[j++] = '\n';
			else if (*p == 'r') pszOut[j++] = '\r';
			else if (*p == 't') pszOut[j++] = '\t';
			else                pszOut[j++] = *p;
			p++;
		} else {
			pszOut[j++] = *p++;
		}
	}
	pszOut[j] = '\0';
	return 1;
}

// 경량 JSON 정수 값 추출 ("key":123)
static int JsonGetInt(const char* pszJson, const char* pszKey, int nDefault)
{
	if (!pszJson || !pszKey) {
		return nDefault;
	}

	char szPattern[128];
	snprintf(szPattern, sizeof(szPattern), "\"%s\"", pszKey);
	const char* p = strstr(pszJson, szPattern);
	if (!p) {
		return nDefault;
	}
	p += strlen(szPattern);
	while (*p && isspace((unsigned char)*p)) p++;
	if (*p != ':') {
		return nDefault;
	}
	p++;
	while (*p && isspace((unsigned char)*p)) p++;
	if (*p == '"') p++;

	char* endptr = NULL;
	errno = 0;
	long val = strtol(p, &endptr, 10);
	if (endptr == p || errno == ERANGE) {
		return nDefault;
	}
	return (int)val;
}

// 결과 구조체를 NDJSON 라인으로 직렬화
static void BuildResultJson(const struct OutFaxResult* pRes, char* pszOut, size_t nOutSize)
{
	if (!pRes || !pszOut || nOutSize == 0) {
		return;
	}

	char szEscFaxId[128];
	char szEscTiff[512];
	char szEscRemote[256];
	char szEscMedia[128];
	char szEscSpeed[128];
	char szEscFmt[64];
	char szEscHangup[512];
	char szEscErr[512];

	JsonEscape(pRes->szFaxId,     szEscFaxId,  sizeof(szEscFaxId));
	JsonEscape(pRes->szTiffFile,  szEscTiff,   sizeof(szEscTiff));
	JsonEscape(pRes->szRemoteId,  szEscRemote, sizeof(szEscRemote));
	JsonEscape(pRes->szMediaType, szEscMedia,  sizeof(szEscMedia));
	JsonEscape(pRes->szSpeed,     szEscSpeed,  sizeof(szEscSpeed));
	JsonEscape(pRes->szFormat,    szEscFmt,    sizeof(szEscFmt));
	JsonEscape(pRes->szT30Hangup, szEscHangup, sizeof(szEscHangup));
	JsonEscape(pRes->szErrMsg,    szEscErr,    sizeof(szEscErr));

	const char* pszResStr = "FAIL";
	if (pRes->nResult == SENDFAX_COMPLITE)     pszResStr = "SUCCESS";
	else if (pRes->nResult == SENDFAX_PARTIAL) pszResStr = "PARTIAL";

	snprintf(pszOut, nOutSize,
		"{\"type\":\"RES\",\"fax_id\":\"%s\",\"channel\":%d,\"result\":\"%s\","
		"\"attempt\":%d,\"max_attempts\":%d,"
		"\"recovered\":%d,\"tiff_file\":\"%s\",\"total_pages\":%d,\"sent_pages\":%d,"
		"\"remote_id\":\"%s\",\"media_type\":\"%s\",\"speed\":\"%s\","
		"\"ecm\":%d,\"format\":\"%s\",\"isdn_cause\":%d,\"sip_cause\":%d,"
		"\"t30_hangup\":\"%s\",\"err_code\":%d,\"err_msg\":\"%s\",\"duration_sec\":%d}\n",
		szEscFaxId, pRes->nChannel, pszResStr,
		pRes->nAttempt, pRes->nMaxAttempts,
		pRes->nRecovered, szEscTiff, pRes->nTotalPages, pRes->nSentPages,
		szEscRemote, szEscMedia, szEscSpeed,
		pRes->nEcm, szEscFmt, pRes->nIsdnCause, pRes->nSipCause,
		szEscHangup, pRes->nErrCode, szEscErr, pRes->nDurationSec);
}

// 소켓으로 전체 버퍼 안전 전송 (MSG_NOSIGNAL)
static int SendAll(int nFd, const char* pBuf, size_t nLen)
{
	if (nFd < 0 || !pBuf || nLen == 0) {
		return -1;
	}
	size_t nSent = 0;
	while (nSent < nLen) {
		ssize_t n = send(nFd, pBuf + nSent, nLen - nSent, MSG_NOSIGNAL);
		if (n < 0) {
			if (errno == EINTR) continue;
			return -1;
		}
		if (n == 0) {
			return -1;
		}
		nSent += (size_t)n;
	}
	return 0;
}

// 진행 중(inflight) 작업 저널에 1건 추가
static void Recovery_AddInflight(const struct OutFaxJob* pJob)
{
	if (!pJob) return;

	char szEscId[128], szEscCaller[256], szEscCallee[256], szEscTif[512];
	JsonEscape(pJob->szFaxId,     szEscId,     sizeof(szEscId));
	JsonEscape(pJob->szCallerNum, szEscCaller, sizeof(szEscCaller));
	JsonEscape(pJob->szCalleeNum, szEscCallee, sizeof(szEscCallee));
	JsonEscape(pJob->szTiffFile,  szEscTif,    sizeof(szEscTif));

	pthread_mutex_lock(&g_csRecovery);
	FILE* fp = fopen(g_szInflightFile, "a");
	if (fp) {
		fprintf(fp, "{\"fax_id\":\"%s\",\"caller_num\":\"%s\",\"callee_num\":\"%s\",\"tiff_file\":\"%s\",\"start_page\":%d,\"ts\":%ld}\n",
			szEscId, szEscCaller, szEscCallee, szEscTif, pJob->nStartPage, (long)pJob->tQueuedAt);
		fflush(fp);
		fsync(fileno(fp));
		fclose(fp);
	}
	pthread_mutex_unlock(&g_csRecovery);
}

// 진행 중(inflight) 저널에서 완료된 fax_id 제거 (atomic rename)
static void Recovery_RemoveInflight(const char* pszFaxId)
{
	if (!pszFaxId || pszFaxId[0] == '\0') return;

	pthread_mutex_lock(&g_csRecovery);
	FILE* fp = fopen(g_szInflightFile, "r");
	if (!fp) {
		pthread_mutex_unlock(&g_csRecovery);
		return;
	}

	char szTmpPath[560];
	snprintf(szTmpPath, sizeof(szTmpPath), "%s.tmp.%ld", g_szInflightFile, (long)getpid());
	FILE* tmp = fopen(szTmpPath, "w");
	if (!tmp) {
		fclose(fp);
		pthread_mutex_unlock(&g_csRecovery);
		return;
	}

	char szLine[2048];
	char szLineId[64];
	while (fgets(szLine, sizeof(szLine), fp) != NULL) {
		if (JsonGetString(szLine, "fax_id", szLineId, sizeof(szLineId)) &&
			strcmp(szLineId, pszFaxId) == 0) {
			continue; // 완료된 건 제외
		}
		fputs(szLine, tmp);
	}

	fclose(fp);
	if (ferror(tmp) || fflush(tmp) != 0 || fsync(fileno(tmp)) != 0 || fclose(tmp) != 0) {
		unlink(szTmpPath);
	} else {
		if (rename(szTmpPath, g_szInflightFile) != 0) {
			unlink(szTmpPath);
		}
	}
	pthread_mutex_unlock(&g_csRecovery);
}

// 미전송/오류 복구 결과를 pending_results.jsonl에 영속 기록
static void Recovery_AppendPendingResult(const char* pszResultJsonLine)
{
	if (!pszResultJsonLine || pszResultJsonLine[0] == '\0') return;

	pthread_mutex_lock(&g_csRecovery);
	FILE* fp = fopen(g_szPendingResFile, "a");
	if (fp) {
		fputs(pszResultJsonLine, fp);
		fflush(fp);
		fsync(fileno(fp));
		fclose(fp);
	}
	pthread_mutex_unlock(&g_csRecovery);
}

// 프로그램 기동 시 이전 실행에서 비정상 종료/중단된 inflight 작업을 읽어
// FAIL(INTERRUPTED_BY_RESTART) 후처리 결과로 pending_results.jsonl에 전환 기록한다.
static void Recovery_ProcessOnStartup(void)
{
	const char* pszFuncName = "Recovery_ProcessOnStartup";
	char str[MAX_STRING_SIZE];
	int nRecoveredCount = 0;

	pthread_mutex_lock(&g_csRecovery);
	FILE* fp = fopen(g_szInflightFile, "r");
	if (fp) {
		FILE* pendFp = fopen(g_szPendingResFile, "a");
		char szLine[2048];
		while (fgets(szLine, sizeof(szLine), fp) != NULL) {
			struct OutFaxResult stRes;
			memset(&stRes, 0, sizeof(stRes));
			if (!JsonGetString(szLine, "fax_id", stRes.szFaxId, sizeof(stRes.szFaxId))) {
				continue;
			}
			stRes.nChannel   = 0;
			stRes.nResult    = SENDFAX_ERROR;
			stRes.nRecovered = 1;
			stRes.nErrCode   = -99;
			JsonGetString(szLine, "tiff_file", stRes.szTiffFile, sizeof(stRes.szTiffFile));
			safe_strcpy(stRes.szErrMsg, sizeof(stRes.szErrMsg), "INTERRUPTED_BY_RESTART");

			char szResJson[3072];
			BuildResultJson(&stRes, szResJson, sizeof(szResJson));
			if (pendFp) {
				fputs(szResJson, pendFp);
			}
			nRecoveredCount++;
		}
		if (pendFp) {
			fflush(pendFp);
			fsync(fileno(pendFp));
			fclose(pendFp);
		}
		fclose(fp);

		// inflight 파일 비우기
		FILE* clearFp = fopen(g_szInflightFile, "w");
		if (clearFp) {
			fflush(clearFp);
			fsync(fileno(clearFp));
			fclose(clearFp);
		}
	}

	// 대기 중인 미전송 결과 건수 확인
	int nPendingCount = 0;
	FILE* checkFp = fopen(g_szPendingResFile, "r");
	if (checkFp) {
		char szLine[2048];
		while (fgets(szLine, sizeof(szLine), checkFp) != NULL) {
			if (szLine[0] == '{') nPendingCount++;
		}
		fclose(checkFp);
	}
	pthread_mutex_unlock(&g_csRecovery);

	snprintf(str, sizeof(str), "Startup recovery done: inflight->pending=(%d), total pending_results=(%d)",
		nRecoveredCount, nPendingCount);
	printandlog(ALL_DEVICES, pszFuncName, USER_INFO, str);
}

// 클라이언트 접속 시 pending_results.jsonl에 쌓여 있던 미전송/오류 복구 결과를 모두 재전송
static void Recovery_FlushPendingToClient(int nClientFd)
{
	const char* pszFuncName = "Recovery_FlushPendingToClient";
	char str[MAX_STRING_SIZE];
	if (nClientFd < 0) return;

	pthread_mutex_lock(&g_csRecovery);
	FILE* fp = fopen(g_szPendingResFile, "r");
	if (!fp) {
		pthread_mutex_unlock(&g_csRecovery);
		return;
	}

	char szTmpPath[560];
	snprintf(szTmpPath, sizeof(szTmpPath), "%s.tmp.%ld", g_szPendingResFile, (long)getpid());
	FILE* tmp = fopen(szTmpPath, "w");
	if (!tmp) {
		fclose(fp);
		pthread_mutex_unlock(&g_csRecovery);
		return;
	}

	char szLine[2048];
	int nSentCnt = 0;
	int nRemainCnt = 0;
	int bSendFailed = 0;

	while (fgets(szLine, sizeof(szLine), fp) != NULL) {
		if (szLine[0] != '{') continue;

		if (!bSendFailed) {
			// recovered:0 이었더라도 재전송 시에는 그대로 전송
			pthread_mutex_lock(&g_csClientSock);
			int rc = SendAll(nClientFd, szLine, strlen(szLine));
			pthread_mutex_unlock(&g_csClientSock);
			if (rc == 0) {
				nSentCnt++;
				continue;
			}
			bSendFailed = 1;
		}
		// 전송 실패한 건부터는 파일에 보존
		fputs(szLine, tmp);
		nRemainCnt++;
	}

	fclose(fp);
	if (ferror(tmp) || fflush(tmp) != 0 || fsync(fileno(tmp)) != 0 || fclose(tmp) != 0) {
		unlink(szTmpPath);
	} else {
		if (rename(szTmpPath, g_szPendingResFile) != 0) {
			unlink(szTmpPath);
		}
	}
	pthread_mutex_unlock(&g_csRecovery);

	if (nSentCnt > 0 || nRemainCnt > 0) {
		snprintf(str, sizeof(str), "Flushed pending results to client: sent=(%d), remaining=(%d)",
			nSentCnt, nRemainCnt);
		printandlog(ALL_DEVICES, pszFuncName, USER_INFO, str);
	}
}

// 즉시 ACK 전송
static void SendAck(int nClientFd, const char* pszFaxId, const char* pszStatus, int nErrCode, const char* pszErrMsg)
{
	char szEscId[128], szEscMsg[256], szJson[1024];
	JsonEscape(pszFaxId  ? pszFaxId  : "", szEscId,  sizeof(szEscId));
	JsonEscape(pszErrMsg ? pszErrMsg : "", szEscMsg, sizeof(szEscMsg));

	snprintf(szJson, sizeof(szJson),
		"{\"type\":\"ACK\",\"fax_id\":\"%s\",\"status\":\"%s\",\"err_code\":%d,\"err_msg\":\"%s\"}\n",
		szEscId, pszStatus ? pszStatus : "REJECTED", nErrCode, szEscMsg);

	pthread_mutex_lock(&g_csClientSock);
	SendAll(nClientFd, szJson, strlen(szJson));
	pthread_mutex_unlock(&g_csClientSock);
}

// 수신된 JSON 1라인 처리
static void HandleClientLine(int nClientFd, const char* pszLine)
{
	const char* pszFuncName = "HandleClientLine";
	char str[MAX_STRING_SIZE];
	char szType[32];

	if (!pszLine || pszLine[0] == '\0') return;
	if (!JsonGetString(pszLine, "type", szType, sizeof(szType))) {
		SendAck(nClientFd, "", "REJECTED", -1, "Missing type field");
		return;
	}

	if (strcasecmp(szType, "PING") == 0) {
		const char* pszPong = "{\"type\":\"PONG\"}\n";
		pthread_mutex_lock(&g_csClientSock);
		SendAll(nClientFd, pszPong, strlen(pszPong));
		pthread_mutex_unlock(&g_csClientSock);
		return;
	}

	if (strcasecmp(szType, "SYNC") == 0) {
		Recovery_FlushPendingToClient(nClientFd);
		return;
	}

	if (strcasecmp(szType, "REQ") != 0) {
		SendAck(nClientFd, "", "REJECTED", -2, "Unsupported type");
		return;
	}

	struct OutFaxJob stJob;
	memset(&stJob, 0, sizeof(stJob));
	JsonGetString(pszLine, "fax_id",     stJob.szFaxId,     sizeof(stJob.szFaxId));
	JsonGetString(pszLine, "caller_num", stJob.szCallerNum, sizeof(stJob.szCallerNum));
	JsonGetString(pszLine, "callee_num", stJob.szCalleeNum, sizeof(stJob.szCalleeNum));
	JsonGetString(pszLine, "tiff_file",  stJob.szTiffFile,  sizeof(stJob.szTiffFile));
	stJob.nStartPage      = JsonGetInt(pszLine, "start_page", 1);
	stJob.nSentPagesTotal = 0;
	stJob.nRetryCount     = 0;
	stJob.tQueuedAt       = time(NULL);
	stJob.tNextTryAt      = 0; // 신규 소켓 요청은 즉시 실행

	// 필수 입력값 및 파일 경로 검증
	if (stJob.szFaxId[0] == '\0' || stJob.szCallerNum[0] == '\0' ||
		stJob.szCalleeNum[0] == '\0' || stJob.szTiffFile[0] == '\0') {
		SendAck(nClientFd, stJob.szFaxId, "REJECTED", -3, "Missing required fields (fax_id/caller_num/callee_num/tiff_file)");
		return;
	}
	if (stJob.nStartPage < 1) {
		SendAck(nClientFd, stJob.szFaxId, "REJECTED", -4, "Invalid start_page (must be >= 1)");
		return;
	}
	if (strstr(stJob.szTiffFile, "..") != NULL) {
		SendAck(nClientFd, stJob.szFaxId, "REJECTED", -5, "Invalid tiff_file path");
		return;
	}
	if (access(stJob.szTiffFile, R_OK) != 0) {
		SendAck(nClientFd, stJob.szFaxId, "REJECTED", -6, "tiff_file not found or unreadable");
		return;
	}

	// 큐에 삽입 (tNextTryAt=0 -> 즉시 실행 대상)
	pthread_mutex_lock(&g_csJobQueue);
	if (g_nQueueCount >= FAX_SOCK_MAX_QUEUE) {
		pthread_mutex_unlock(&g_csJobQueue);
		SendAck(nClientFd, stJob.szFaxId, "REJECTED", -7, "Outbound job queue is full");
		return;
	}
	g_stJobQueue[g_nQueueCount++] = stJob;
	pthread_mutex_unlock(&g_csJobQueue);

	// 비정상 종료 복구를 위해 inflight 저널에 기록
	Recovery_AddInflight(&stJob);

	snprintf(str, sizeof(str), "Queued REQ { fax_id=(%s), caller=(%s), callee=(%s), tiff=(%s), start_page=(%d) }",
		stJob.szFaxId, stJob.szCallerNum, stJob.szCalleeNum, stJob.szTiffFile, stJob.nStartPage);
	printandlog(ALL_DEVICES, pszFuncName, USER_INFO, str);

	SendAck(nClientFd, stJob.szFaxId, "QUEUED", 0, "OK");
}

// 비동기 TCP 서버 스레드
static void* FaxSockServerTh(void* pParam)
{
	(void)pParam;
	const char* pszFuncName = "FaxSockServerTh";
	char str[MAX_STRING_SIZE];

	g_nListenFd = socket(AF_INET, SOCK_STREAM, 0);
	if (g_nListenFd < 0) {
		snprintf(str, sizeof(str), "socket() failed: errno=(%d)", errno);
		printandlog(ALL_DEVICES, pszFuncName, BRKT_SIP_APIERR, str);
		return NULL;
	}

	int nOpt = 1;
	setsockopt(g_nListenFd, SOL_SOCKET, SO_REUSEADDR, &nOpt, sizeof(nOpt));

	struct sockaddr_in addr;
	memset(&addr, 0, sizeof(addr));
	addr.sin_family      = AF_INET;
	addr.sin_addr.s_addr = htonl(INADDR_ANY);
	addr.sin_port        = htons((uint16_t)g_nListenPort);

	if (bind(g_nListenFd, (struct sockaddr*)&addr, sizeof(addr)) < 0) {
		snprintf(str, sizeof(str), "bind(port=%d) failed: errno=(%d)", g_nListenPort, errno);
		printandlog(ALL_DEVICES, pszFuncName, BRKT_SIP_APIERR, str);
		close(g_nListenFd);
		g_nListenFd = -1;
		return NULL;
	}

	if (listen(g_nListenFd, 16) < 0) {
		snprintf(str, sizeof(str), "listen() failed: errno=(%d)", errno);
		printandlog(ALL_DEVICES, pszFuncName, BRKT_SIP_APIERR, str);
		close(g_nListenFd);
		g_nListenFd = -1;
		return NULL;
	}

	snprintf(str, sizeof(str), "Fax Socket Server listening on TCP port %d", g_nListenPort);
	printandlog(ALL_DEVICES, pszFuncName, USER_INFO, str);

	while (g_interrupted != YES && g_bServerRunning) {
		fd_set rfds;
		FD_ZERO(&rfds);
		FD_SET(g_nListenFd, &rfds);
		struct timeval tv;
		tv.tv_sec  = 1;
		tv.tv_usec = 0;

		int sel = select(g_nListenFd + 1, &rfds, NULL, NULL, &tv);
		if (sel <= 0) {
			continue;
		}

		struct sockaddr_in cliAddr;
		socklen_t cliLen = sizeof(cliAddr);
		int nCliFd = accept(g_nListenFd, (struct sockaddr*)&cliAddr, &cliLen);
		if (nCliFd < 0) {
			continue;
		}

		int nKeep = 1;
		setsockopt(nCliFd, SOL_SOCKET, SO_KEEPALIVE, &nKeep, sizeof(nKeep));

		char szCliIp[64];
		inet_ntop(AF_INET, &cliAddr.sin_addr, szCliIp, sizeof(szCliIp));
		snprintf(str, sizeof(str), "Client connected: %s:%d (fd=%d)", szCliIp, ntohs(cliAddr.sin_port), nCliFd);
		printandlog(ALL_DEVICES, pszFuncName, USER_INFO, str);

		pthread_mutex_lock(&g_csClientSock);
		if (g_nActiveClient >= 0) {
			close(g_nActiveClient);
		}
		g_nActiveClient = nCliFd;
		pthread_mutex_unlock(&g_csClientSock);

		// 접속 직후 미전송/복구된 오류 결과 자동 재전송
		Recovery_FlushPendingToClient(nCliFd);

		// 라인 단위(\n) NDJSON 수신 루프
		char szRecvBuf[4096];
		size_t nBufUsed = 0;
		while (g_interrupted != YES && g_bServerRunning) {
			fd_set cfds;
			FD_ZERO(&cfds);
			FD_SET(nCliFd, &cfds);
			struct timeval ctv;
			ctv.tv_sec  = 1;
			ctv.tv_usec = 0;

			int csel = select(nCliFd + 1, &cfds, NULL, NULL, &ctv);
			if (csel < 0) {
				if (errno == EINTR) continue;
				break;
			}
			if (csel == 0) {
				continue;
			}

			ssize_t nRead = recv(nCliFd, szRecvBuf + nBufUsed, sizeof(szRecvBuf) - 1 - nBufUsed, 0);
			if (nRead <= 0) {
				if (nRead < 0 && errno == EINTR) continue;
				break;
			}
			nBufUsed += (size_t)nRead;
			szRecvBuf[nBufUsed] = '\0';

			char* pStart = szRecvBuf;
			char* pNewline = NULL;
			while ((pNewline = strchr(pStart, '\n')) != NULL) {
				*pNewline = '\0';
				size_t lineLen = strlen(pStart);
				if (lineLen > 0 && pStart[lineLen - 1] == '\r') {
					pStart[lineLen - 1] = '\0';
				}
				if (pStart[0] != '\0') {
					HandleClientLine(nCliFd, pStart);
				}
				pStart = pNewline + 1;
			}

			size_t nRemain = strlen(pStart);
			if (nRemain > 0 && pStart != szRecvBuf) {
				memmove(szRecvBuf, pStart, nRemain);
			}
			nBufUsed = nRemain;
			if (nBufUsed >= sizeof(szRecvBuf) - 1) {
				// 비정상적으로 긴 라인 방지
				nBufUsed = 0;
			}
		}

		snprintf(str, sizeof(str), "Client disconnected: %s:%d (fd=%d)", szCliIp, ntohs(cliAddr.sin_port), nCliFd);
		printandlog(ALL_DEVICES, pszFuncName, USER_INFO, str);

		pthread_mutex_lock(&g_csClientSock);
		if (g_nActiveClient == nCliFd) {
			g_nActiveClient = -1;
		}
		pthread_mutex_unlock(&g_csClientSock);
		close(nCliFd);
	}

	if (g_nListenFd >= 0) {
		close(g_nListenFd);
		g_nListenFd = -1;
	}
	return NULL;
}

int FaxSock_Init(int nListenPort, const char* pszRecoveryDir, int nRetryMaxCount, int nRetryIntervalSec)
{
	if (nListenPort > 0 && nListenPort <= 65535) {
		g_nListenPort = nListenPort;
	}
	if (nRetryMaxCount >= 0) {
		g_nRetryMaxCount = nRetryMaxCount;
	}
	if (nRetryIntervalSec > 0) {
		g_nRetryIntervalSec = nRetryIntervalSec;
	}
	if (pszRecoveryDir && pszRecoveryDir[0] != '\0') {
		safe_strcpy(g_szRecoveryDir, sizeof(g_szRecoveryDir), pszRecoveryDir);
	}

	CreateDir(g_szRecoveryDir);
	snprintf(g_szInflightFile,   sizeof(g_szInflightFile),   "%s/inflight_jobs.jsonl",  g_szRecoveryDir);
	snprintf(g_szPendingResFile, sizeof(g_szPendingResFile), "%s/pending_results.jsonl", g_szRecoveryDir);

	// 기동 시 이전 비정상 종료/중단 건 복구 처리
	Recovery_ProcessOnStartup();

	g_bServerRunning = 1;
	if (pthread_create(&g_hSockServerTh, NULL, FaxSockServerTh, NULL) != 0) {
		g_bServerRunning = 0;
		return -1;
	}
	return 0;
}

void FaxSock_Shutdown(void)
{
	if (g_bServerRunning) {
		g_bServerRunning = 0;
		pthread_join(g_hSockServerTh, NULL);
	}

	pthread_mutex_lock(&g_csClientSock);
	if (g_nActiveClient >= 0) {
		close(g_nActiveClient);
		g_nActiveClient = -1;
	}
	pthread_mutex_unlock(&g_csClientSock);
}

int FaxSock_PopJob(struct OutFaxJob* pOutJob)
{
	if (!pOutJob) return 0;

	time_t tNow = time(NULL);
	pthread_mutex_lock(&g_csJobQueue);
	for (int i = 0; i < g_nQueueCount; i++) {
		if (g_stJobQueue[i].tNextTryAt == 0 || g_stJobQueue[i].tNextTryAt <= tNow) {
			*pOutJob = g_stJobQueue[i];
			if (i < g_nQueueCount - 1) {
				memmove(&g_stJobQueue[i], &g_stJobQueue[i + 1],
					(size_t)(g_nQueueCount - 1 - i) * sizeof(struct OutFaxJob));
			}
			g_nQueueCount--;
			pthread_mutex_unlock(&g_csJobQueue);
			return 1;
		}
	}
	pthread_mutex_unlock(&g_csJobQueue);
	return 0;
}

int FaxSock_RequeueJob(const struct OutFaxJob* pJob)
{
	return FaxSock_ScheduleRetry(pJob, 0, "Glare/Collision immediate retry");
}

int FaxSock_ScheduleRetry(const struct OutFaxJob* pJob, int nDelaySec, const char* pszReason)
{
	const char* pszFuncName = "FaxSock_ScheduleRetry";
	char str[MAX_STRING_SIZE];

	if (!pJob) return 0;
	if (pJob->nRetryCount >= g_nRetryMaxCount) {
		return 0;
	}

	int nActualDelay = (nDelaySec >= 0) ? nDelaySec : g_nRetryIntervalSec;

	pthread_mutex_lock(&g_csJobQueue);
	if (g_nQueueCount >= FAX_SOCK_MAX_QUEUE) {
		pthread_mutex_unlock(&g_csJobQueue);
		return 0;
	}
	struct OutFaxJob stRetry = *pJob;
	stRetry.nRetryCount++;
	stRetry.tNextTryAt = (nActualDelay > 0) ? (time(NULL) + nActualDelay) : 0;
	g_stJobQueue[g_nQueueCount++] = stRetry;
	pthread_mutex_unlock(&g_csJobQueue);

	snprintf(str, sizeof(str), "Scheduled retry { fax_id=(%s), retry=(%d/%d), next_start_page=(%d), sent_so_far=(%d), delay=(%ds), reason=(%s) }",
		stRetry.szFaxId, stRetry.nRetryCount, g_nRetryMaxCount, stRetry.nStartPage, stRetry.nSentPagesTotal, nActualDelay, pszReason ? pszReason : "");
	printandlog(ALL_DEVICES, pszFuncName, BRKT_SIP_MISC, str);

	// 클라이언트가 접속 중이면 재시도 대기 상태(RETRY_WAIT)를 비동기로 알림
	int nCliFd = -1;
	pthread_mutex_lock(&g_csClientSock);
	nCliFd = g_nActiveClient;
	pthread_mutex_unlock(&g_csClientSock);
	if (nCliFd >= 0) {
		char szMsg[256];
		snprintf(szMsg, sizeof(szMsg), "Retry %d/%d in %ds (from p.%d: %s)",
			stRetry.nRetryCount, g_nRetryMaxCount, nActualDelay, stRetry.nStartPage, pszReason ? pszReason : "SEND_FAIL");
		SendAck(nCliFd, stRetry.szFaxId, "RETRY_WAIT", 0, szMsg);
	}

	return 1;
}

void FaxSock_CompleteJob(const struct OutFaxJob* pJob, const struct OutFaxResult* pResult)
{
	const char* pszFuncName = "FaxSock_CompleteJob";
	char str[MAX_STRING_SIZE];
	if (!pJob || !pResult) return;

	// 1. 진행 중(inflight) 저널에서 제거
	Recovery_RemoveInflight(pJob->szFaxId);

	// 2. 결과 JSON 생성
	char szResJson[3072];
	BuildResultJson(pResult, szResJson, sizeof(szResJson));

	// 3. 활성 클라이언트 소켓으로 즉시 비동기 전송 (미접속/전송실패 시 pending 파일에 영속 저장)
	int nSentOk = 0;
	pthread_mutex_lock(&g_csClientSock);
	if (g_nActiveClient >= 0) {
		if (SendAll(g_nActiveClient, szResJson, strlen(szResJson)) == 0) {
			nSentOk = 1;
		}
	}
	pthread_mutex_unlock(&g_csClientSock);

	if (!nSentOk) {
		struct OutFaxResult stPending = *pResult;
		stPending.nRecovered = 1;
		BuildResultJson(&stPending, szResJson, sizeof(szResJson));
		Recovery_AppendPendingResult(szResJson);
		snprintf(str, sizeof(str), "Client unavailable -> saved RES to pending_results.jsonl { fax_id=(%s), result=(%d), attempt=(%d/%d), reason=(%s) }",
			pResult->szFaxId, pResult->nResult, pResult->nAttempt, pResult->nMaxAttempts, pResult->szErrMsg);
		printandlog(ALL_DEVICES, pszFuncName, BRKT_SIP_MISC, str);
	} else {
		snprintf(str, sizeof(str), "Sent async RES to client { fax_id=(%s), result=(%d), attempt=(%d/%d), sent_pages=(%d/%d), reason=(%s) }",
			pResult->szFaxId, pResult->nResult, pResult->nAttempt, pResult->nMaxAttempts, pResult->nSentPages, pResult->nTotalPages, pResult->szErrMsg);
		printandlog(ALL_DEVICES, pszFuncName, USER_INFO, str);
	}
}

int FaxSock_GetMaxAttempts(void)
{
	return 1 + g_nRetryMaxCount;
}

static void BuildInboundJson(const struct InFaxResult* pRes, char* pszOut, size_t nOutSize)
{
	if (!pRes || !pszOut || nOutSize == 0) {
		return;
	}

	char szEscFaxId[128];
	char szEscCaller[256];
	char szEscCallee[256];
	char szEscTiff[512];
	char szEscRemote[256];
	char szEscMedia[128];
	char szEscSpeed[128];
	char szEscFmt[64];
	char szEscHangup[512];
	char szEscErr[512];

	JsonEscape(pRes->szFaxId,     szEscFaxId,  sizeof(szEscFaxId));
	JsonEscape(pRes->szCallerNum, szEscCaller, sizeof(szEscCaller));
	JsonEscape(pRes->szCalleeNum, szEscCallee, sizeof(szEscCallee));
	JsonEscape(pRes->szTiffFile,  szEscTiff,   sizeof(szEscTiff));
	JsonEscape(pRes->szRemoteId,  szEscRemote, sizeof(szEscRemote));
	JsonEscape(pRes->szMediaType, szEscMedia,  sizeof(szEscMedia));
	JsonEscape(pRes->szSpeed,     szEscSpeed,  sizeof(szEscSpeed));
	JsonEscape(pRes->szFormat,    szEscFmt,    sizeof(szEscFmt));
	JsonEscape(pRes->szT30Hangup, szEscHangup, sizeof(szEscHangup));
	JsonEscape(pRes->szErrMsg,    szEscErr,    sizeof(szEscErr));

	const char* pszResStr = "FAIL";
	if (pRes->nResult == RCVFAX_COMPLITE)     pszResStr = "SUCCESS";
	else if (pRes->nResult == RCVFAX_PARTIAL) pszResStr = "PARTIAL";

	snprintf(pszOut, nOutSize,
		"{\"type\":\"INBOUND\",\"fax_id\":\"%s\",\"channel\":%d,\"result\":\"%s\","
		"\"recovered\":%d,\"caller_num\":\"%s\",\"callee_num\":\"%s\","
		"\"tiff_file\":\"%s\",\"rcvd_pages\":%d,"
		"\"remote_id\":\"%s\",\"media_type\":\"%s\",\"speed\":\"%s\","
		"\"ecm\":%d,\"format\":\"%s\",\"isdn_cause\":%d,\"sip_cause\":%d,"
		"\"t30_hangup\":\"%s\",\"err_code\":%d,\"err_msg\":\"%s\",\"duration_sec\":%d}\n",
		szEscFaxId, pRes->nChannel, pszResStr,
		pRes->nRecovered, szEscCaller, szEscCallee,
		szEscTiff, pRes->nRcvdPages,
		szEscRemote, szEscMedia, szEscSpeed,
		pRes->nEcm, szEscFmt, pRes->nIsdnCause, pRes->nSipCause,
		szEscHangup, pRes->nErrCode, szEscErr, pRes->nDurationSec);
}

void FaxSock_NotifyInbound(const struct InFaxResult* pResult)
{
	const char* pszFuncName = "FaxSock_NotifyInbound";
	char str[MAX_STRING_SIZE];
	if (!pResult) return;

	char szJson[4096];
	BuildInboundJson(pResult, szJson, sizeof(szJson));

	int nSentOk = 0;
	pthread_mutex_lock(&g_csClientSock);
	if (g_nActiveClient >= 0) {
		if (SendAll(g_nActiveClient, szJson, strlen(szJson)) == 0) {
			nSentOk = 1;
		}
	}
	pthread_mutex_unlock(&g_csClientSock);

	if (!nSentOk) {
		struct InFaxResult stPending = *pResult;
		stPending.nRecovered = 1;
		BuildInboundJson(&stPending, szJson, sizeof(szJson));
		Recovery_AppendPendingResult(szJson);
		snprintf(str, sizeof(str), "Client unavailable -> saved INBOUND to pending_results.jsonl { fax_id=(%s), result=(%d), pages=(%d) }",
			pResult->szFaxId, pResult->nResult, pResult->nRcvdPages);
		printandlog(ALL_DEVICES, pszFuncName, BRKT_SIP_MISC, str);
	} else {
		snprintf(str, sizeof(str), "Sent async INBOUND to client { fax_id=(%s), result=(%d), pages=(%d), file=(%s) }",
			pResult->szFaxId, pResult->nResult, pResult->nRcvdPages, pResult->szTiffFile);
		printandlog(ALL_DEVICES, pszFuncName, USER_INFO, str);
	}
}
