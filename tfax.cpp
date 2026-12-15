/**********@@@SOFT@@@WARE@@@COPY@@@RIGHT@@@**********************************
* DIALOGIC CONFIDENTIAL
*
* Copyright (C) 1990-2008 Dialogic Corporation. All Rights Reserved.
* The source code contained or described herein and all documents related
* to the source code ("Material") are owned by Dialogic Corporation or its
* suppliers or licensors. Title to the Material remains with Dialogic Corporation
* or its suppliers and licensors. The Material contains trade secrets and
* proprietary and confidential information of Dialogic or its suppliers and
* licensors. The Material is protected by worldwide copyright and trade secret
* laws and treaty provisions. No part of the Material may be used, copied,
* reproduced, modified, published, uploaded, posted, transmitted, distributed,
* or disclosed in any way without Dialogic's prior express written permission.
*
* No license under any patent, copyright, trade secret or other intellectual
* property right is granted to or conferred upon you by disclosure or delivery
* of the Materials, either expressly, by implication, inducement, estoppel or
* otherwise. Any license under such intellectual property rights must be
* express and approved by Dialogic in writing.
*
***********************************@@@SOFT@@@WARE@@@COPY@@@RIGHT@@@**********/




extern "C"
{
#include "btlib.h"
#include "iisdn.h"
}


#include <stdio.h>
#include <stdlib.h>
#include <ctype.h>
#include <string.h>
#include <time.h>
#include <signal.h>
#include <errno.h>
#include <fcntl.h>
#include <unistd.h>
#include <pthread.h>
#include <sys/time.h>
#include <sys/stat.h>
#include <sys/types.h>
#include <sys/socket.h>
#include <netinet/in.h>
#include <arpa/inet.h>
#include <ifaddrs.h>
#include <net/if.h>

#include "linux_compat.h"
#include "global_param.h"
#include "BrktFaxApi.h"
#include "FaxSocketIf.h"


#define USE_BRKT_DEBUG NO
#define USE_OPTIONS_PING YES



volatile sig_atomic_t g_interrupted = NO;

typedef int BOOL;


int done;



char* pszLocalId = "voicecommBrkt Ip-Fax";
char* pszTiffName = "multi.tif";
char* pszDestNum = "0321234567@192.168.0.33";
char* pszMyTelNum = "028641234@192.168.0.81";
char  g_szLocalIp[64] = "192.168.0.81";
int   g_bLocalIpFromArg = 0;




pthread_t hFaxThread[120];
int g_bFaxThreadStarted[120] = {0};

//const int nLicenseCh = 60;
const int nLicenseCh = 1;

pthread_mutex_t g_csForOutDial;
pthread_mutex_t g_csForLog;
pthread_mutex_t g_csForGwList;

#define MAX_GATEWAYS 16

struct GatewayInfo {
	char szIp[64];
	int  nPort;
	int  nStatus;       // 0: DOWN, 1: UP
	int  nPrevStatus;   // -1: 초기, 0: DOWN, 1: UP
	int  nLastRespCode; // 마지막 SIP 응답 코드 (200, 404 등)
};

struct GatewayInfo g_stGateways[MAX_GATEWAYS];
int g_nGatewayCount = 0;
int g_nNextGwIdx = 0;
int g_nPingIntervalSec = 10;

char* g_pszDir = "./Config/TestData.cfg";
char* g_pszUserSetParmCfg = "./Config/UserSetParm.cfg";
char* g_pszRcvFaxDir = "./RcvTif";

#if(USE_OPTIONS_PING == YES)
pthread_t g_hIPGwStateChkThread;
int g_bIPGwStateChkThreadStarted = 0;
#endif

struct args_line_admin g_hBrktAudioCodesGWAdmin;
BTLINE* g_pAudioCodesGWBTLine;
struct args_ipcallcontrol_notify g_hBrktIpGateWayState;
struct args_packet g_hBrktOpingsPing;

struct channel {
	int nIdx;
	struct args_line_admin hBrktLineAdmin;
	struct args_cc hBrktCCLow;
	struct args_telephone hBrktTel;
	struct args_fax_t30_params hBrktT30;
	struct args_fax hBrktFax;
	struct args_tiff hBrktTif;

	char szFaxDevName[MAX_SIZE_32];

	BTLINE*	phBTLine;
	FAX_RES hBrktFaxRes;

	int nMakecallActive;

	char szAni[128];
	char szDnis[128];

	char szSendFaxImg[256];
	char szRcvFaxImg[256];

	int nSendTifPageCnt;
	int nSetTifStartPage; // 멀티페이지Tif의 시작 Page 설정

	int nRcvdTifPageCnt; // 수신 팩스 페이지

	char szFaxPageCnt[8];

}g_stPort[120];




void process_aoc BT_ARGS((BTLINE *lp));
void process_call_info BT_ARGS((CALL_RES *call_res));


int SendFax( struct channel* pline, char* pszTifImgName, int fEcmYN, char* pszLocalId, int nStartPageForSend, char* pszRemoteFaxId, const int nRemoteFaxIdLen, int* pnSentPages, char* pszOutErrMsg = NULL, const int nOutErrMsgLen = 0, char* pszOutHangup = NULL, const int nOutHangupLen = 0);
//int ReceiveFax( BTLINE *lp, char* pszTifImgName, int fEcmYN, char* pszLocalId, char* pszRemoteFaxId, int* pnSentPageCnt, char* pszFaxHangup, char* pszErrMsg);
int ReceiveFax( struct channel* pline, char* pszTifImgName, int fEcmYN, char* pszLocalId, char* pszRemoteFaxId, const int nRemoteFaxIdLen, int* pnSentPageCnt);
void GetLineState(BTLINE *lp, INT8 pnLineState, char* pszLineStateName);


void Process_InCall_Info BT_ARGS((CALL_RES *call_res, char* pszAni, char* pszDnis));


int Brkt_cbTiffPage1(TFILE *phTiff, struct ifd_field* pIfd, char* pszArg);


char* PrintSignalingRate(int nSignalingRate);
void CbIpGwNotify (BTLINE* phBTLine, unsigned int nNotifyType, struct args_ipcallcontrol_notify* phBrktIpccNotify);
void Brkt_cbFaxSendingState(BTLINE* phBTLine, int	nStage, char* szOutStr);
void Brkt_cbFaxReceivingState(BTLINE* phBTLine, int nStage, char* szOutStr);
void CbIncomingCommand(BTLINE* phBTLine, struct args_packet* phPacketArgs);

void Brkt_cbFaxPageState(BTLINE* phBTLine, int nStage, char* szOutStr);

int Process_OutBoundFax(struct channel* pline, 
	char* pszTiffName,
	char* pszMyTelNum, 
	char* pszDestNum,
	char* pszLocalId,
	int nStartPageForSend,
	int nEcmUseYN,
	char* pszRemoteFaxId,
	struct OutFaxResult* pOutRes = NULL,
	int* pbCallCollision = NULL);

int Process_InBoundFax(struct channel* pline, char* pszMyTelNum, char* pszDestNum, struct InFaxResult* pInRes = NULL);

void Process_BrktRessult(struct channel* pline);
void Process_CallPAnalysis(struct channel* pline);

void processTh(void* pData);
void* BrktIpFaxTh(void* pParam);
void* BrktIpGWStateChkTh(void* pParam);
void LoadGatewaysConfig(void);
int  SelectActiveGateway(char* pszOutIp, int nIpBufSize, int* pnOutPort);
void ApplyUserSetT30Params(struct channel* pline, int* pnOutEcmUseYN);
int  GetUserSetFaxTransport(const int nCh);

static void RestoreMakeCallFlag(const int nCh, const char* pszCaller);

void dowork(struct channel* pline);

void stop_handler(int signum);

void printandlog(int index, const char * pszFuncName, int log_type, const char *msg_str);
void WriteLogFileAs(const char * pszMy_name, const char *pszMsg_str);
void CreateDir(char* Path);




// 입력받은 IPv4 주소가 현재 구동 중인 서버의 활성 NIC에 실제 할당되어 있는지 검증한다.
static int IsLocalIpOnHost(const char* pszIp, char* pszMatchedIf, size_t nIfLen)
{
	if (!pszIp || pszIp[0] == '\0') {
		return 0;
	}
	if (pszMatchedIf && nIfLen > 0) {
		pszMatchedIf[0] = '\0';
	}

	struct ifaddrs* ifaddr = NULL;
	if (getifaddrs(&ifaddr) != 0) {
		return 0;
	}

	int nFound = 0;
	for (struct ifaddrs* ifa = ifaddr; ifa != NULL; ifa = ifa->ifa_next) {
		if (!ifa->ifa_addr || ifa->ifa_addr->sa_family != AF_INET) {
			continue;
		}
		if (!(ifa->ifa_flags & IFF_UP)) {
			continue;
		}
		char szHostIp[INET_ADDRSTRLEN];
		struct sockaddr_in* sin = (struct sockaddr_in*)ifa->ifa_addr;
		if (inet_ntop(AF_INET, &sin->sin_addr, szHostIp, sizeof(szHostIp)) != NULL) {
			if (strcmp(szHostIp, pszIp) == 0) {
				if (pszMatchedIf && nIfLen > 0 && ifa->ifa_name) {
					safe_strcpy(pszMatchedIf, nIfLen, ifa->ifa_name);
				}
				nFound = 1;
				break;
			}
		}
	}

	freeifaddrs(ifaddr);
	return nFound;
}

static void PrintAvailableHostIps(void)
{
	struct ifaddrs* ifaddr = NULL;
	if (getifaddrs(&ifaddr) != 0) {
		return;
	}
	fprintf(stderr, "Available active IPv4 addresses on this server:\n");
	for (struct ifaddrs* ifa = ifaddr; ifa != NULL; ifa = ifa->ifa_next) {
		if (!ifa->ifa_addr || ifa->ifa_addr->sa_family != AF_INET) {
			continue;
		}
		if (!(ifa->ifa_flags & IFF_UP)) {
			continue;
		}
		char szHostIp[INET_ADDRSTRLEN];
		struct sockaddr_in* sin = (struct sockaddr_in*)ifa->ifa_addr;
		if (inet_ntop(AF_INET, &sin->sin_addr, szHostIp, sizeof(szHostIp)) != NULL) {
			fprintf(stderr, "  - %-12s : %s\n", ifa->ifa_name ? ifa->ifa_name : "unknown", szHostIp);
		}
	}
	freeifaddrs(ifaddr);
}

static void PrintUsage(const char* pszProg)
{
	printf("Usage: %s [local_ip | -i <local_ip> | --local-ip <local_ip>]\n", pszProg ? pszProg : "./tfax");
	printf("  Example: %s 192.168.0.81\n", pszProg ? pszProg : "./tfax");
	printf("  Example: %s -i 192.168.0.81\n", pszProg ? pszProg : "./tfax");
}

int main(int argc, char* argv[])
{
	char str[MAX_STRING_SIZE];
	const char* pszFuncName = "Main";

	// 실행 아규먼트에서 로컬 IP 파싱 (예: ./tfax 192.168.0.81 또는 ./tfax -i 192.168.0.81)
	const char* pszArgIp = NULL;
	for (int i = 1; i < argc; i++) {
		if (strcmp(argv[i], "-h") == 0 || strcmp(argv[i], "--help") == 0) {
			PrintUsage(argv[0]);
			return 0;
		}
		else if ((strcmp(argv[i], "-i") == 0 || strcmp(argv[i], "--local-ip") == 0) && (i + 1) < argc) {
			pszArgIp = argv[++i];
		}
		else if (argv[i][0] != '-') {
			pszArgIp = argv[i];
		}
	}

	if (pszArgIp != NULL) {
		struct in_addr tmpAddr;
		if (inet_pton(AF_INET, pszArgIp, &tmpAddr) != 1) {
			fprintf(stderr, "Invalid local IPv4 address: %s\n", pszArgIp);
			PrintUsage(argv[0]);
			return 1;
		}
		char szMatchedIf[64];
		if (!IsLocalIpOnHost(pszArgIp, szMatchedIf, sizeof(szMatchedIf))) {
			fprintf(stderr, "Error: IP address '%s' is not assigned to any active interface on this server.\n", pszArgIp);
			PrintAvailableHostIps();
			return 1;
		}
		printf("Verified local IP: %s (interface: %s)\n", pszArgIp, szMatchedIf);
		safe_strcpy(g_szLocalIp, sizeof(g_szLocalIp), pszArgIp);
		g_bLocalIpFromArg = 1;
	}

	
	SleepMs(2 * 1000);

	signal(SIGINT, stop_handler);
	signal(SIGFPE, stop_handler);  /* floating point exception */
	signal(SIGSEGV, stop_handler); /* segment violation */
	signal(SIGTERM, stop_handler); /* Software termination signal from kill */
#ifdef SIGBREAK
	signal(SIGBREAK, stop_handler);  /* Ctrl-Break sequence */
#endif
	signal(SIGABRT, stop_handler); /* abnormal termination triggered by abort call */
	signal(SIGPIPE, SIG_IGN);      /* Ignore broken pipe on Linux */

	BT_API_SET_VER();

	pthread_mutex_init(&g_csForOutDial, NULL);
	pthread_mutex_init(&g_csForLog, NULL);
	pthread_mutex_init(&g_csForGwList, NULL);
	CreateDir(g_pszRcvFaxDir);
	LoadGatewaysConfig();


	int nCh;

	for(nCh = 0; nCh < nLicenseCh; nCh++) {
		g_stPort[nCh].nIdx = nCh;
		snprintf(g_stPort[nCh].szFaxDevName, sizeof(g_stPort[nCh].szFaxDevName), "BrktCh%03d", nCh+1);
	}

	snprintf(str, sizeof(str), "\n\n\n!!!! Brkt SR140 IP Fax Start (LocalIP=%s, FromArg=%d) !!!!\n\n",
		g_szLocalIp, g_bLocalIpFromArg);
	printandlog(ALL_DEVICES, pszFuncName, USER_INFO, str);

#if(USE_BRKT_DEBUG == YES)
	struct args_debug_mode args_debug;
	BTERR bterr;

	BT_API_SET_VER();
	BT_ZERO(args_debug);
	args_debug.mode = DEBUG_ALL;
	args_debug.options = API_DBG_MODE_SET;
	BfvDebugModeSetAdv(&args_debug);
#endif

#if(USE_OPTIONS_PING == YES)
	if (pthread_create(&g_hIPGwStateChkThread, NULL, BrktIpGWStateChkTh, NULL) != 0) {
		snprintf(str, sizeof(str), "BrktIpGWStateChkTh() pthread_create failed");
		printandlog(ALL_DEVICES, pszFuncName, BRKT_SIP_APIERR, str);
	}
	else {
		g_bIPGwStateChkThreadStarted = 1;
		snprintf(str, sizeof(str), "BrktIpGWStateChkTh() { g_hIPGwStateChkThread=(0x%lx) }", (unsigned long)g_hIPGwStateChkThread);
		printandlog(ALL_DEVICES, pszFuncName, BRKT_SIP_APICALL, str);
	}
#endif

	int nSockEnable = GetPrivateProfileInt("SOCKET", "Enable", 1, g_pszDir);
	if (nSockEnable) {
		int nSockPort       = GetPrivateProfileInt("SOCKET", "ListenPort", 9100, g_pszDir);
		int nRetryMaxCount  = GetPrivateProfileInt("SOCKET", "RetryMaxCount", FAX_SOCK_DEFAULT_RETRIES, g_pszDir);
		int nRetryInterval  = GetPrivateProfileInt("SOCKET", "RetryIntervalSec", FAX_SOCK_DEFAULT_RETRY_SEC, g_pszDir);
		char szRecoveryDir[256];
		GetPrivateProfileString("SOCKET", "RecoveryDir", "./Recovery", szRecoveryDir, sizeof(szRecoveryDir), g_pszDir);
		if (FaxSock_Init(nSockPort, szRecoveryDir, nRetryMaxCount, nRetryInterval) < 0) {
			snprintf(str, sizeof(str), "FaxSock_Init(port=%d, dir=%s) failed", nSockPort, szRecoveryDir);
			printandlog(ALL_DEVICES, pszFuncName, BRKT_SIP_APIERR, str);
		} else {
			snprintf(str, sizeof(str), "FaxSock_Init OK { port=(%d), recovery=(%s), retryMax=(%d), retryInterval=(%ds) }",
				nSockPort, szRecoveryDir, nRetryMaxCount, nRetryInterval);
			printandlog(ALL_DEVICES, pszFuncName, USER_INFO, str);
		}
	}

	for(nCh = 0; nCh < nLicenseCh; nCh++)
	{
		if (pthread_create(&hFaxThread[nCh], NULL, BrktIpFaxTh, (void*)&g_stPort[nCh].nIdx) == 0) {
			g_bFaxThreadStarted[nCh] = YES;
			snprintf(str, sizeof(str), "BrktIpFaxTh() { hFaxThread=(0x%lx) }", (unsigned long)hFaxThread[nCh]);
			printandlog(nCh, pszFuncName, USER_INFO, str);
			SleepMs(200);
		}
		else {
			snprintf(str, sizeof(str), "BrktIpFaxTh() Err (nCh = %d)", nCh);
			printandlog(nCh, pszFuncName, USER_INFO, str);
			exit(0);
		}
	}


	
	for(;;)
	{
		if(g_interrupted == YES)
			break;

		SleepMs(1000);
	}

	// 프로그램 종료
	for(nCh = 0; nCh < nLicenseCh; nCh++)
	{
		if (g_stPort[nCh].phBTLine != NULL) {
			Brkt_CloseFaxDevice(g_stPort[nCh].phBTLine, g_stPort[nCh].hBrktLineAdmin);
			snprintf(str, sizeof(str), "Brkt_CloseFaxDevice(), { phBTLine=(%p) }", (void*)g_stPort[nCh].phBTLine);
			g_stPort[nCh].phBTLine = NULL;
			printandlog(nCh, pszFuncName, BRKT_FAX_APICALL, str);
		}
	}

	SleepMs(10 * 1000);

#if(USE_OPTIONS_PING == YES)
	if (g_bIPGwStateChkThreadStarted) {
		// BrktIpGWStateChkTh는 g_interrupted == YES 감지 시 정상 종료하므로
		// mutex 데드락을 유발할 수 있는 pthread_cancel 대신 안전하게 join한다.
		pthread_join(g_hIPGwStateChkThread, NULL);
		snprintf(str, sizeof(str), "pthread_join() { g_hIPGwStateChkThread=(0x%lx) }", (unsigned long)g_hIPGwStateChkThread);
		printandlog(SIP_GW_DEVICE, pszFuncName, USER_INFO, str);
		SleepMs(100);
	}

	if (g_pAudioCodesGWBTLine != NULL) {
		BfvSessionDetach(g_pAudioCodesGWBTLine, &g_hBrktAudioCodesGWAdmin);
		snprintf(str, sizeof(str), "BfvSessionDetach() { g_pAudioCodesGWBTLine=(%p) }", (void*)g_pAudioCodesGWBTLine);
		printandlog(SIP_GW_DEVICE, pszFuncName, USER_INFO, str);
	}
#endif

	for(nCh = 0; nCh < nLicenseCh; nCh++)
	{
		if (g_bFaxThreadStarted[nCh]) {
			pthread_join(hFaxThread[nCh], NULL);
			snprintf(str, sizeof(str), "pthread_join() { hFaxThread=(0x%lx) }", (unsigned long)hFaxThread[nCh]);
			printandlog(nCh, pszFuncName, USER_INFO, str);
		}
	}

	FaxSock_Shutdown();

	pthread_mutex_destroy(&g_csForOutDial);
	pthread_mutex_destroy(&g_csForLog);
	pthread_mutex_destroy(&g_csForGwList);

	return 0;
}



// HELPER METHODS (async-signal-safe)
void stop_handler(int signum)
{
	(void)signum;
	g_interrupted = YES;
}


// Config/TestData.cfg의 [GATEWAYS] 섹션에서 다중 VoIP Gateway 목록을 로드한다.
void LoadGatewaysConfig(void)
{
	const char* pszFuncName = "LoadGatewaysConfig";

	char str[MAX_STRING_SIZE];
	
	pthread_mutex_lock(&g_csForGwList);
	memset(g_stGateways, 0, sizeof(g_stGateways));
	g_nGatewayCount = 0;
	g_nNextGwIdx = 0;

	int nCfgCount = GetPrivateProfileInt("GATEWAYS", "Count", 0, g_pszDir);
	g_nPingIntervalSec = GetPrivateProfileInt("GATEWAYS", "PingIntervalSec", 10, g_pszDir);
	if (g_nPingIntervalSec < 1) g_nPingIntervalSec = 10;
	if (nCfgCount > MAX_GATEWAYS) nCfgCount = MAX_GATEWAYS;

	for (int i = 0; i < nCfgCount; i++) {
		char szKey[32];
		char szVal[128];
		snprintf(szKey, sizeof(szKey), "GW%d", i + 1);
		GetPrivateProfileString("GATEWAYS", szKey, "", szVal, sizeof(szVal), g_pszDir);
		if (szVal[0] == '\0') continue;

		struct GatewayInfo* pGw = &g_stGateways[g_nGatewayCount];
		if(!pGw) { continue; }

		pGw->nPort = 5060;
		pGw->nStatus = 0;
		pGw->nPrevStatus = -1;
		pGw->nLastRespCode = 0;

		char* pColon = strchr(szVal, ':');
		if (pColon) {
			*pColon = '\0';
			pGw->nPort = atoi(pColon + 1);
			if (pGw->nPort <= 0) pGw->nPort = 5060;
		}
		safe_strcpy(pGw->szIp, sizeof(pGw->szIp), szVal);

		snprintf(str, sizeof(str), "Loaded GW[%d]: %s:%d", g_nGatewayCount, pGw->szIp, pGw->nPort);
		printandlog(SIP_GW_DEVICE, pszFuncName, USER_INFO, str);
		g_nGatewayCount++;
	}

	// [GATEWAYS] 섹션이 비어 있으면 기존 [INFO] DestNum에서 단일 GW 폴백 추출
	if (g_nGatewayCount == 0) {
		char szDestCfg[MAX_SIZE_128];

		memset(szDestCfg, 0x00, sizeof(szDestCfg));
		GetPrivateProfileString("INFO", "DestNum", pszDestNum, szDestCfg, sizeof(szDestCfg), g_pszDir);

		char* pAt = strchr(szDestCfg, '@');
		struct GatewayInfo* pGw = &g_stGateways[0];
		pGw->nPort = 5060;
		pGw->nStatus = 1; // 폴백 기본 활성
		pGw->nPrevStatus = -1;
		if (pAt && *(pAt + 1) != '\0') {
			strncpy(pGw->szIp, pAt + 1, sizeof(pGw->szIp) - 1);
			char* pColon = strchr(pGw->szIp, ':');
			if (pColon) {
				*pColon = '\0';
				pGw->nPort = atoi(pColon + 1);
				if (pGw->nPort <= 0) pGw->nPort = 5060;
			}
		} else {
			safe_strcpy(pGw->szIp, sizeof(pGw->szIp), "192.168.0.33");
		}
		g_nGatewayCount = 1;
		snprintf(str, sizeof(str), "Fallback GW[0]: %s:%d", pGw->szIp, pGw->nPort);
		printandlog(SIP_GW_DEVICE, pszFuncName, USER_INFO, str);
	}

	pthread_mutex_unlock(&g_csForGwList);
}

// 살아있는(UP) Gateway 중 라운드로빈(Round-Robin)으로 1대를 선택한다.
// 반환값: 선택된 GW 인덱스 (0 이상), 모든 GW가 DOWN이면 -1
int SelectActiveGateway(char* pszOutIp, int nIpBufSize, int* pnOutPort)
{
	const char* pszFuncName = "SelectActiveGateway";

	if (!pszOutIp || nIpBufSize <= 0 || !pnOutPort) {
		return -1;
	}

	int nSelected = -1;

	pthread_mutex_lock(&g_csForGwList);
	if (g_nGatewayCount > 0) {
		for (int i = 0; i < g_nGatewayCount; i++) {
			int idx = (g_nNextGwIdx + i) % g_nGatewayCount;
			if (g_stGateways[idx].nStatus == 1) {
				strncpy(pszOutIp, g_stGateways[idx].szIp, nIpBufSize - 1);
				pszOutIp[nIpBufSize - 1] = '\0';
				*pnOutPort = g_stGateways[idx].nPort;
				g_nNextGwIdx = (idx + 1) % g_nGatewayCount;
				nSelected = idx;
				break;
			}
		}
	}
	pthread_mutex_unlock(&g_csForGwList);
	return nSelected;
}

// 목적지 번호(@ 앞부분) 길이가 7자리 초과이고 Config/TestData.cfg [INFO] OutPrefix가 설정되어 있으면 Prefix를 부착한다.
static void ApplyOutPrefix(int nCh, char* pszDestNum, size_t nDestSize)
{
	const char* pszFuncName = "ApplyOutPrefix";
	char str[MAX_STRING_SIZE];
	char szPrefix[32];

	if (!pszDestNum || nDestSize == 0 || pszDestNum[0] == '\0') {
		return;
	}

	GetPrivateProfileString("INFO", "OutPrefix", "", szPrefix, sizeof(szPrefix), g_pszDir);
	if (szPrefix[0] == '\0') {
		return;
	}

	const char* pAt = strchr(pszDestNum, '@');
	size_t nNumLen = pAt ? (size_t)(pAt - pszDestNum) : strlen(pszDestNum);

	// 7자리 이하(내선 등)는 Prefix 미부착
	if (nNumLen <= 7) {
		return;
	}

	// 이미 동일한 Prefix로 시작하면 중복 부착 방지
	size_t nPrefixLen = strlen(szPrefix);
	if (nNumLen >= nPrefixLen && strncmp(pszDestNum, szPrefix, nPrefixLen) == 0) {
		return;
	}

	char szOrig[MAX_SIZE_128];
	char szNew[MAX_SIZE_256];
	safe_strcpy(szOrig, sizeof(szOrig), pszDestNum);
	snprintf(szNew, sizeof(szNew), "%s%s", szPrefix, szOrig);
	safe_strcpy(pszDestNum, nDestSize, szNew);

	snprintf(str, sizeof(str), "Applied OutPrefix=(%s): (%s) -> (%s)", szPrefix, szOrig, pszDestNum);
	printandlog(nCh, pszFuncName, USER_INFO, str);
}

// Config/UserSetParm.cfg에서 T.30 파라미터를 읽어 BfvFaxT30Params()로 적용한다.
static unsigned ParseBitRateMacro(int nBps)
{
	switch (nBps) {
		case 2400:  return BITRATE_2400;
		case 4800:  return BITRATE_4800;
		case 7200:  return BITRATE_7200;
		case 9600:  return BITRATE_9600;
		case 12000: return BITRATE_12000;
		case 14400: return BITRATE_14400;
		case 16800: return BITRATE_16800;
		case 19200: return BITRATE_19200;
		case 21600: return BITRATE_21600;
		case 24000: return BITRATE_24000;
		case 26400: return BITRATE_26400;
		case 28800: return BITRATE_28800;
		case 31200: return BITRATE_31200;
		case 33600: return BITRATE_33600;
		default:    return BITRATE_GENERIC;
	}
}

static unsigned ParseModulationMacro(const char* pszMod)
{
	if (strcasecmp(pszMod, "V27") == 0) return MODULATION_V27;
	if (strcasecmp(pszMod, "V29") == 0) return MODULATION_V29;
	if (strcasecmp(pszMod, "V33") == 0) return MODULATION_V33;
	if (strcasecmp(pszMod, "V17") == 0) return MODULATION_V17;
	if (strcasecmp(pszMod, "V34") == 0) return MODULATION_V34;
	if (strcasecmp(pszMod, "IAF") == 0) return MODULATION_IAF;
	return MODULATION_GENERIC;
}

static unsigned ParseCompressionMacro(const char* pszComp)
{
	if (strcasecmp(pszComp, "MH") == 0)        return LINECOMPR_MH;
	if (strcasecmp(pszComp, "MR_MH") == 0)     return LINECOMPR_MR_MH;
	if (strcasecmp(pszComp, "MMR_MR_MH") == 0) return LINECOMPR_MMR_MR_MH;
	if (strcasecmp(pszComp, "MMR_MH") == 0)    return LINECOMPR_MMR_MH;
	return LINECOMPR_ANY;
}

static unsigned ParseScanTimeMacro(const int nScanMs)
{
	switch (nScanMs) {
		case 5:  return SCANTIME_5;
		case 10: return SCANTIME_10;
		case 20: return SCANTIME_20;
		case 40: return SCANTIME_40;
		default: return SCANTIME_0;
	}
}

void ApplyUserSetT30Params(struct channel* pline, int* pnOutEcmUseYN)
{
	char* pszFuncName = "ApplyUserSetT30Params";

	char str[MAX_STRING_SIZE];
	char szErrMsg[256];
	

	if (!pline || !pline->phBTLine) return;

	int nCh = pline->nIdx;
	int nEnable = GetPrivateProfileInt("T30_PARAMS", "Enable", 0, g_pszUserSetParmCfg);
	int nUseEcm = GetPrivateProfileInt("T30_PARAMS", "UseEcm", USE_ECM_CFG_DEFALUT, g_pszUserSetParmCfg);
	if (pnOutEcmUseYN) {
		*pnOutEcmUseYN = nUseEcm;
	}

	if (!nEnable) {
		snprintf(str, sizeof(str), "UserSetParm.cfg T30_PARAMS disabled (Enable=0), UseEcm=(%d)", nUseEcm);
		printandlog(nCh, pszFuncName, BRKT_FAX_MISC, str);
		return;
	}

	int nBitRateVal = GetPrivateProfileInt("T30_PARAMS", "BitRate", 0, g_pszUserSetParmCfg);
	char szMod[32];
	char szComp[32];
	GetPrivateProfileString("T30_PARAMS", "Modulation", "GENERIC", szMod, sizeof(szMod), g_pszUserSetParmCfg);
	GetPrivateProfileString("T30_PARAMS", "LineCompression", "ANY", szComp, sizeof(szComp), g_pszUserSetParmCfg);
	int nScanTimeVal  = GetPrivateProfileInt("T30_PARAMS", "ScanTime", 0, g_pszUserSetParmCfg);
	int nIafBitRate   = GetPrivateProfileInt("T30_PARAMS", "IafBitRate", 0, g_pszUserSetParmCfg);
	int nTxLevel      = GetPrivateProfileInt("T30_PARAMS", "TxLevel", 0, g_pszUserSetParmCfg);
	int nRxLevel      = GetPrivateProfileInt("T30_PARAMS", "RxLevel", 0, g_pszUserSetParmCfg);

	unsigned uBitRate  = ParseBitRateMacro(nBitRateVal);
	unsigned uMod      = ParseModulationMacro(szMod);
	unsigned uComp     = ParseCompressionMacro(szComp);
	unsigned uScanTime = ParseScanTimeMacro(nScanTimeVal);

	memset(szErrMsg, 0x00, sizeof(szErrMsg));
	int nRet = Brkt_SetT30ParamEx(pline->phBTLine, pline->hBrktT30,
		uBitRate, uMod, uComp, uScanTime, (unsigned)nIafBitRate, nTxLevel, nRxLevel, szErrMsg, sizeof(szErrMsg));
	if (nRet < 0) {
		snprintf(str, sizeof(str), "Brkt_SetT30ParamEx() Err { szErrMsg=(%s) }", szErrMsg);
		printandlog(nCh, pszFuncName, BRKT_FAX_APIERR, str);
	} else {
		snprintf(str, sizeof(str), "UserSetParm.cfg Applied { BitRate=(%d), Mod=(%s), Comp=(%s), ScanTime=(%dms), IafRate=(%d), Tx=(%d), Rx=(%d), UseEcm=(%d) }",
			nBitRateVal, szMod, szComp, nScanTimeVal, nIafBitRate, nTxLevel, nRxLevel, nUseEcm);
		printandlog(nCh, pszFuncName, BRKT_FAX_APICALL, str);
	}
}

// Config/UserSetParm.cfg에서 호별 팩스 전송 프로토콜(DEFAULT / RTP_PREFERRED / RTP_ONLY)을 읽는다.
// RTP_PREFERRED : T.38보다 G.711을 우선하되, 상대방이 T.38을 요구하면 유연하게 맞춤
int GetUserSetFaxTransport(const int nCh)
{
	const char* pszFuncName = "GetUserSetFaxTransport";

	char str[MAX_STRING_SIZE];
	char szTransport[32];
	int nMode = FAX_TRANSPORT_PROTOCOL_DEFAULT;

	GetPrivateProfileString("T30_PARAMS", "FaxTransport", "DEFAULT", szTransport, sizeof(szTransport), g_pszUserSetParmCfg);
	if (strcasecmp(szTransport, "RTP_ONLY") == 0) {
		nMode = FAX_TRANSPORT_PROTOCOL_RTP_ONLY;
	}
	else if (strcasecmp(szTransport, "RTP_PREFERRED") == 0 || strcasecmp(szTransport, "RTP") == 0) {
		nMode = FAX_TRANSPORT_PROTOCOL_RTP;
	}
	else {
		nMode = FAX_TRANSPORT_PROTOCOL_DEFAULT;
	}

	snprintf(str, sizeof(str), "UserSetParm.cfg FaxTransport=(%s) -> mode=(%d)", szTransport, nMode);
	printandlog(nCh, pszFuncName, BRKT_FAX_MISC, str);
	return nMode;
}




// 등록된 여러 단독 VoIP Gateway의 상태를 SIP OPTIONS로 주기적으로 확인한다.
// Rocky Linux 9.x 테스트에서, 
// Linux Bostsrv 6.18.4에서 앱이 BfvSessionAttach(HOST_MODULE(1)) + BfvIPCallControlNotify()를 호출하면 Bostsrv가 크래시되는 문제가 발생
// Windows에서는 문제없었는데.. 당분간 아래를 사용
void* BrktIpGWStateChkTh(void* pParam)
{
	const char* pszFuncName = "BrktIpGWStateChkTh";

	char str[MAX_STRING_SIZE];
	char szMyCfg[MAX_SIZE_128];
	char szLocalIp[64];
	unsigned int nCSeq = 1;

	safe_strcpy(szLocalIp, sizeof(szLocalIp), g_szLocalIp);
	if (!g_bLocalIpFromArg) {
		GetPrivateProfileString("INFO", "MyFaxNum", pszMyTelNum, szMyCfg, sizeof(szMyCfg), g_pszDir);
		char* pAt = strchr(szMyCfg, '@');
		if (pAt && *(pAt + 1) != '\0') {
			safe_strcpy(szLocalIp, sizeof(szLocalIp), pAt + 1);
			char* pColon = strchr(szLocalIp, ':');
			if (pColon) *pColon = '\0';
		}
	}

	int sock = socket(AF_INET, SOCK_DGRAM, 0);
	if (sock < 0) {
		snprintf(str, sizeof(str), "OPTIONS socket() failed: errno=(%d)", errno);
		printandlog(SIP_GW_DEVICE, pszFuncName, BRKT_SIP_APIERR, str);
		return NULL;
	}

	// 개별 GW 응답 타임아웃 2초 설정
	struct timeval tv;
	tv.tv_sec = 2;
	tv.tv_usec = 0;
	setsockopt(sock, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof(tv));

	// OS가 빈 임시 포트에 자동 바인딩 (Bostsrv 5060 포트와 충돌 없음)
	struct sockaddr_in local_addr;
	memset(&local_addr, 0, sizeof(local_addr));
	local_addr.sin_family = AF_INET;
	local_addr.sin_addr.s_addr = INADDR_ANY;
	local_addr.sin_port = 0;
	bind(sock, (struct sockaddr*)&local_addr, sizeof(local_addr));

	socklen_t local_len = sizeof(local_addr);
	getsockname(sock, (struct sockaddr*)&local_addr, &local_len);
	int nLocalPort = ntohs(local_addr.sin_port);

	snprintf(str, sizeof(str), "Multi-GW SIP OPTIONS Monitor Start { GwCount=(%d), Local=(%s:%d), Interval=(%dsec) }",
		g_nGatewayCount, szLocalIp, nLocalPort, g_nPingIntervalSec);
	printandlog(SIP_GW_DEVICE, pszFuncName, BRKT_SIP_APICALL, str);

	for (;;)
	{
		if (g_interrupted == YES)
			break;

		int nGwTotal = g_nGatewayCount;
		for (int i = 0; i < nGwTotal && g_interrupted != YES; i++)
		{
			char szGwIp[64];
			int nGwPort;

			pthread_mutex_lock(&g_csForGwList);
			strncpy(szGwIp, g_stGateways[i].szIp, sizeof(szGwIp) - 1);
			szGwIp[sizeof(szGwIp) - 1] = '\0';
			nGwPort = g_stGateways[i].nPort;
			pthread_mutex_unlock(&g_csForGwList);

			struct sockaddr_in gw_addr;
			memset(&gw_addr, 0, sizeof(gw_addr));
			gw_addr.sin_family = AF_INET;
			gw_addr.sin_port = htons((uint16_t)nGwPort);
			if (inet_pton(AF_INET, szGwIp, &gw_addr.sin_addr) <= 0) {
				continue;
			}

			char szReq[1024];
			char szResp[2048];
			unsigned long tNow = (unsigned long)time(NULL);

			snprintf(szReq, sizeof(szReq),
				"OPTIONS sip:%s:%d SIP/2.0\r\n"
				"Via: SIP/2.0/UDP %s:%d;rport;branch=z9hG4bK-opt-%d-%lu-%u\r\n"
				"Max-Forwards: 70\r\n"
				"From: <sip:sr140@%s>;tag=opt-%d-%u\r\n"
				"To: <sip:%s:%d>\r\n"
				"Call-ID: opt-%d-%lu-%u@%s\r\n"
				"CSeq: %u OPTIONS\r\n"
				"Contact: <sip:sr140@%s:%d>\r\n"
				"Accept: application/sdp\r\n"
				"Content-Length: 0\r\n\r\n",
				szGwIp, nGwPort,
				szLocalIp, nLocalPort, i, tNow, nCSeq,
				szLocalIp, i, nCSeq,
				szGwIp, nGwPort,
				i, tNow, nCSeq, szLocalIp,
				nCSeq,
				szLocalIp, nLocalPort);

			int nCurStatus = 0; // DOWN
			int nSipRespCode = 0;

			if (sendto(sock, szReq, strlen(szReq), 0, (struct sockaddr*)&gw_addr, sizeof(gw_addr)) > 0) {
				struct sockaddr_in from_addr;
				socklen_t from_len = sizeof(from_addr);
				ssize_t nRecv = recvfrom(sock, szResp, sizeof(szResp) - 1, 0, (struct sockaddr*)&from_addr, &from_len);
				if (nRecv > 0) {
					szResp[nRecv] = '\0';
					if (sscanf(szResp, "SIP/2.0 %d", &nSipRespCode) == 1 && nSipRespCode > 0) {
						nCurStatus = 1; // UP
					}
				}
			}

			int bStatusChanged = 0;
			pthread_mutex_lock(&g_csForGwList);
			g_stGateways[i].nStatus = nCurStatus;
			g_stGateways[i].nLastRespCode = nSipRespCode;
			if (nCurStatus != g_stGateways[i].nPrevStatus) {
				g_stGateways[i].nPrevStatus = nCurStatus;
				bStatusChanged = 1;
			}
			pthread_mutex_unlock(&g_csForGwList);

			if (bStatusChanged) {
				snprintf(str, sizeof(str), "Gateway[%d] (%s:%d) { Status=(%d), Sip Response=(%d), Status Desc=(%s) }",
					i, szGwIp, nGwPort, nCurStatus, nSipRespCode,
					nCurStatus ? "UP (IP_CC_GATEWAY_STATUS_UP)" : "DOWN (TIMEOUT)");
				printandlog(SIP_GW_DEVICE, pszFuncName, nCurStatus ? BRKT_FAX_APICALL : BRKT_SIP_APIERR, str);
			}
		}

		nCSeq++;

		// 설정된 주기(초)만큼 대기 (종료 시그널 즉시 반응을 위해 1초씩 분할)
		for (int s = 0; s < g_nPingIntervalSec && g_interrupted != YES; s++) {
			SleepMs(1000);
		}
	}

	close(sock);
	return NULL;
}



void* BrktIpFaxTh(void* pParam)
{
	const char* pszFuncName = "BrktIpFaxTh";

	char str[MAX_STRING_SIZE];
	
	BTERR bterr;

	if (!pParam) { return NULL; }
	int nIdx = *(int*)pParam;
	if(nIdx < 0 || nIdx >= nLicenseCh) { return NULL; }

	struct channel* pline;
	pline = &g_stPort[nIdx];
	if(!pline) {
		printf("!pline");
		exit(0);
	}

	pline->phBTLine = Brkt_OpenFaxDevice(nIdx, pline->hBrktLineAdmin);
	if ( pline->phBTLine == NULL ) {
		BfvErrorMessage(pline->phBTLine, &pline->hBrktLineAdmin.res,&bterr);
		snprintf(str, sizeof(str), "BfvLineAttach: %s", bterr.long_msg);
		printandlog(nIdx, pszFuncName, USER_INFO, str);
		exit(1);
	}

	snprintf(str, sizeof(str), "Brkt_OpenFaxDevice(), { phBTLine=(%p) }", (void*)pline->phBTLine);
	printandlog(nIdx, pszFuncName, BRKT_FAX_APICALL, str);

	for(;;) {
		if(g_interrupted == YES) {
			break;
		}

		dowork(pline);
	}

	return NULL;
}







// inbound call 정보(ANI/DNIS) 추출
void Process_InCall_Info(CALL_RES *call_res, char* pszAni, char* pszDnis)
{
	if(!call_res) { return; }

	if (strlen(call_res->called_party_number)) {
		printf("Called party number: \"%s\"\n", call_res->called_party_number);
		safe_strcpy(pszDnis, MAX_DID, call_res->called_party_number);
	}

	if (strlen(call_res->called_party_subaddress)) {
		printf("Called party subaddress: \"%s\"\n", call_res->called_party_subaddress);
	}
		
	if (strlen(call_res->calling_party_number)) {
		printf("Calling party number: \"%s\"\n", call_res->calling_party_number);
		safe_strcpy(pszAni, MAX_DID, call_res->calling_party_number);
	}

	if (strlen(call_res->calling_party_subaddress)) {
		printf("Calling party subaddress: \"%s\"\n", call_res->calling_party_subaddress);
	}

	if (strlen(call_res->redir_number)) {
		printf("Redirection number: \"%s\", reason %X\n", call_res->redir_number, call_res->redir_reason);
	}

	if (strlen(call_res->sip_call_id)) {
		printf("SIP Call-ID: \"%s\"\n",	call_res->sip_call_id);
	}
}


// Glare(동시 착/발신 충돌) 발생 시 발신 요청 FLAG를 1 복원하여 재시도할 수 있게 한다.
static void RestoreMakeCallFlag(const int nCh, const char* pszCaller)
{
	const char*  pszFuncName = "RestoreMakeCallFlag";

	char str[MAX_STRING_SIZE];
	char szFlag[16];

	pthread_mutex_lock(&g_csForOutDial);
	int nCurFlag = GetPrivateProfileInt("MAKECALL", "FLAG", 0, g_pszDir);
	nCurFlag++;
	snprintf(szFlag, sizeof(szFlag), "%d", nCurFlag);
	WritePrivateProfileString("MAKECALL", "FLAG", szFlag, g_pszDir);
	pthread_mutex_unlock(&g_csForOutDial);

	snprintf(str, sizeof(str), "RestoreMakeCallFlag() -> MAKECALL FLAG=(%s)", szFlag);
	printandlog(nCh, (char*)pszCaller, USER_INFO, str);
}




void dowork(struct channel* pline)
{
	const char* pszFuncName = "dowork";

	if(!pline) {
		printf("dowork() !pline");
		exit(0);
	}

	char str[MAX_STRING_SIZE];
	

	int nCh;

	int nFaxRet;

/*
    TFILE *tp = NULL;
    BTERR bterr;
    time_t start_time = 0;
    struct args_line_admin args_admin;
	struct args_cc args_cc_low;
    struct args_fax args_fax;
    struct args_tiff args_tiff;
*/	
	char szAni[MAX_DID];
	char szDnis[MAX_DID];
	char szSipCallId[MAX_DID];

	int nLineState;
	int nSentFaxPagesCnt;

	int nPageCntOfTiff;

	char szHeader[128];
	char szErrMsg[256];
	char szFaxHangup[256];
	int nBrktErrCode;

	int nTmp;


	int nRet;
	char szRemoteFaxId[128];

	int nSentPageCnt;

	int nStartPageForSend;

	int nEcmUseYN;

	int nIsdnCause;
	int nSipCause;

	time_t wait_time;


	

	char szLocalId[MAX_SIZE_128];
	char szTiffName[MAX_SIZE_128];
	char szDestNum[MAX_SIZE_128];
	char szMyFaxNum[MAX_SIZE_128];

	


	int nWaitAlertTimeOut = 30;
	int nWaitRingTimeOut = 500; // 수신 대기 중 500ms 주기로 발신 요청 확인

	int nThisCallType;

	nCh = pline->nIdx;
    
	pline->nMakecallActive = NO;


	


	printandlog(nCh, pszFuncName, USER_WITH_NULL, "NewCallWait");


   
	memset(szErrMsg, 0x00, sizeof(szErrMsg));
	nRet = Brkt_ResetLineDev(pline->phBTLine, pline->hBrktLineAdmin, szErrMsg, sizeof(szErrMsg));
	if(nRet) {
		snprintf(str, sizeof(str), "Brkt_ResetLineDev() Err { szErrMsg=(%s) }", szErrMsg);
		printandlog(nCh, pszFuncName, BRKT_FAX_APIERR, str);

		SleepMs(1000 * 5);
		return;
	}
	snprintf(str, sizeof(str), "Brkt_ResetLineDev()");
	printandlog(nCh, pszFuncName, BRKT_FAX_APICALL, str);



	// 해당 채널에 fax기능이 있는지
	if (!LINE_HAS_CAP(pline->phBTLine,CAP_FAX_XMIT)) {
		snprintf(str, sizeof(str), "unit %d does not support fax", LINE_UNIT_NUM(pline->phBTLine));
		printandlog(nCh, pszFuncName, BRKT_FAX_APIERR, str);
		return;
	}

	/* Set up fax result structure */
	BT_ZERO(pline->hBrktFaxRes);
	LINE_FAX_RES(pline->phBTLine) = &pline->hBrktFaxRes;



	int nCallState;
	char szCallStateStr[128];
	char szCallStateErrMsg[128];
	memset(szCallStateStr, 0x00, sizeof(szCallStateStr));
	memset(szCallStateErrMsg, 0x00, sizeof(szCallStateErrMsg));
/*
	Brkt_GetCallState(pline->phBTLine, &nCallState, szCallStateStr, szCallStateErrMsg);
	printf( "\t Brkt_GetCallState() { nCallState=(%d), szCallStateStr=(%s), szCallStateErrMsg=(%s) } \n", nCallState, szCallStateStr, szCallStateErrMsg );
*/


	memset(szFaxHangup, 0x00, sizeof(szFaxHangup));

	int nWaitCallFlag;
	int nCurPage;

	
	// 수신 대기 루프 진입 전 정적 링 감지(RING_STATIC_ON) 1회 설정
	memset(szErrMsg, 0x00, sizeof(szErrMsg));
	nRet = Brkt_SetRingDetect(pline->phBTLine, pline->hBrktCCLow, &nBrktErrCode, szErrMsg, sizeof(szErrMsg));
	if(nRet < 0) {
		snprintf(str, sizeof(str), "Brkt_SetRingDetect() Err { nBrktErrCode=(%d), szErrMsg=(%s) }", nBrktErrCode, szErrMsg);
		printandlog(nCh, pszFuncName, BRKT_FAX_APIERR, str);
		SleepMs(1000);
		return;
	}

	struct OutFaxJob stSockJob;
	memset(&stSockJob, 0, sizeof(stSockJob));
	int bIsSocketJob = 0;

	nWaitCallFlag = 0;
	for(;;)
	{
		if(g_interrupted == YES) { return; }

		Brkt_GetCallState(pline->phBTLine, pline->hBrktCCLow, &nCallState, szCallStateStr, sizeof(szCallStateStr), szCallStateErrMsg, sizeof(szCallStateErrMsg));
		if(nCallState == BST_IDLE || nCallState == BST_WAIT_FOR_CALL ) {
			// 1. 비동기 TCP 소켓 발신 큐 우선 확인
			if (FaxSock_PopJob(&stSockJob)) {
				bIsSocketJob = 1;
				pline->nMakecallActive = YES;
				snprintf(str, sizeof(str), "Popped socket job { fax_id=(%s), callee=(%s), start_page=(%d) }",
					stSockJob.szFaxId, stSockJob.szCalleeNum, stSockJob.nStartPage);
				printandlog(nCh, pszFuncName, USER_INFO, str);
			}
			else {
				// 2. 기존 TestData.cfg [MAKECALL] FLAG 호환 확인
				pthread_mutex_lock(&g_csForOutDial);
				
				nRet = GetPrivateProfileInt("MAKECALL", "FLAG", 0, g_pszDir);
				if(nRet) {
					bIsSocketJob = 0;
					pline->nMakecallActive = YES;
					nRet--;
					char szReminFaxCnt[16]; // 발신 대기중인 콜
					memset(szReminFaxCnt, 0x00, sizeof(szReminFaxCnt));
					snprintf(szReminFaxCnt, sizeof(szReminFaxCnt), "%d", nRet);
					WritePrivateProfileString("MAKECALL", "FLAG", szReminFaxCnt, g_pszDir);

					snprintf(str, sizeof(str), "szReminFaxCnt=(%s)", szReminFaxCnt);
					printandlog(nCh, pszFuncName, USER_INFO, str);
				}
				pthread_mutex_unlock(&g_csForOutDial);
			}
		}

		if(pline->nMakecallActive == YES) {
			pline->nMakecallActive = NO;

			// 발신 전환 직전 정적 링 감지 해제 및 착신 충돌(Glare) 재확인
			memset(szErrMsg, 0x00, sizeof(szErrMsg));
			if (Brkt_ClearRingDetect(pline->phBTLine, pline->hBrktCCLow, &nBrktErrCode, szErrMsg, sizeof(szErrMsg)) < 0) {
				snprintf(str, sizeof(str), "Brkt_ClearRingDetect() Warn { nBrktErrCode=(%d), szErrMsg=(%s) }", nBrktErrCode, szErrMsg);
				printandlog(nCh, pszFuncName, BRKT_SIP_MISC, str);
			}

			Brkt_GetCallState(pline->phBTLine, pline->hBrktCCLow, &nCallState, szCallStateStr, sizeof(szCallStateStr), szCallStateErrMsg, sizeof(szCallStateErrMsg));
			if (nCallState == BST_CALL_DETECTED) { // Inbound호가 존재
				snprintf(str, sizeof(str), "Glare detected before outbound dial (state=%s) -> prioritize inbound & requeue", szCallStateStr);
				printandlog(nCh, pszFuncName, BRKT_SIP_MISC, str);
				if (bIsSocketJob) {
					FaxSock_RequeueJob(&stSockJob);
					bIsSocketJob = 0;
				} else {
					RestoreMakeCallFlag(nCh, pszFuncName);
				}
				// 수신 호 CANCEL 등으로 타임아웃 복귀하더라도 정적 링 감지가 꺼지지 않도록 재설정
				memset(szErrMsg, 0x00, sizeof(szErrMsg));
				Brkt_SetRingDetect(pline->phBTLine, pline->hBrktCCLow, &nBrktErrCode, szErrMsg, sizeof(szErrMsg));
				// 아래 Brkt_WaitCall()에서 수신 호를 즉시 처리한다.
			}
			else {
				nThisCallType = FAX_DIR_OUT;
				printandlog(nCh, pszFuncName, USER_INFO, "Fax_Dir_Out");
				break;
			}
		}
			
		
		nRet = Brkt_WaitCall(pline->phBTLine, pline->hBrktCCLow, nWaitRingTimeOut, szAni, szDnis, szSipCallId, szErrMsg, sizeof(szErrMsg));
		if(nRet == WAITCALL_TIMEOUT)  {
			wait_time = time(NULL);
			snprintf(str, sizeof(str), "Brkt_WaitCall() { WAITCALL_TIMEOUT=(%dms) }", nWaitRingTimeOut);
			continue;
		}
		else if (nRet == WAITCALL_UNEXPECTED || nRet == WAITCALL_ERR) {
			snprintf(str, sizeof(str), "Brkt_WaitCall() { szErrMsg=(%s) }", szErrMsg);
			printandlog(nCh, pszFuncName, BRKT_FAX_APIERR, str);
			return;
		}
		nThisCallType = FAX_DIR_IN;
		printandlog(nCh, pszFuncName, USER_INFO, "Fax_Dir_In");
		break;	
	}

	if(nThisCallType == FAX_DIR_OUT) {
		time_t tCallStart = time(NULL);
		struct OutFaxResult stSockRes;
		memset(&stSockRes, 0, sizeof(stSockRes));
		int bCallCollision = 0;

		nStartPageForSend = 1;  // 멀티페이지 경우 시작페이지 설정
		nSentPageCnt = 0;	// 송신완료된것까지의 page
		nEcmUseYN = USE_ECM_CFG_DEFALUT; // USE_ECM_CFG_DEFALUT, USE_ECM_YES, USE_ECM_NO

		GetPrivateProfileString("INFO", "MyFaxNum", pszMyTelNum, szMyFaxNum, MAX_SIZE_128, g_pszDir);
		GetPrivateProfileString("INFO", "LocalFaxId", pszLocalId, szLocalId, MAX_SIZE_128, g_pszDir);
		GetPrivateProfileString("INFO", "DestNum", pszDestNum, szDestNum, MAX_SIZE_128, g_pszDir);
		GetPrivateProfileString("INFO", "OutTiffName", pszTiffName, szTiffName, MAX_SIZE_128, g_pszDir);

		if (bIsSocketJob) {
			safe_strcpy(stSockRes.szFaxId, sizeof(stSockRes.szFaxId), stSockJob.szFaxId);
			stSockRes.nChannel     = nCh + 1;
			stSockRes.nResult      = SENDFAX_ERROR;
			stSockRes.nAttempt     = stSockJob.nRetryCount + 1;
			stSockRes.nMaxAttempts = FaxSock_GetMaxAttempts();

			// 발신자 번호에 '@로컬IP'가 없으면 실행 인자(g_szLocalIp) 또는 TestData.cfg의 기본 로컬IP를 결합
			if (strchr(stSockJob.szCallerNum, '@') != NULL) {
				safe_strcpy(szMyFaxNum, sizeof(szMyFaxNum), stSockJob.szCallerNum);
			} else {
				const char* pAt = strchr(szMyFaxNum, '@');
				char szLocalHost[64];
				if (g_bLocalIpFromArg) {
					safe_strcpy(szLocalHost, sizeof(szLocalHost), g_szLocalIp);
				} else {
					safe_strcpy(szLocalHost, sizeof(szLocalHost), (pAt && *(pAt + 1)) ? (pAt + 1) : g_szLocalIp);
				}
				snprintf(szMyFaxNum, sizeof(szMyFaxNum), "%s@%s", stSockJob.szCallerNum, szLocalHost);
			}

			safe_strcpy(szDestNum, sizeof(szDestNum), stSockJob.szCalleeNum);
			safe_strcpy(szTiffName, sizeof(szTiffName), stSockJob.szTiffFile);
			safe_strcpy(stSockRes.szTiffFile, sizeof(stSockRes.szTiffFile), stSockJob.szTiffFile);
			nStartPageForSend = (stSockJob.nStartPage >= 1) ? stSockJob.nStartPage : 1;
		}
		else if (g_bLocalIpFromArg) {
			// TestData.cfg 발신 시에도 실행 인자 로컬 IP가 지정되었으면 @로컬IP를 덮어쓴다
			char szUserPart[MAX_SIZE_64];
			safe_strcpy(szUserPart, sizeof(szUserPart), szMyFaxNum);
			char* pAt = strchr(szUserPart, '@');
			if (pAt) { *pAt = '\0'; }
			snprintf(szMyFaxNum, sizeof(szMyFaxNum), "%s@%s", szUserPart, g_szLocalIp);
		}

		// 외부 발신 Prefix 적용 (@ 앞 번호 길이가 7자리 초과이고 OutPrefix가 설정된 경우)
		ApplyOutPrefix(nCh, szDestNum, sizeof(szDestNum));

		// DestNum에 '@GW_IP'가 없으면 [GATEWAYS] 중 살아있는(UP) GW를 라운드로빈으로 자동 선택
		if (strchr(szDestNum, '@') == NULL) {
			char szGwIp[64];
			int nGwPort = 5060;
			int nGwIdx = SelectActiveGateway(szGwIp, sizeof(szGwIp), &nGwPort);
			if (nGwIdx < 0) {
				snprintf(str, sizeof(str), "No active (UP) VoIP Gateway available for DestNum=(%s)", szDestNum);
				printandlog(nCh, pszFuncName, BRKT_SIP_APIERR, str);
				if (bIsSocketJob) {
					if (!FaxSock_ScheduleRetry(&stSockJob, -1, "No active VoIP Gateway")) {
						stSockRes.nErrCode = -10;
						safe_strcpy(stSockRes.szErrMsg, sizeof(stSockRes.szErrMsg), "No active (UP) VoIP Gateway available");
						stSockRes.nDurationSec = (int)(time(NULL) - tCallStart);
						FaxSock_CompleteJob(&stSockJob, &stSockRes);
					}
				}
				return;
			}

			char szFullDest[MAX_SIZE_128];
			memset(szFullDest, 0x00, sizeof(szFullDest));
			
			if (nGwPort == 5060) {
				snprintf(szFullDest, sizeof(szFullDest), "%s@%s", szDestNum, szGwIp);
			} else {
				snprintf(szFullDest, sizeof(szFullDest), "%s@%s:%d", szDestNum, szGwIp, nGwPort);
			}
			safe_strcpy(szDestNum, sizeof(szDestNum), szFullDest);

			snprintf(str, sizeof(str), "Auto-selected Active GW[%d] -> szDestNum=(%s)", nGwIdx, szDestNum);
			printandlog(nCh, pszFuncName, USER_INFO, str);
		}

		snprintf(str, sizeof(str), "szMyFaxNum=(%s), szLocalId=(%s), szDestNum=(%s), szTiffName=(%s), startPage=(%d) }",
			szMyFaxNum, szLocalId, szDestNum, szTiffName, nStartPageForSend);
		printandlog(nCh, pszFuncName, BRKT_FAX_MISC, str);

		memset(szRemoteFaxId, 0x00, sizeof(szRemoteFaxId));
		memset(szErrMsg, 0x00, sizeof(szErrMsg));

		nFaxRet = Process_OutBoundFax(pline, szTiffName, szMyFaxNum, szDestNum, szLocalId, nStartPageForSend, nEcmUseYN, szRemoteFaxId,
			bIsSocketJob ? &stSockRes : NULL, &bCallCollision);

		if (bIsSocketJob) {
			int nThisSent  = stSockRes.nSentPages;
			int nCumulSent = stSockJob.nSentPagesTotal + nThisSent;
			stSockRes.nSentPages = nCumulSent;

			int bScheduledRetry = 0;
			if (bCallCollision && FaxSock_RequeueJob(&stSockJob)) {
				snprintf(str, sizeof(str), "Socket job requeued on DIAL_CALL_COLLISION { fax_id=(%s), retry=(%d) }",
					stSockJob.szFaxId, stSockJob.nRetryCount + 1);
				printandlog(nCh, pszFuncName, BRKT_SIP_MISC, str);
				bScheduledRetry = 1;
			} else if (nFaxRet == SENDFAX_PARTIAL && nThisSent > 0 &&
				stSockRes.nTotalPages > 0 && (stSockJob.nStartPage + nThisSent) <= stSockRes.nTotalPages) {
				// 멀티페이지 일부 전송 성공 후 실패 -> 성공한 페이지 다음부터 재전송 예약
				struct OutFaxJob stResumeJob = stSockJob;
				stResumeJob.nStartPage      = stSockJob.nStartPage + nThisSent;
				stResumeJob.nSentPagesTotal = nCumulSent;
				char szResumeReason[256];
				snprintf(szResumeReason, sizeof(szResumeReason), "Partial %d/%dp sent -> resume from p.%d (%.140s)",
					nCumulSent, stSockRes.nTotalPages, stResumeJob.nStartPage,
					(stSockRes.szErrMsg[0] != '\0') ? stSockRes.szErrMsg : "SENDFAX_PARTIAL");
				if (FaxSock_ScheduleRetry(&stResumeJob, -1, szResumeReason)) {
					snprintf(str, sizeof(str), "Partial fax scheduled to resume from page %d/%d { fax_id=(%s), retry=(%d) }",
						stResumeJob.nStartPage, stSockRes.nTotalPages, stResumeJob.szFaxId, stResumeJob.nRetryCount + 1);
					printandlog(nCh, pszFuncName, BRKT_SIP_MISC, str);
					bScheduledRetry = 1;
				}
			} else if (nFaxRet == SENDFAX_ERROR && FaxSock_ScheduleRetry(&stSockJob, -1,
				(stSockRes.szErrMsg[0] != '\0') ? stSockRes.szErrMsg : "SENDFAX_ERROR")) {
				snprintf(str, sizeof(str), "Socket job scheduled for delayed retry { fax_id=(%s), next_retry=(%d) }",
					stSockJob.szFaxId, stSockJob.nRetryCount + 1);
				printandlog(nCh, pszFuncName, BRKT_SIP_MISC, str);
				bScheduledRetry = 1;
			}

			if (!bScheduledRetry) {
				stSockRes.nResult      = nFaxRet;
				stSockRes.nDurationSec = (int)(time(NULL) - tCallStart);
				Brkt_GetFaxResult(pline->phBTLine, &pline->hBrktFaxRes,
					&stSockRes.nEcm, stSockRes.szFormat, stSockRes.szSpeed,
					stSockRes.szMediaType, szCallStateStr);
				FaxSock_CompleteJob(&stSockJob, &stSockRes);
			}
		}
	}
	else {
		time_t tInStart = time(NULL);
		struct tm tmIn;
		localtime_r(&tInStart, &tmIn);
		struct InFaxResult stInRes;
		memset(&stInRes, 0, sizeof(stInRes));
		snprintf(stInRes.szFaxId, sizeof(stInRes.szFaxId), "%04d%02d%02d%02d%02d%02d_CH%02d",
			tmIn.tm_year + 1900, tmIn.tm_mon + 1, tmIn.tm_mday,
			tmIn.tm_hour, tmIn.tm_min, tmIn.tm_sec, nCh + 1);
		stInRes.nChannel = nCh + 1;
		safe_strcpy(stInRes.szCallerNum, sizeof(stInRes.szCallerNum), szAni);
		safe_strcpy(stInRes.szCalleeNum, sizeof(stInRes.szCalleeNum), szDnis);

		nFaxRet = Process_InBoundFax(pline, szDnis, szAni, &stInRes);

		stInRes.nResult      = nFaxRet;
		stInRes.nDurationSec = (int)(time(NULL) - tInStart);
		Brkt_GetFaxResult(pline->phBTLine, &pline->hBrktFaxRes,
			&stInRes.nEcm, stInRes.szFormat, stInRes.szSpeed,
			stInRes.szMediaType, szCallStateStr);
		FaxSock_NotifyInbound(&stInRes);
	}

	Process_BrktRessult(pline);
/*
	int nSucessPages = 0;
	Brkt_FaxPagesFree(&pline->hBrktFaxRes, &nSucessPages); // 반듯이 호출

	snprintf(str, sizeof(str), "Free Brkt_FaxPagesFree()");	// 팩스 Page정보응 free한다.
	printandlog(nCh, pszFuncName, BRKT_FAX_APICALL, str);
	
	if(nThisCallType == FAX_DIR_OUT) {
		snprintf(str, sizeof(str), "송신한 Pages { nSucessPages=(%d)", nSucessPages);	
		printandlog(nCh, pszFuncName, BRKT_FAX_MISC, str);
	}
	else {
		snprintf(str, sizeof(str), "수신한 Pages { nSucessPages=(%d)", nSucessPages);	
		printandlog(nCh, pszFuncName, BRKT_FAX_MISC, str);
	}
*/

	//sprintf ("회선 정리 시도");	

	nRet = Brkt_ProcessCallDropRelease(pline->phBTLine, pline->hBrktCCLow, &nBrktErrCode, szErrMsg, sizeof(szErrMsg));
	if(nRet < 0) {
		snprintf(str, sizeof(str), "Brkt_ProcessCallDropRelease() Err { nBrktErrCode=(%d), szErrMsg=(%s) }", nBrktErrCode, szErrMsg);	
		printandlog(nCh, pszFuncName, BRKT_FAX_APIERR, str);
	}
	else {
		snprintf(str, sizeof(str), "Brkt_ProcessCallDropRelease()");	
		printandlog(nCh, pszFuncName, BRKT_FAX_APICALL, str);
	}
}
    


void Process_BrktRessult(struct channel* pline)
{
	const char* pszFuncName = "Process_BrktRessult";

	if(!pline) {
		printf("Process_BrktRessult() !pline \n");
		return;
	}

	char str[MAX_STRING_SIZE];
	int nCh;

	nCh = pline->nIdx;


	int nLineState;
	char szLineState[128];
	memset(szLineState, 0x00, sizeof(szLineState));
	Brkt_GetLineState(pline->phBTLine, &nLineState, szLineState, sizeof(szLineState));

	snprintf(str, sizeof(str), "GetLineState: { nLineState=(%d : %s)", nLineState, szLineState);
	printandlog(nCh, pszFuncName, BRKT_FAX_APICALL, str);



	int nEcm;
	char szLineCode[32];
	char szSpeed[64];
	char szMediaType[64];
	char szFinalPhase[64];

	nEcm = 0;
	memset(szLineCode, 0x00, sizeof(szLineCode));
	memset(szSpeed, 0x00, sizeof(szSpeed));
	memset(szMediaType, 0x00, sizeof(szMediaType));
	memset(szFinalPhase, 0x00, sizeof(szFinalPhase));


	Brkt_GetFaxResult(pline->phBTLine, &pline->hBrktFaxRes, &nEcm, szLineCode, szSpeed, szMediaType, szFinalPhase);	
	snprintf(str, sizeof(str), "Brkt_GetFaxResult: { nEcm=(%d),  szLineCode=(%s), szSpeed=(%s), szMediaType=(%s), szFinalPhase=(%s) }", 
		nEcm, szLineCode, szSpeed, szMediaType, szFinalPhase);
	printandlog(nCh, pszFuncName, BRKT_FAX_APICALL, str);
}


/****************************************************************
*        NAME 		: void CbIpGwNotify()
* DESCRIPTION 	    : MediaGW상태를 알려주는 CallBack Func(SR140에 MediaGW에 Options를 보낸후 결과에 변경이 발생할 경우 자동 호출됨)
*       INPUT 	    : BTLINE* phBrktAudoioCodesGWBTLine : gw상태 조회를 위한 라인 디바이스(BfvSessionAttach()로 생성)
*					  unsigned int nNotifyType : SR140에 MediaGW에 Options를 보낸후 결과에 변경이 발생된 이벤트 type(여기서는 항상 IP_CC_NOTIFY_GATEWAY_STATUS_DEF)
*                     struct args_ipcallcontrol_notify* phBrktIpccNotify :  이벤트 내용				  
*      OUTPUT       : 
*     RETURNS 		: None
*    CAUTIONS 		: BRKT SR140
*	   EDITOR 		: CGLEE
* MODIFY DATE 	    : 2024.03.11
****************************************************************/
void CbIpGwNotify(BTLINE* phBrktAudoioCodesGWBTLine, unsigned int nNotifyType, struct args_ipcallcontrol_notify* phBrktIpccNotify)
{
	const char* pszFuncName = "CbIpGwNotify";

	char str[MAX_STRING_SIZE];

	if(!phBrktAudoioCodesGWBTLine) { return; }
	if(!phBrktIpccNotify) { return; }

	int nCntOfGW = 0;

	snprintf(str, sizeof(str), "State of MediaGw is changed -  { nNotifyType=(%d) }", nNotifyType);
	printandlog(SIP_GW_DEVICE, pszFuncName, BRKT_FAX_APICALL, str);

//#define IP_CC_GATEWAY_STATUS_DOWN_DEF           0x00
//#define IP_CC_GATEWAY_STATUS_UP_DEF             0x01

	if (nNotifyType == IP_CC_NOTIFY_GATEWAY_STATUS_DEF) {

		for (nCntOfGW=0; nCntOfGW < BT_MAX_GATEWAYS; nCntOfGW++)
		{
			snprintf(str, sizeof(str), "Gateway[%d] { Status=(%d), Sip Response=(%d) Status Desc=(%s)}",
				nCntOfGW,
				phBrktIpccNotify->gateway_status[nCntOfGW].status, phBrktIpccNotify->gateway_status[nCntOfGW].response, Brkt_PrintMediaGwState(phBrktIpccNotify->gateway_status[nCntOfGW].status));
			printandlog(SIP_GW_DEVICE, pszFuncName, BRKT_FAX_APICALL, str);
		}
	}
}








void CbIncomingCommand(BTLINE* phBTLine, struct args_packet* phPacketArgs)
{
	
}








// Bri or Qsig 용
void process_aoc(BTLINE *lp)
{
    AOC_INFO *aoc = LINE_AOC_INFO(lp);
        
    if (aoc == NULL || aoc->status == BT_AOC_UNAVAILABLE)
        printf("Charge information unavailable.\n");
    else if (aoc->status == BT_AOC_FREE)
        printf("Charge information: FREE.\n");
    else if (aoc->status == BT_AOC_UNITS)
        printf("Charge information: Unit type %d, value %ld\n",
               aoc->charge_info,aoc->charge);
    else if (aoc->status == BT_AOC_CURRENCY)
    {
        static const char *currency_names[] = {
            "1/1000","1/100","1/10","1","10","100","1000" };
#define NUM_CURRENCIES (sizeof(currency_names) / sizeof(*currency_names))
        const char *cur_name;
            
        cur_name = (0 <= aoc->charge_info &&
                    aoc->charge_info < (int)NUM_CURRENCIES) ?
            currency_names[aoc->charge_info] :
            "Invalid currency";
        printf("Charge information: Currency multiplier %s (%d), value %ld\n",
               cur_name,aoc->charge_info,aoc->charge);
    }
    else
        printf("Charge information: Bad status value %d\n",
               aoc->status);
}






/****************************************************************
*        NAME 		: int SendFax()
* DESCRIPTION 	    : out 호가 연결된 후 팩스를 전송한다.
*       INPUT 	    : BTLINE *lp : 라인 디바이스
*					  char* pszTifImgName : 전체 경로 발송문서
*                     int fEcmYN - ecm 사용 여부(Yes: =1, No: -1, No effect : 0 )
*					  char* pszLocalId : 내 팩스 id
*					  int nStartPageForSend : 멀티 페이지 경우 발송 시작 페이지					  
*      OUTPUT       : char* pszRemoteFaxId : 수신측 팩스 id
*					  int* pnSentPages : 송신된 page수
*     RETURNS 		: -1 : 실패, 0 : 성공, 1: 부분 성공
*    CAUTIONS 		: BRKT SR140
*	   EDITOR 		: CGLEE
* MODIFY DATE 	    : 2024.01.26
****************************************************************/
int SendFax( struct channel* pline, char* pszTifImgName, int fEcmYN, char* pszLocalId, int nStartPageForSend, char* pszRemoteFaxId, const int nRemoteFaxIdLen, int* pnSentPages, char* pszOutErrMsg, const int nOutErrMsgLen, char* pszOutHangup, const int nOutHangupLen)
{
	const char* pszFuncName = "SendFax";

	char str[MAX_STRING_SIZE];
	
	TFILE* phFile;
	BTERR bterr;


	char szHeader[128];	
	char szErrMsg[256];
	char szFaxHangup[MAX_SIZE_256];

	int nFaxDir; // 1 = dir out, 0 : dir in

	int nPageCntOfTiff;
	int nSentFaxPagesCnt; // 발송에 성공한 page cnt
	int nCurPage;

	int nBrktErrCode;

	int nRet;
	
	if(!pline || !pszTifImgName || !pszLocalId || !pszRemoteFaxId || nRemoteFaxIdLen <= 0 || !pnSentPages) {
		return(SENDFAX_ERROR);
	}
	int nCh = pline->nIdx;

	nFaxDir = 1;

	// 발송할 tiff의 총 page를 구한다.
	memset(szErrMsg, 0x00, sizeof(szErrMsg));
	nPageCntOfTiff = Brkt_GetPageCntOfTiff(pszTifImgName, szErrMsg, sizeof(szErrMsg));
	if(nPageCntOfTiff <=0 ) {
		snprintf(str, sizeof(str), "GetPageCntOfTiff(%s) { szErrMsg=(%s) }", pszTifImgName, szErrMsg);
		printandlog(nCh, pszFuncName, BRKT_FAX_APIERR, str);
		if (pszOutErrMsg && nOutErrMsgLen > 0) { safe_strcpy(pszOutErrMsg, (size_t)nOutErrMsgLen, szErrMsg); }
		return(SENDFAX_ERROR);
	}
	snprintf(str, sizeof(str), "Brkt_GetPageCntOfTiff() { nPageCntOfTiff=(%d), pszTifImgName=(%s) }", nPageCntOfTiff, pszTifImgName );
	printandlog(nCh, pszFuncName, BRKT_FAX_APICALL, str);

	// 발송을 위해 tiff를 open한다.
	memset(szErrMsg, 0x00, sizeof(szErrMsg));
	phFile = Brkt_OpenTiff(pline->hBrktTif, pszTifImgName, FILE_OPEN_READ, szErrMsg, sizeof(szErrMsg));
	if(!phFile) {
		snprintf(str, sizeof(str), "Brkt_OpenTiff(%s) { szErrMsg=(%s) }", pszTifImgName, szErrMsg);
		printandlog(nCh, pszFuncName, BRKT_FAX_APIERR, str);
		if (pszOutErrMsg && nOutErrMsgLen > 0) { safe_strcpy(pszOutErrMsg, (size_t)nOutErrMsgLen, szErrMsg); }
		return(SENDFAX_ERROR);
	}
	snprintf(str, sizeof(str), "Brkt_OpenTiff() { pszTifImgName=(%s), phFile=(%p) }", pszTifImgName, (void*)phFile );
	printandlog(nCh, pszFuncName, BRKT_FAX_APICALL, str);

	memset(szErrMsg, 0x00, sizeof(szErrMsg));
	memset(szFaxHangup, 0x00, sizeof(szFaxHangup));
	
	// Header를 설정한다. 
	snprintf(szHeader, sizeof(szHeader), "%s :  %%y-%%m-%%d %%H:%%M, page %%P", pszLocalId);
	
	BT_ZERO(pline->hBrktFax);
	nRet = Brkt_FaxBeginSendTiff(pline->phBTLine, 
		&pline->hBrktFax, 
		&pline->hBrktTif, 
		phFile, 
		pszLocalId, 
		szHeader, 
		fEcmYN, 
		nStartPageForSend, 
		nPageCntOfTiff, 
		pszRemoteFaxId, 
		nRemoteFaxIdLen,
		szFaxHangup,
		sizeof(szFaxHangup),
		&nBrktErrCode, 
		szErrMsg, 
		sizeof(szErrMsg));
	if(nRet < 0) {
		snprintf(str, sizeof(str), "Brkt_FaxBeginSendTiff() { nBrktErrCode=(%d),  szErrMsg=(%s), szFaxHangup=(%s) }", nBrktErrCode, szErrMsg, szFaxHangup);
		printandlog(nCh, pszFuncName, BRKT_FAX_APIERR, str);
		if (pszOutErrMsg && nOutErrMsgLen > 0) { safe_strcpy(pszOutErrMsg, (size_t)nOutErrMsgLen, szErrMsg); }
		if (pszOutHangup && nOutHangupLen > 0) { safe_strcpy(pszOutHangup, (size_t)nOutHangupLen, szFaxHangup); }

		if(phFile) {
			snprintf(str, sizeof(str), "Brkt_TiffFileClose() { phFile=(%p)}", (void*)phFile);
			printandlog(nCh, pszFuncName, BRKT_FAX_APICALL, str);

			Brkt_TiffFileClose(pline->hBrktTif, phFile);
			phFile = NULL;
		}
		return(SENDFAX_ERROR);
	}
	snprintf(str, sizeof(str), "Brkt_FaxBeginSendTiff() { pszLocalId=(%s), szHeader=(%s), nStartPageForSend=(%d), nPageCntOfTiff=(%d), pszRemoteFaxId=(%s) }", 
		pszLocalId, szHeader, nStartPageForSend, nPageCntOfTiff, pszRemoteFaxId );
	printandlog(nCh, pszFuncName, BRKT_FAX_APICALL, str);


	int nSignalRate;
	int nResolution;
	int nEcm;
	int nWidth;
	int nEncoding;

	dis_dtc_info* pDISInfo = LINE_DIS_DTC(pline->phBTLine);
	Brkt_GetDISData(pDISInfo, &nSignalRate, &nResolution, &nEcm, &nWidth, &nEncoding);
	snprintf(str, sizeof(str), "Brkt_GetDISData() {  nSignalRate=(%d : %s), nResolution=(%d : %s), nEcm=(%d : %s), nWidth=(%d : %s), nEncoding=(%d : %s) }", 
		nSignalRate, Brkt_PrintDisBitRate(nSignalRate), 
		nResolution, Brkt_PrintDisDcsResolution(nResolution),  
		nEcm, Brkt_PrintDcsDisEcm(nEcm),
		nWidth, Brkt_PrintDisDcsWidth(nWidth), 
		nEncoding, Brkt_PrintDisDcsEncode(nEncoding));
	printandlog(nCh, pszFuncName, BRKT_FAX_APICALL, str);

	dcs_info* pDCSInfo = LINE_DCS(pline->phBTLine);
	Brkt_GetDCSData(pDCSInfo, &nSignalRate, &nResolution, &nEcm, &nWidth, &nEncoding);
	snprintf(str, sizeof(str), "Brkt_GetDCSData() {  nSignalRate=(%d : %s), nResolution=(%d : %s), nEcm=(%d : %s), nWidth=(%d : %s), nEncoding=(%d : %s) }", 
		nSignalRate, Brkt_PrintDcsBitRate(nSignalRate), 
		nResolution, Brkt_PrintDisDcsResolution(nResolution),  
		nEcm, Brkt_PrintDcsDisEcm(nEcm),
		nWidth, Brkt_PrintDisDcsWidth(nWidth), 
		nEncoding, Brkt_PrintDisDcsEncode(nEncoding));
	printandlog(nCh, pszFuncName, BRKT_FAX_APICALL, str);

	
	memset(szErrMsg, 0x00, sizeof(szErrMsg));
	memset(szFaxHangup, 0x00, sizeof(szFaxHangup));

	snprintf(str, sizeof(str), "Brkt_SendFaxTiff() { pszLocalId=(%s), nStartPageForSend=(%d), nPageCntOfTiff=(%d)}", 
		pszLocalId, nStartPageForSend, nPageCntOfTiff );
	printandlog(nCh, pszFuncName, BRKT_FAX_APICALL, str);

	nRet = Brkt_SendFaxTiff(pline->phBTLine, 
		&pline->hBrktFax, 
		&pline->hBrktTif, 
		pszLocalId, 
		nStartPageForSend, 
		nPageCntOfTiff, 
		szFaxHangup, 
		sizeof(szFaxHangup),
		&nBrktErrCode, 
		szErrMsg, 
		sizeof(szErrMsg));
	if(nRet == SENDFAX_ERROR) {
		snprintf(str, sizeof(str), "Brkt_SendFaxTiff() { nBrktErrCode=(%d), szErrMsg=(%s), szFaxHangup=(%s) }", nBrktErrCode, szErrMsg, szFaxHangup);
		printandlog(nCh, pszFuncName, BRKT_FAX_APIERR, str);
		if (pszOutErrMsg && nOutErrMsgLen > 0) { safe_strcpy(pszOutErrMsg, (size_t)nOutErrMsgLen, szErrMsg); }
		if (pszOutHangup && nOutHangupLen > 0) { safe_strcpy(pszOutHangup, (size_t)nOutHangupLen, szFaxHangup); }
	}
	

	if(phFile) {
		snprintf(str, sizeof(str), "Brkt_TiffFileClose() { phFile=(%p) }", (void*)phFile);
		printandlog(nCh, pszFuncName, BRKT_FAX_APICALL, str);

		Brkt_TiffFileClose(pline->hBrktTif, phFile);
		phFile = NULL;
	}

	int nSentPages = 0;
	Brkt_FaxPagesFree(&pline->hBrktFaxRes, &nSentPages); // 반듯이 호출
	snprintf(str, sizeof(str), "Brkt_FaxPagesFree() { nSentPages=(%d) }", nSentPages);
	printandlog(nCh, pszFuncName, BRKT_FAX_APICALL, str);
	
	if(nRet == SENDFAX_ERROR) {
		if(nSentPages) {
			nRet = SENDFAX_PARTIAL;
		}
	}

	*pnSentPages = nSentPages;

	return (nRet);
}






/****************************************************************
*        NAME 		: int ReceiveFax()
* DESCRIPTION 	    : out 호가 연결된 후 팩스를 전송한다.
*       INPUT 	    : struct channel* pline : 라인 디바이스
*					  char* pszTifImgName : 전체 경로 발송문서
*                     int fEcmYN - ecm 사용 여부(Yes: >=1, No: -1, No effect : 0 )
*					  char* pszLocalId : 내 팩스 id
*					  int nStartPageForSend : 멀티 페이지 경우 발송 시작 페이지					  
*      OUTPUT       : char* pszRemoteFaxId : 수신측 팩스 id
*					  int* pnRcvdPageCnt : 수신이 성공한 페이지수( 부분 송신 포함)
*     RETURNS 		: -1 : 실패, 0 : 성공, 1: 부분 성공
*    CAUTIONS 		: BRKT SR140
*	   EDITOR 		: CGLEE
* MODIFY DATE 	    : 2024.01.26
****************************************************************/
int ReceiveFax( struct channel* pline, char* pszTifImgName, int fEcmYN, char* pszLocalId, char* pszRemoteFaxId, const int nRemoteFaxIdLen, int* pnRcvdPageCnt)
{
	//struct args_tiff hBrktTif;
	//struct args_fax hBrktFax;
	
	char* pszFuncName = "ReceiveFax";
	char str[MAX_STRING_SIZE];

	TFILE* phFile;
	BTERR bterr;

	char szErrMsg[256];
	char szFaxHangup[MAX_SIZE_256];

	int nFaxDir; // 1 = dir out, 0 : dir in


	int nRcvFaxPagesCnt; // 발송에 성공한 page cnt
	int nCurPage;

	int nBrktErrCode;

	int nRet;

	if(!pline || !pszTifImgName || !pszLocalId || !pszRemoteFaxId || nRemoteFaxIdLen <= 0 || !pnRcvdPageCnt) {
		return (RCVFAX_ERROR);
	}

	int nCh = pline->nIdx;

	// 발송을 위해 tiff를 open한다.
	memset(szErrMsg, 0x00, sizeof(szErrMsg));
	phFile = Brkt_OpenTiff(pline->hBrktTif, pszTifImgName, FILE_OPEN_WRITE, szErrMsg, sizeof(szErrMsg));
	if(!phFile) {
		snprintf(str, sizeof(str), "Brkt_OpenTiff(%s) { szErrMsg=(%s) }", pszTifImgName, szErrMsg);
		printandlog(nCh, pszFuncName, BRKT_FAX_APIERR, str);
		return(RCVFAX_ERROR);
	}
	snprintf(str, sizeof(str), "Brkt_OpenTiff() { pszTifImgName=(%s), phFile=(%p) }", pszTifImgName, (void*)phFile );
	printandlog(nCh, pszFuncName, BRKT_FAX_APICALL, str);

	
	BT_ZERO(pline->hBrktFax);
	nRet = Brkt_FaxBeginRcvTiff(pline->phBTLine, &pline->hBrktFax, phFile, pszLocalId, fEcmYN, pszRemoteFaxId, nRemoteFaxIdLen, szFaxHangup, sizeof(szFaxHangup), &nBrktErrCode, szErrMsg, sizeof(szErrMsg));
	if(nRet < 0) {
		snprintf(str, sizeof(str), "Brkt_FaxBeginRcvTiff() { nBrktErrCode=(%d),  szErrMsg=(%s), szFaxHangup=(%s) }", nBrktErrCode, szErrMsg, szFaxHangup);
		printandlog(nCh, pszFuncName, BRKT_FAX_APIERR, str);

		if(phFile) {
			snprintf(str, sizeof(str), "Brkt_TiffFileClose() { phFile=(%p)}", (void*)phFile);
			printandlog(nCh, pszFuncName, BRKT_FAX_APICALL, str);

			Brkt_TiffFileClose(pline->hBrktTif, phFile);
			phFile = NULL;
		}
		return(RCVFAX_ERROR);
	}
	snprintf(str, sizeof(str), "Brkt_FaxBeginRcvTiff() { pszLocalId=(%s), pszRemoteFaxId=(%s) }", pszLocalId,  pszRemoteFaxId );
	printandlog(nCh, pszFuncName, BRKT_FAX_APICALL, str);


	int nSignalRate;
	int nResolution;
	int nEcm;
	int nWidth;
	int nEncoding;
	dis_dtc_info* pDISInfo = LINE_DIS_DTC(pline->phBTLine);
	Brkt_GetDISData(pDISInfo, &nSignalRate, &nResolution, &nEcm, &nWidth, &nEncoding);
	snprintf(str, sizeof(str), "Brkt_GetDISData() {  nSignalRate=(%d : %s), nResolution=(%d : %s), nEcm=(%d : %s), nWidth=(%d : %s), nEncoding=(%d : %s) }", 
		nSignalRate, Brkt_PrintDisBitRate(nSignalRate), 
		nResolution, Brkt_PrintDisDcsResolution(nResolution),  
		nEcm, Brkt_PrintDcsDisEcm(nEcm),
		nWidth, Brkt_PrintDisDcsWidth(nWidth), 
		nEncoding, Brkt_PrintDisDcsEncode(nEncoding));
	printandlog(nCh, pszFuncName, BRKT_FAX_APICALL, str);

	dcs_info* pDCSInfo = LINE_DCS(pline->phBTLine);
	Brkt_GetDCSData(pDCSInfo, &nSignalRate, &nResolution, &nEcm, &nWidth, &nEncoding);
	snprintf(str, sizeof(str), "Brkt_GetDCSData() {  nSignalRate=(%d : %s), nResolution=(%d : %s), nEcm=(%d : %s), nWidth=(%d : %s), nEncoding=(%d : %s) }", 
		nSignalRate, Brkt_PrintDcsBitRate(nSignalRate), 
		nResolution, Brkt_PrintDisDcsResolution(nResolution),  
		nEcm, Brkt_PrintDcsDisEcm(nEcm),
		nWidth, Brkt_PrintDisDcsWidth(nWidth), 
		nEncoding, Brkt_PrintDisDcsEncode(nEncoding));
	printandlog(nCh, pszFuncName, BRKT_FAX_APICALL, str);


	memset(szErrMsg, 0x00, sizeof(szErrMsg));
	memset(szFaxHangup, 0x00, sizeof(szFaxHangup));

	snprintf(str, sizeof(str), "Brkt_RcvFaxTiff() { phFile=(%p) }", (void*)phFile);
	printandlog(nCh, pszFuncName, BRKT_FAX_APICALL, str);
	
	nRet = Brkt_RcvFaxTiff(pline->phBTLine, &pline->hBrktFax, phFile, szFaxHangup, sizeof(szFaxHangup), &nBrktErrCode, szErrMsg, sizeof(szErrMsg));
	if(nRet == RCVFAX_ERROR) {
		snprintf(str, sizeof(str), "Brkt_RcvFaxTiff() { nBrktErrCode=(%d), szErrMsg=(%s), szFaxHangup=(%s) }", nBrktErrCode, szErrMsg, szFaxHangup);
		printandlog(nCh, pszFuncName, BRKT_FAX_APIERR, str);
	}

	if(phFile) {
		snprintf(str, sizeof(str), "Brkt_TiffFileClose() { phFile=(%p)}", (void*)phFile);
		printandlog(nCh, pszFuncName, BRKT_FAX_APICALL, str);

		Brkt_TiffFileClose(pline->hBrktTif, phFile);
		phFile = NULL;
	}

	int nRcvdPages = 0;
	Brkt_FaxPagesFree(&pline->hBrktFaxRes, &nRcvdPages); // 반듯이 호출
	snprintf(str, sizeof(str), "Brkt_FaxPagesFree() { nRcvdPages=(%d) }", nRcvdPages);
	printandlog(nCh, pszFuncName, BRKT_FAX_APICALL, str);

	if(nRet == RCVFAX_ERROR) {		
		// err이지만 수신된 페이지가 있는 경우 : 부분 성공
		if(nRcvdPages) {
			nRet = RCVFAX_PARTIAL;
		}
	}

	*pnRcvdPageCnt = nRcvdPages;

	return (nRet);
}







char* PrintSignalingRate(int nSignalingRate)
{
	switch(nSignalingRate)
	{
		case 0 :  return("2400 bit/s  (V.27)");                
		case 1 :  return("4800 bit/s  (V.27)");
		case 2 :  return("7200 bit/s  (V.29)");
		case 3 :  return("9600 bit/s  (V.29)");
		case 4 :  return("7200 bit/s  (V.17)"); 
		case 5 :  return("9600 bit/s  (V.17)"); 
		case 6 :  return("12000 bit/s  (V.17)"); 
		case 7 :  return("14400 bit/s  (V.17)"); 
		case 8 :  return("12000 bit/s  (V.33)"); 
		case 9 :  return("14400 bit/s  (V.33)"); 
		case 10 :  return("2400 bit/s  (V.34)");
		case 11 :  return("4800 bit/s  (V.34)");
		case 12 :  return("7200 bit/s  (V.34)");  
		case 13 :  return("9600 bit/s  (V.34)"); 
		case 14 :  return("12000 bit/s  (V.34)");
		case 15 :  return("14400 bit/s  (V.34)");
		case 16 :  return("16800 bit/s  (V.34)");
		case 17 :  return("19200 bit/s  (V.34)");
		case 18 :  return("21600 bit/s  (V.34)");
		case 19 :  return("24000 bit/s  (V.34)");
		case 20 :  return("26400 bit/s  (V.34)");
		case 21 :  return("28800 bit/s  (V.34)");
		case 22 :  return("31200 bit/s  (V.34)");
		case 23 :  return("33600 bit/s  (V.34)");  
		default: return("Unknown");
	}
}











/****************************************************************
*        NAME 		: void Brkt_cbFaxSendingState(BTLINE* phBTLine, int	nStage, char* szOutStr)
* DESCRIPTION 	    : 페이지 전송상태를 체크하기위한 콜백함수
*       INPUT 	    : BTLINE* phBTLine : Device Handle	
*					  int	nStage : 페이지 전송 상태 ( 1 : 전송은 완료됐지만 MCF를 받기전 상태, 2 : MCF까지 완료된 상태)
*      OUTPUT       : char* szOutStr : cb함수내부에서 외부로 전달하는 버퍼 (여기서는 성공한 page수를 넘리도록 사용)
*     RETURNS 		: None
*    CAUTIONS 		: BRKT SR140
*	   EDITOR 		: CGLEE
* MODIFY DATE 	    : 2024.02,02
****************************************************************/
void Brkt_cbFaxSendingState(BTLINE* phBTLine, int nStage, char* szOutStr)
{
	if(!phBTLine) { 
		return;
	}

	char* pszFuncName = "Brkt_cbFaxSendingState";
	char str[MAX_STRING_SIZE];

	int nCh;
	nCh = LINE_UNIT_NUM(phBTLine);

	if(nStage == 1) { // send eop
		snprintf(str, sizeof(str), "stage=%d, 전송중 page cnt=%d", nStage,  LINE_PAGE_CT(phBTLine));
		printandlog(nCh, pszFuncName, BRKT_FAX_EVENT, str);
	}
	else if(nStage == 2) { // rcv mcf
		snprintf(str, sizeof(str), "stage=%d, 전송 완료 page cnt =%d", nStage,  LINE_PAGE_CT(phBTLine));
		printandlog(nCh, pszFuncName, BRKT_FAX_EVENT, str);
		//sprintf(szOutStr, "%d", LINE_PAGE_CT(phBTLine));
	}
	else {
		snprintf(str, sizeof(str), "stage=%d", nStage);
		printandlog(nCh, pszFuncName, BRKT_FAX_EVENT, str);
	}
}



/****************************************************************
*        NAME 		: void Brkt_cbFaxReceivingState(BTLINE* phBTLine, int	nStage, char* szOutStr)
* DESCRIPTION 	    : 페이지 수신상태를 체크하기위한 콜백함수
*       INPUT 	    : BTLINE* phBTLine : Device Handle	
*					  int	nStage : 페이지 전송 상태 ( 1 : 전송은 완료됐지만 eop을 받았지만 mfc를 못받은 상태. 2 : MCF까지 완료된 상태)
*      OUTPUT       : char* szOutStr : cb함수내부에서 외부로 전달하는 버퍼 (여기서는 성공한 page수를 넘리도록 사용)
*     RETURNS 		: None
*    CAUTIONS 		: BRKT SR140
*	   EDITOR 		: CGLEE
* MODIFY DATE 	    : 2024.02,02
****************************************************************/
void Brkt_cbFaxReceivingState(BTLINE* phBTLine, int nStage, char* szOutStr)
{
	if(!phBTLine) { 
		return;
	}

	char* pszFuncName = "Brkt_cbFaxReceivingState";
	char str[MAX_STRING_SIZE];

	int nCh;
	nCh = LINE_UNIT_NUM(phBTLine);
	if(nStage == 1) { // send eop
		snprintf(str, sizeof(str), "stage=%d, 수신중 page cnt=%d",  nStage,  LINE_PAGE_CT(phBTLine));
		printandlog(nCh, pszFuncName, BRKT_FAX_EVENT, str);
	}
	else if(nStage == 2) { // rcv mcf
		snprintf(str, sizeof(str), "stage=%d, 수신 완료 page cnt =%d", nStage,  LINE_PAGE_CT(phBTLine));
		printandlog(nCh, pszFuncName, BRKT_FAX_EVENT, str);
		//sprintf(szOutStr, "%d", LINE_PAGE_CT(phBTLine));
	}
	else {
		snprintf(str, sizeof(str), "stage=%d", nStage);
		printandlog(nCh, pszFuncName, BRKT_FAX_EVENT, str);
	}
}


/****************************************************************
*        NAME 		: void Brkt_cbFaxPageState(BTLINE* phBTLine, int	nStage, char* szOutStr)
* DESCRIPTION 	    : 페이지 송/수신상태를 체크하기위한 콜백함수
*       INPUT 	    : BTLINE* phBTLine : Device Handle	
*					  int	nStage : 페이지 전송 상태 ( 1 : 전송은 완료됐지만 eop을 받았지만 mfc를 못받은 상태. 2 : MCF까지 완료된 상태)
*      OUTPUT       : char* szOutStr : cb함수내부에서 외부로 전달하는 버퍼 (여기서는 성공한 page수를 넘리도록 사용)
*     RETURNS 		: None
*    CAUTIONS 		: BRKT SR140
*	   EDITOR 		: CGLEE
* MODIFY DATE 	    : 2024.02,02
****************************************************************/
void Brkt_cbFaxPageState(BTLINE* phBTLine, int nStage, char* szOutStr)
{
	if(!phBTLine) { 
		return;
	}

	int nCh;
	nCh = LINE_UNIT_NUM(phBTLine);
	if(nStage == 1) { // send eop
		printf("[nCh = %03d] stage=%d, 송수신중 page cnt=%d \n", nCh, nStage,  LINE_PAGE_CT(phBTLine));
	}
	else if(nStage == 2) { // rcv mcf
		printf("[nCh = %03d] stage=%d, 송수신 완료 page cnt =%d \n", nCh, nStage,  LINE_PAGE_CT(phBTLine));
		if (szOutStr) snprintf(szOutStr, MAX_SIZE_128, "%d", LINE_PAGE_CT(phBTLine));
	}
	else {
		printf("[nCh = %03d] stage=%d\n", nCh, nStage);
	}
}






/****************************************************************
*        NAME 		: int Brkt_cbTiffPage(TFILE *phTiff, struct ifd_field* pIfd, char* pszArg)
* DESCRIPTION 	    : tiff의 전체 페이지를 구하기 위한 CallBack Function
*       INPUT 	    : TFILE *phTiff : 
*					  struct ifd_field* pIfd
*					  char* pszArg		  
*      OUTPUT       : None 
*     RETURNS 		: 0 : 계속 진행, 1 함수 종료
*    CAUTIONS 		: BRKT SR140
*	   EDITOR 		: CGLEE
* MODIFY DATE 	    : 2024.02,02
****************************************************************/
int Brkt_cbTiffPage1(TFILE *phTiff, struct ifd_field* pIfd, char* pszArg)
{
	if (pIfd == NULL)
		return(0);

	return(0);
}


/*
void processTh(void* pData)
{
	int nRet;

	BTLINE * phBTLine = (BTLINE *)pData;
	if(!phBTLine) { printf("processTh() !phBTLine \n"); return; }

	printf("processTh() { phBTLine=(0x%x) \n", phBTLine);

	char szErrMsg[MAX_SIZE_256];

	char* pszDir = "C:\\Brooktrout\\Test\\Makecall.cfg";
	WritePrivateProfileString("MAKECALL", "FLAG", "0", pszDir);

	int nCallState;
	char szCallStateStr[128];
	char szCallStateErrMsg[128];
	for(;;)
	{
		SleepMs(10000);

		memset(szCallStateStr, 0x00, sizeof(szCallStateStr));
		memset(szCallStateErrMsg, 0x00, sizeof(szCallStateErrMsg));
		Brkt_GetCallState(phBTLine, &nCallState, szCallStateStr, szCallStateErrMsg);
		if(nCallState == BST_IDLE || nCallState == BST_WAIT_FOR_CALL ) {
			nRet = GetPrivateProfileInt("MAKECALL", "FLAG", 0, pszDir);
			//printf( "\t GetPrivateProfileInt() { g_nMakecallActive=(%d) } \n", nRet );
			if(nRet) {
				g_nMakecallActive = nRet;
				WritePrivateProfileString("MAKECALL", "FLAG", "0", pszDir);
			}
		}
		else {
			printf( "\t Brkt_GetCallState() { nCallState=(%d), szCallStateStr=(%s), szCallStateErrMsg=(%s) } \n", nCallState, szCallStateStr, szCallStateErrMsg );
		}
	}
}
*/




int Process_OutBoundFax(struct channel* pline, 
	char* pszTiffName,
	char* pszMyTelNum, 
	char* pszDestNum,
	char* pszLocalId,
	int nStartPageForSend,
	int nEcmUseYN,
	char* pszRemoteFaxId,
	struct OutFaxResult* pOutRes,
	int* pbCallCollision)
{
	char* pszFuncName = "Process_OutBoundFax";

	char str[MAX_STRING_SIZE];

	int nRet;
	int nFaxRet;

	int nErrCode;
	char szErrMsg[MAX_SIZE_256];

	//char* pszMyTelNum = "028641234@192.168.0.87";
	//char* pszDestNum = "123123";
	
	int nBrktErrCode;
	int nLineState;
	int nCallState;
	int nWaitFaxConnectTimeOut;

	char szLineState[128];
	char szCallStateStr[128];
	char szCallStateErrMsg[128];
	char szRemoteFaxId[128];
	char szReturnByCallBack[128];
	char szFaxHangup[MAX_SIZE_256];
	char szCallpOther[128]; 

	int nIsdnCause;
	int nSipCause;

	int nSentPageCnt;

	int nCh;


	if(!pline || !pszTiffName || !pszMyTelNum || !pszDestNum || !pszLocalId) {
		return(SENDFAX_ERROR);
	}

	nCh = pline->nIdx;

	int fFaxTrasportProtocol = GetUserSetFaxTransport(nCh);
	int nWaitAlertTimeOut = 30;
	memset(szErrMsg, 0x00, sizeof(szErrMsg));
	nRet = Brkt_FaxMakeCall(pline->phBTLine, pline->hBrktCCLow, fFaxTrasportProtocol, pszMyTelNum, pszDestNum, nWaitAlertTimeOut, &nIsdnCause, &nSipCause, &nBrktErrCode, szErrMsg, sizeof(szErrMsg));
	if(nRet < 0) {
		snprintf(str, sizeof(str), "Brkt_FaxMakeCall() { nBrktErrCode=(%d), szErrMsg=(%s) }", nBrktErrCode, szErrMsg );
		printandlog(nCh, pszFuncName, BRKT_SIP_APIERR, str);

		snprintf(str, sizeof(str), "\t { nIsdnCause=(%d : %s), nSipCause=(%d) }", nIsdnCause, Brkt_PrintPRICauseVaule(nIsdnCause),  nSipCause );
		printandlog(nCh, pszFuncName, BRKT_FAX_MISC, str);

		if (pOutRes) {
			pOutRes->nIsdnCause = nIsdnCause;
			pOutRes->nSipCause  = nSipCause;
			pOutRes->nErrCode   = nBrktErrCode;
			safe_strcpy(pOutRes->szErrMsg, sizeof(pOutRes->szErrMsg), szErrMsg);
		}

		if (nBrktErrCode == DIAL_CALL_COLLISION) {
			snprintf(str, sizeof(str), "Brkt_FaxMakeCall() DIAL_CALL_COLLISION (%d) detected", DIAL_CALL_COLLISION);
			printandlog(nCh, pszFuncName, BRKT_SIP_MISC, str);
			if (pbCallCollision) {
				*pbCallCollision = 1;
			}
			if (!pOutRes) {
				RestoreMakeCallFlag(nCh, pszFuncName);
			}
		}
		return(SENDFAX_ERROR);
	}
	snprintf(str, sizeof(str), "Brkt_FaxMakeCall() { pszMyTelNum=(%s), pszDestNum=(%s), nWaitAlertTimeOut=(%d) }", pszMyTelNum, pszDestNum, nWaitAlertTimeOut);
	printandlog(nCh, pszFuncName, BRKT_SIP_APICALL, str);

	memset(szCallStateStr, 0x00, sizeof(szCallStateStr));	
	memset(szCallStateErrMsg, 0x00, sizeof(szCallStateErrMsg));

	Brkt_GetCallState(pline->phBTLine, pline->hBrktCCLow, &nCallState, szCallStateStr, sizeof(szCallStateStr), szCallStateErrMsg, sizeof(szCallStateErrMsg));
	snprintf(str, sizeof(str),  "\t Brkt_GetCallState() { nCallState=(%d), szCallStateStr=(%s), szCallStateErrMsg=(%s) }", 
		nCallState, szCallStateStr, szCallStateErrMsg );
	printandlog(nCh, pszFuncName, BRKT_SIP_MISC, str);

	// BfvCallSetup 직후 바로 BfvCallWaitForComplete()로 200 OK 연결 대기
	nWaitFaxConnectTimeOut = 30;
	memset(szErrMsg, 0x00, sizeof(szErrMsg));
	nRet = Brkt_WaitFaxCallConnect(pline->phBTLine, pline->hBrktCCLow, nWaitFaxConnectTimeOut, &nBrktErrCode, szErrMsg, sizeof(szErrMsg));
	if(nRet == MAKECALL_ERR) {
		snprintf(str, sizeof(str), "Brkt_WaitFaxCallConnect() { nBrktErrCode=(%d), szErrMsg=(%s) }", nBrktErrCode, szErrMsg );
		printandlog(nCh, pszFuncName, BRKT_SIP_APIERR, str);
		if (pOutRes) {
			pOutRes->nErrCode = nBrktErrCode;
			safe_strcpy(pOutRes->szErrMsg, sizeof(pOutRes->szErrMsg), szErrMsg);
		}
		return(SENDFAX_ERROR);
	}

	if(nRet == MAKECALL_TIMEOUT) {
		snprintf(str, sizeof(str), "Brkt_WaitFaxCallConnect() { MAKECALL_TIMEOUT }" );
		printandlog(nCh, pszFuncName, BRKT_SIP_APIERR, str);
		if (pOutRes) {
			pOutRes->nErrCode = MAKECALL_TIMEOUT;
			safe_strcpy(pOutRes->szErrMsg, sizeof(pOutRes->szErrMsg), "MAKECALL_TIMEOUT");
		}
		return(SENDFAX_ERROR);
	}

	snprintf(str, sizeof(str), "Brkt_WaitFaxCallConnect() { Connected }");
	printandlog(nCh, pszFuncName, BRKT_FAX_APICALL, str);
	
/*
	nRet = Brkt_EnableCallP(pline->phBTLine, pline->hBrktTel);
	if(nRet < 0) {
		printandlog(nCh, pszFuncName, BRKT_FAX_APIERR, "Brkt_EnableCallP()");
	}
	else {
		printandlog(nCh, pszFuncName, BRKT_FAX_APICALL, "Brkt_EnableCallP()");
	}



	time_t timeCallPStart = 0;
	timeCallPStart = time(NULL);

	int nCallPTimeOut = 10;

	// 어떤 매체가 전화를 받았는지 분석.. Fax/사람/ans machine	
	for(;;) 
	{
		memset(szCallpOther, 0x00, sizeof(szCallpOther));
		nRet = Brkt_GetCallpLastData(pline->phBTLine, pline->hBrktTel, szCallpOther);
		
// 		if(nRet == CP_DATA_NO) {
// 			printandlog(nCh, pszFuncName, BRKT_FAX_APICALL, "Brkt_GetCallpLastData() No More CPDATA { CP_DATA_NO }");
// 			break;
// 		}
		

		if(nRet == CP_HUMAN) {
			printandlog(nCh, pszFuncName, BRKT_FAX_APICALL, "Brkt_GetCallpLastData() CallConnect But BfvDataCP { CS_HUMAN }");
			break;
		}
		
		if(nRet == CP_ANSM) {
			printandlog(nCh, pszFuncName, BRKT_FAX_APICALL, "Brkt_GetCallpLastData() CallConnect But BfvDataCP { CS_ANSWER  Machine }");
			break;
		}

		if(nRet == CP_FAX) {
			printandlog(nCh, pszFuncName, BRKT_FAX_APICALL, "Brkt_GetCallpLastData() CallConnect BfvDataCP { CP_FAX }");
			break;
		}

		if( (time(NULL) - timeCallPStart) <  nCallPTimeOut) { 
			continue; 
		}

		snprintf(str, sizeof(str), "Brkt_GetCallpLastData() CallConnect But BfvDataCP { nReT(%d), nCallPTimeOut=(%dSec), szCallpOther=(%s)..TimeOut occured ( }", nRet, nCallPTimeOut, szCallpOther); 
		printandlog(nCh, pszFuncName, BRKT_FAX_APICALL, str);
		break;
	}
	

		// 사람, Ans-machine 일지라도 팩스를 시도해 볼지 선택
		//return(-2);
	
	Brkt_DisableCallP(pline->phBTLine, pline->hBrktTel);
	printandlog(nCh, pszFuncName, BRKT_FAX_APICALL, "Brkt_DisableCallP()");
	
	// 	printf( "Brkt_DiableLoopCurrentDetect() : pri disconnect가 발생하더라도 팩스 timeout이 발생할때까지 끊아지지 않는다.\n" );
	// 	Brkt_DiableLoopCurrentDetect(pline->phBTLine, pline->hBrktTel);
*/	
	
	

	// Config/UserSetParm.cfg에서 T.30 파라미터 및 ECM 설정을 읽어 적용한다.
	if (nStartPageForSend < 1) {
		nStartPageForSend = 1;
	}
	nSentPageCnt = 0;       // 송신완료된것까지의 page
	nEcmUseYN = USE_ECM_CFG_DEFALUT;
	ApplyUserSetT30Params(pline, &nEcmUseYN);
	
	
	memset(szRemoteFaxId, 0x00, sizeof(szRemoteFaxId));
	memset(szReturnByCallBack, 0x00, sizeof(szReturnByCallBack));

	
	LINE_SET_PAGE_COMPLETE_FUNC(pline->phBTLine, Brkt_cbFaxSendingState, szReturnByCallBack);
	snprintf(str, sizeof(str), "Brkt_RegisterFaxPageFunc(Brkt_cbFaxSendingState)");
	printandlog(nCh, pszFuncName, BRKT_FAX_APICALL, str);


	snprintf(str, sizeof(str), "SendFax() { pszTiffName=(%s), nEcmUseYN=(%d), pszLocalId=(%s), nStartPageForSend=(%d) }", 
		pszTiffName, nEcmUseYN, pszLocalId, nStartPageForSend);
	printandlog(nCh, pszFuncName, BRKT_FAX_APICALL, str);
	
	int nSentPages = 0;
	int nTotalPages = Brkt_GetPageCntOfTiff(pszTiffName, szErrMsg, sizeof(szErrMsg));
	if (nTotalPages < 0) nTotalPages = 0;

	memset(szFaxHangup, 0x00, sizeof(szFaxHangup));
	memset(szErrMsg, 0x00, sizeof(szErrMsg));
	nRet = SendFax( pline, pszTiffName, nEcmUseYN, pszLocalId, nStartPageForSend, szRemoteFaxId, sizeof(szRemoteFaxId), &nSentPages, szErrMsg, sizeof(szErrMsg), szFaxHangup, sizeof(szFaxHangup));
	if (pOutRes) {
		pOutRes->nTotalPages = nTotalPages;
		pOutRes->nSentPages  = (nSentPages > 0) ? nSentPages : pline->hBrktFaxRes.number_of_pages;
		safe_strcpy(pOutRes->szRemoteId, sizeof(pOutRes->szRemoteId), szRemoteFaxId);
		if (nRet == SENDFAX_COMPLITE) {
			pOutRes->nErrCode = 0;
			safe_strcpy(pOutRes->szErrMsg, sizeof(pOutRes->szErrMsg), "OK");
		} else if (nRet == SENDFAX_PARTIAL) {
			pOutRes->nErrCode = 1;
			safe_strcpy(pOutRes->szT30Hangup, sizeof(pOutRes->szT30Hangup), szFaxHangup);
			safe_strcpy(pOutRes->szErrMsg, sizeof(pOutRes->szErrMsg), (szErrMsg[0] != '\0') ? szErrMsg : "SENDFAX_PARTIAL");
		} else {
			pOutRes->nErrCode = pline->hBrktFax.res.line_status;
			if (szFaxHangup[0] != '\0') {
				safe_strcpy(pOutRes->szT30Hangup, sizeof(pOutRes->szT30Hangup), szFaxHangup);
			} else if (pline->hBrktFax.res.line_status != 0) {
				safe_strcpy(pOutRes->szT30Hangup, sizeof(pOutRes->szT30Hangup),
					Brkt_GetT30HangupCode(pline->hBrktFax.res.line_status, FAX_DIR_OUT));
			}
			safe_strcpy(pOutRes->szErrMsg, sizeof(pOutRes->szErrMsg), (szErrMsg[0] != '\0') ? szErrMsg : "SENDFAX_ERROR");
		}
	}
	if(nRet == SENDFAX_ERROR) {
		snprintf(str, sizeof(str), "SendFax() { szRemoteFaxId=(%s) }", szRemoteFaxId);
		printandlog(nCh, pszFuncName, BRKT_FAX_APIERR, str);
	}
	else if(nRet == SENDFAX_PARTIAL) {
		snprintf(str, sizeof(str), "SendFax() SENDFAX_PARTIAL { nSentPages=(%d), szRemoteFaxId=(%s) }", nSentPages, szRemoteFaxId);
		printandlog(nCh, pszFuncName, BRKT_FAX_APIERR, str);
	}
	else {
		snprintf(str, sizeof(str), "SendFax()  { nSentPages=(%d), szRemoteFaxId=(%s) }", nSentPages, szRemoteFaxId);
		printandlog(nCh, pszFuncName, BRKT_FAX_APICALL, str);
	}
	
	return(nRet);
}




int Process_InBoundFax(struct channel * pline, char* pszDnis, char* pszANI, struct InFaxResult* pInRes)
{
	char* pszFuncName = "Process_InBoundFax";

	char str[MAX_STRING_SIZE];

	int nRet;

	char szErrMsg[MAX_SIZE_256];

	int nBrktErrCode;
	int nLineState;
	int nCallState;

	char szLineState[128];
	char szRemoteFaxId[128];
	char szReturnByCallBack[128];
	char szFaxHangup[MAX_SIZE_256];
	char szCallpOther[128]; 

	int nIsdnCause;
	int nSipCause;

	int nCh;

	if(!pline || !pszDnis || !pszANI) {
		return(RCVFAX_ERROR);
	}
	nCh = pline->nIdx;

	snprintf(str, sizeof(str), "Brkt_WaitCall() return { szAni=(%s), szDnis=(%s) }", pszANI, pszDnis);
	printandlog(nCh, pszFuncName, BRKT_FAX_MISC, str);

///////////////////////////////////////////////////////////
	// 이거는 인입호중 reject할 경우를 생각해서 넣은 코드임.
	if(strcmp(pszDnis, "12345") == 0) { 
		// 수신 거부 did이면  호 종료
		memset(szErrMsg, 0x00, sizeof(szErrMsg));
		nRet = Brkt_IncommingCallReject(pline->phBTLine, UNALOCATE_NUM, &nBrktErrCode, szErrMsg, sizeof(szErrMsg));
		if(nRet < 0) {
			snprintf(str, sizeof(str), "Brkt_IncommingCallReject() { nBrktErrCode=(%d),  cause= UNALOCATE_NUM }", nBrktErrCode);
			printandlog(nCh, pszFuncName, BRKT_SIP_APIERR, str);
		}
		else {
			snprintf(str, sizeof(str), "Brkt_IncommingCallReject() ");
			printandlog(nCh, pszFuncName, BRKT_SIP_APICALL, str);
		}
		if (pInRes) {
			pInRes->nErrCode = UNALOCATE_NUM;
			safe_strcpy(pInRes->szErrMsg, sizeof(pInRes->szErrMsg), "REJECTED_DID");
		}
		return(RCVFAX_ERROR);
	}
//////////////////////////////////////////////////////
	int fFaxTransportProtocol = GetUserSetFaxTransport(nCh);
	memset(szErrMsg, 0x00, sizeof(szErrMsg));

	snprintf(str, sizeof(str), "Brkt_AnswerCall() { fFaxTransportProtocol=(%d) }", fFaxTransportProtocol);
	printandlog(nCh, pszFuncName, BRKT_FAX_APICALL, str);
	nRet = Brkt_AnswerCall(pline->phBTLine, fFaxTransportProtocol, &nIsdnCause, &nSipCause, szErrMsg, sizeof(szErrMsg));
	if(nRet == ANSWERCALL_ERR) {
		snprintf(str, sizeof(str), "Brkt_AnswerCall() { szErrMsg=(%s) }", szErrMsg);
		printandlog(nCh, pszFuncName, BRKT_SIP_APIERR, str);
		if (pInRes) {
			pInRes->nIsdnCause = nIsdnCause;
			pInRes->nSipCause  = nSipCause;
			pInRes->nErrCode   = ANSWERCALL_ERR;
			safe_strcpy(pInRes->szErrMsg, sizeof(pInRes->szErrMsg), szErrMsg);
		}
		return(RCVFAX_ERROR);
	}
	snprintf(str, sizeof(str), "Brkt_AnswerCall() { Call Answered : call connected }");
	printandlog(nCh, pszFuncName, BRKT_SIP_APICALL, str);
	/*
	printf( "Brkt_DiableLoopCurrentDetect()\n" );
	Brkt_DiableLoopCurrentDetect(pline->phBTLine, pline->hBrktTel);
	*/

	memset(szReturnByCallBack, 0x00, sizeof(szReturnByCallBack));
	LINE_SET_PAGE_COMPLETE_FUNC(pline->phBTLine, Brkt_cbFaxReceivingState, szReturnByCallBack);
	snprintf(str, sizeof(str), "Brkt_RegisterFaxPageFunc(Brkt_cbFaxReceivingState)");
	printandlog(nCh, pszFuncName, BRKT_FAX_APICALL, str);

	//LINE_SET_INCOMING_CMD_FUNC(phBTLine, CbIncomingCommand);

	//char* pszRcvTiffName = "Brkt_Rcv.tif";
	char* pszLocalId = "VoiceCommIpFax";
	int nEcmUseYN = USE_ECM_CFG_DEFALUT; // USE_ECM_CFG_DEFALUT, USE_ECM_YES, USE_ECM_NO

	// Config/UserSetParm.cfg에서 T.30 파라미터 및 ECM 설정을 읽어 적용한다.
	ApplyUserSetT30Params(pline, &nEcmUseYN);
	
	int nRcvdPages;


	memset(szRemoteFaxId, 0x00, sizeof(szRemoteFaxId));




	struct timeval tv;
	struct tm tm_now;
	gettimeofday(&tv, NULL);
	localtime_r(&tv.tv_sec, &tm_now);

	char szCurTime[128];
	memset(szCurTime, 0x00, sizeof(szCurTime));
	snprintf(szCurTime, sizeof(szCurTime), "%04d%02d%02d%02d%02d%02d%03d",
		tm_now.tm_year + 1900, tm_now.tm_mon + 1, tm_now.tm_mday,
		tm_now.tm_hour, tm_now.tm_min, tm_now.tm_sec, (int)(tv.tv_usec / 1000));

	CreateDir(g_pszRcvFaxDir);
	char szRcvTiffName[256];
	memset(szRcvTiffName, 0x00, sizeof(szRcvTiffName));
	snprintf(szRcvTiffName, sizeof(szRcvTiffName), "%s/Brkt_Rcv_%03d_%s_%s_%s.tif",
		g_pszRcvFaxDir, nCh, pszDnis, pszANI, szCurTime);

	if (pInRes) {
		snprintf(pInRes->szFaxId, sizeof(pInRes->szFaxId), "%04d%02d%02d%02d%02d%02d_CH%02d",
			tm_now.tm_year + 1900, tm_now.tm_mon + 1, tm_now.tm_mday,
			tm_now.tm_hour, tm_now.tm_min, tm_now.tm_sec, nCh + 1);
		safe_strcpy(pInRes->szTiffFile, sizeof(pInRes->szTiffFile), szRcvTiffName);
	}

	int nRcvdPagesInit = 0;
	nRcvdPages = nRcvdPagesInit;
	memset(szFaxHangup, 0x00, sizeof(szFaxHangup));
	memset(szErrMsg, 0x00, sizeof(szErrMsg));
	nRet = ReceiveFax( pline, szRcvTiffName, nEcmUseYN, pszLocalId, szRemoteFaxId, sizeof(szRemoteFaxId), &nRcvdPages);
	if (pInRes) {
		pInRes->nRcvdPages = (nRcvdPages > 0) ? nRcvdPages : pline->hBrktFaxRes.number_of_pages;
		safe_strcpy(pInRes->szRemoteId, sizeof(pInRes->szRemoteId), szRemoteFaxId);
		if (nRet == RCVFAX_COMPLITE) {
			pInRes->nErrCode = 0;
			safe_strcpy(pInRes->szErrMsg, sizeof(pInRes->szErrMsg), "OK");
		} else if (nRet == RCVFAX_PARTIAL) {
			pInRes->nErrCode = 1;
			safe_strcpy(pInRes->szErrMsg, sizeof(pInRes->szErrMsg), "RCVFAX_PARTIAL");
		} else {
			pInRes->nErrCode = pline->hBrktFax.res.line_status;
			if (pline->hBrktFax.res.line_status != 0) {
				safe_strcpy(pInRes->szT30Hangup, sizeof(pInRes->szT30Hangup),
					Brkt_GetT30HangupCode(pline->hBrktFax.res.line_status, FAX_DIR_IN));
			}
			safe_strcpy(pInRes->szErrMsg, sizeof(pInRes->szErrMsg), "RCVFAX_ERROR");
		}
	}
	if(nRet == RCVFAX_ERROR) {
		snprintf(str, sizeof(str), "ReceiveFax() { szRemoteFaxId=(%s) }", szRemoteFaxId);
		printandlog(nCh, pszFuncName, BRKT_FAX_APIERR, str);
	}
	else if(nRet == RCVFAX_PARTIAL) {
		snprintf(str, sizeof(str), "ReceiveFax() RCVFAX_PARTIAL { nRcvdPages=(%d), szRemoteFaxId=(%s) }", nRcvdPages, szRemoteFaxId);
		printandlog(nCh, pszFuncName, BRKT_FAX_APIERR, str);
	}
	else {
		snprintf(str, sizeof(str), "ReceiveFax()  { nRcvdPages=(%d), szRemoteFaxId=(%s) }", nRcvdPages, szRemoteFaxId);
		printandlog(nCh, pszFuncName, BRKT_FAX_APICALL, str);
	}
	return(nRet);
}




void Process_CallPAnalysis(struct channel* pline)
{
	char* pszFuncName = "Process_CallPAnalysis";
	char szCallpOther[MAX_SIZE_128];
	char str[MAX_STRING_SIZE];
	
	time_t timeCallPStart = 0;
	timeCallPStart = time(NULL);

	int nRet;
	int nCh;
	int nCallPTimeOut = 10;

	if(!pline) { return; }

	nCh = pline->nIdx;

	nRet = Brkt_EnableCallP(pline->phBTLine, pline->hBrktTel);
	if(nRet < 0) {
		printandlog(nCh, pszFuncName, BRKT_FAX_APIERR, "Brkt_EnableCallP()");
		return;
	}
	else {
		printandlog(nCh, pszFuncName, BRKT_FAX_APICALL, "Brkt_EnableCallP()");
	}

	// 어떤 매체가 전화를 받았는지 분석.. Fax/사람/ans machine	
	for(;;) 
	{
		memset(szCallpOther, 0x00, sizeof(szCallpOther));
		nRet = Brkt_GetCallpLastData(pline->phBTLine, pline->hBrktTel, szCallpOther, sizeof(szCallpOther));
		/*
		if(nRet == CP_DATA_NO) {
			printandlog(nCh, pszFuncName, BRKT_FAX_APICALL, "Brkt_GetCallpLastData() No More CPDATA { CP_DATA_NO }");
			break;
		}
		*/

		if(nRet == CP_HUMAN) {
			printandlog(nCh, pszFuncName, BRKT_FAX_APICALL, "Brkt_GetCallpLastData() CallConnect But BfvDataCP { CS_HUMAN }");
			break;
		}
		
		if(nRet == CP_ANSM) {
			printandlog(nCh, pszFuncName, BRKT_FAX_APICALL, "Brkt_GetCallpLastData() CallConnect But BfvDataCP { CS_ANSWER  Machine }");
			break;
		}

		if(nRet == CP_FAX) {
			printandlog(nCh, pszFuncName, BRKT_FAX_APICALL, "Brkt_GetCallpLastData() CallConnect BfvDataCP { CP_FAX }");
			break;
		}

		if( (time(NULL) - timeCallPStart) <  nCallPTimeOut) { 
			continue; 
		}

		snprintf(str, sizeof(str), "Brkt_GetCallpLastData() CallConnect But BfvDataCP { nReT(%d), nCallPTimeOut=(%dSec), szCallpOther=(%s)..TimeOut occured ( }", nRet, nCallPTimeOut, szCallpOther); 
		printandlog(nCh, pszFuncName, BRKT_FAX_APICALL, str);
		break;
	}
	

		// 사람, Ans-machine 일지라도 팩스를 시도해 볼지 선택
		//return(-2);
	
	Brkt_DisableCallP(pline->phBTLine, pline->hBrktTel);
	printandlog(nCh, pszFuncName, BRKT_FAX_APICALL, "Brkt_DisableCallP()");

	return;
}


/********************************************************************************
 *		 NAME: printandlog ()
 * DESCRIPTION: prints on the screen and to the log file. 
 *				 Put time stamp to the log file. If the
 *				 message to be logged is specific to a device,
 *				 it is logged to the device specific log file.
 * 
 *		INPUT: index is the device index
 *				 log_type valid values are ERR, MISC, EVENT, GC_APICALL, GC_APIERR and GC_RESULT_INFO
 *				 msg_str message string to be printed
 *	 RETURNS: NA
 ********************************************************************************/

void printandlog(int index, const char * pszFuncName, int log_type, const char *msg_str)
{	
	struct tm			tm_now;
	struct timeval		tv;
	int					i;

      char                  szFuncName[MAX_SIZE_64];
	char					TimeStr[MAX_STRING_SIZE];			
	char					buffer[MAX_WRITE_BUFF_SIZE];			
	char					timestamp[MAX_STRING_SIZE];		
//	char					str[MAX_STRING_SIZE];
	char					gc_apierr[MAX_STRING_SIZE];		
	char					gc_result_info[MAX_STRING_SIZE]; 

	char					errmsg[200];
//	long					lasterr;
	char					lasterrmsg[100];

//	char					FileName[100];


	if (index != ALL_DEVICES && index != SIP_GW_DEVICE && (index < 0 || index >= nLicenseCh)) {
		return;
	}
	if (!pszFuncName) { pszFuncName = ""; }
	if (!msg_str) { msg_str = ""; }


	buffer[0] = '\0';
	gc_apierr[0] = gc_result_info[0] = timestamp[0] = '\0';

	memset(errmsg, 0x00, sizeof(errmsg));
	memset(lasterrmsg, 0x00, sizeof(lasterrmsg));


	timestamp[0] = '\0';

	TimeStr[0] = '\0';
	gettimeofday(&tv, NULL);
	localtime_r(&tv.tv_sec, &tm_now);

	if (log_type == NEW_EVENT) {
		safe_strcpy(timestamp, sizeof(timestamp), "\n");
	}

	if (log_type == USER_WITH_NULL ) {
		safe_strcpy(timestamp, sizeof(timestamp), "\n");
	}

	snprintf(TimeStr, MAX_STRING_SIZE - 1, "%02d:%02d:%02d.%03d ",
		tm_now.tm_hour,
		tm_now.tm_min,
		tm_now.tm_sec,
		(int)(tv.tv_usec / 1000));

	safe_strcat(timestamp, sizeof(timestamp), TimeStr);

      


	snprintf(szFuncName, MAX_SIZE_64-1, " [%-25.25s] ", pszFuncName);
	safe_strcat(buffer, sizeof(buffer), timestamp);
	safe_strcat(buffer, sizeof(buffer), szFuncName);


	switch(log_type)
	{
	
	case NEW_EVENT:
		safe_strcat(buffer, sizeof(buffer), " [NEW_EVENT       ]: ");
		break;

	case USER_WITH_NULL:
		// strcat(buffer, " [USER_INFO       ]: ");
		break;

	case USER_INFO:
		safe_strcat(buffer, sizeof(buffer), " [USER_INFO       ]: ");
		break;

      case USER_APICALL:
        safe_strcat(buffer, sizeof(buffer), " [USER_APICALL    ]: ");
        break;

	case BRKT_SIP_EVENT:
		safe_strcat(buffer, sizeof(buffer), " [BRKT_SIP_EVENT  ]: ");
		break;

	case BRKT_SIP_STATE:
		safe_strcat(buffer, sizeof(buffer), " [BRKT_SIP_STATE  ]: ");	
		break;

	case BRKT_SIP_MISC:
		safe_strcat(buffer, sizeof(buffer), " [BRKT_SIP_MISC   ]: ");
		break;

	case BRKT_SIP_APICALL:
		safe_strcat(buffer, sizeof(buffer), " [BRKT_SIP_APICALL]: ");
		break;

	case BRKT_SIP_APIERR:
		safe_strcat(buffer, sizeof(buffer), " [BRKT_SIP_APIERR ]: ");
		break;



	case BRKT_FAX_EVENT:
		safe_strcat(buffer, sizeof(buffer), " [BRKT_FAX_EVENT  ]: ");
		break;

	case BRKT_FAX_SUB:
		safe_strcat(buffer, sizeof(buffer), " [BRKT_FAX_SUB    ]: ");
		break;

	case BRKT_FAX_STATE:
		safe_strcat(buffer, sizeof(buffer), " [BRKT_FAX_STATE  ]: ");
		break;

	case BRKT_FAX_MISC:
		safe_strcat(buffer, sizeof(buffer), " [BRKT_FAX_MISC   ]: ");
		break;


	case BRKT_FAX_APICALL:
		safe_strcat(buffer, sizeof(buffer), " [BRKT_FAX_APICALL]: ");
		break;

	case BRKT_FAX_APIERR:
		safe_strcat(buffer, sizeof(buffer), " [BRKT_FAX_APIERR ]: ");
		break;


	default:
		safe_strcat(buffer, sizeof(buffer), " [UNEXPECTED TYPE ]: ");
		break;
	} 

	printf("[%03d] %s \n", index, msg_str);

	safe_strcat(buffer, sizeof(buffer), msg_str);

	

	if (index == ALL_DEVICES) {

		for (i = 0; i < nLicenseCh ; i++) {
			WriteLogFileAs(g_stPort[i].szFaxDevName, buffer);
		}
	}
	else if (index == SIP_GW_DEVICE) {
		WriteLogFileAs( "MediaGW", buffer);
	} 
	else  
	{
		WriteLogFileAs( g_stPort[index].szFaxDevName, buffer);
	}
}


//=========================================================================
//		  NAME : void WriteLogFileAs(char *msg_str)
// DESCRIPTION  :   로그를 기록한다.
//		 INPUT : char *msg_str   - 기록할 내용
//		OUTPUT : None
//	   RETURNS : None
//=========================================================================
void WriteLogFileAs(const char * pszMy_name, const char *pszMsg_str)
{
	FILE	*log_fp; // log 파일

	char	szTemp_filename[MAX_SIZE_1024];
	char	szLog_dir[MAX_SIZE_512];
	char	CurrentDirectory[MAX_PATH_SIZE];
	char	aDayTime[32] = {0x00};

	if (!pszMy_name || !pszMsg_str) {
		return;
	}

	struct timeval tv;
	struct tm tm_now;
	gettimeofday(&tv, NULL);
	localtime_r(&tv.tv_sec, &tm_now);

	memset(CurrentDirectory, 0x00, sizeof(CurrentDirectory));
	if (getcwd(CurrentDirectory, sizeof(CurrentDirectory) - 1) == NULL) {
		safe_strcpy(CurrentDirectory, sizeof(CurrentDirectory), ".");
	}

	snprintf(aDayTime, sizeof(aDayTime), "%04d%02d%02d",
		tm_now.tm_year + 1900, tm_now.tm_mon + 1, tm_now.tm_mday);
	snprintf(szLog_dir, sizeof(szLog_dir), "%s/Log/%s", CurrentDirectory, aDayTime);

	pthread_mutex_lock(&g_csForLog);
	CreateDir(szLog_dir);

	snprintf(szTemp_filename, sizeof(szTemp_filename), "%s/%s.log", szLog_dir, pszMy_name);

	if ((log_fp = fopen(szTemp_filename, "a+")) == NULL)
	{
		pthread_mutex_unlock(&g_csForLog);
		return;
	}

	fprintf(log_fp, "%s\n", pszMsg_str);
	fflush(log_fp);
	fclose(log_fp);
	pthread_mutex_unlock(&g_csForLog);

	return;
}



/****************************************************************
*			NAME: void CreateDir(char* Path)
*	 DESCRIPTION: 기존 디렉토리가 있을경우 안만들어지고 없으면 만든다. 부모디렉토리가 없어도 생성가능
*		   INPUT:  디렉토리를 만들 경로
*		  OUTOUT: None
*		 RETURNS: 
*	    CAUTIONS: None
****************************************************************/
void CreateDir(char* Path)
{
	char DirName[MAX_PATH_SIZE];
	char* p = Path;
	char* q = DirName;

	if (!Path || *Path == '\0') {
		return;
	}

	memset(DirName, 0x00, sizeof(DirName));
	while (*p && (size_t)(q - DirName) < sizeof(DirName) - 1)
	{
		if (('/' == *p) || ('\\' == *p))
		{
			if (q > DirName)
			{
				*q = '\0';
				mkdir(DirName, 0755);
			}
		}
		*q++ = (*p == '\\') ? '/' : *p;
		p++;
		*q = '\0';
	}
	if (DirName[0] != '\0') {
		mkdir(DirName, 0755);
	}
}

