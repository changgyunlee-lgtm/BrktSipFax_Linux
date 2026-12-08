#ifndef _BRKT_FAX_API_H_
#define  _BRKT_FAX_API_H_


#include "global_param.h"

// BTLINE * BT_ARGS(Brkt_OpenFaxDevice(unsigned int nIdx));
// int Brkt_ResetLineDev(BTLINE* phBTLine, char* pszErrMsg);
// void Brkt_GetCallState(BTLINE* phBTLine, int* pnCallState, char* pszCallStateName, char* pszErrMsg);
// int Brkt_WaitCall(BTLINE* phBTLine, int nWaitRingTimeOut, char* pszAni, char* pszDnis, char* pszSipCallId, char* pszErrMsg);
// int Brkt_FaxMakeCall(BTLINE* phBTLine, char* pszMyNum, char* pszDestNum, int nMakeCallTimeOut, int* pnIsdnCause, int* pnSipCause,  int* pnBrktErrCode,  char* pszErrMsg);
// int Brkt_WaitFaxCallConnect(BTLINE* phBTLine, int nWaitFaxConnectTimeOut, int* pnBrktErrCode, char* pszErrMsg);
// int Brkt_GetCallpLastData(BTLINE* phBTLine, char* pszCpOther );
// int Brkt_SetT30Param(BTLINE* phBTLine, int nModType, int nCompressType, int nTxGain, int nRxGain, char* pszErrMsg);
// int Brkt_SetRingDetect(BTLINE* phBTLine, int* pnBrktErrCode, char* pszErrMsg);
// void Brkt_CloseFaxDevice(BTLINE* phBTLine);
// TFILE*  Brkt_OpenTiff(char* pszTifImgName, int nReadOrWrite,  char* pszErrMsg);
// void Brkt_TiffFileClose(TFILE* pFile);
// int Brkt_ProcessCallDropRelease(BTLINE* pBTLine, int* pnBrktErrCode, char* pszErrMsg);
// 
BTLINE * Brkt_OpenFaxDevice(unsigned int nIdx, struct args_line_admin hBrktLineAdmin);
int Brkt_ResetLineDev(BTLINE* phBTLine, struct args_line_admin hBrktLineAdmin, char* pszErrMsg);
void Brkt_GetCallState(BTLINE* phBTLine, struct args_cc hBrktCCLow, int* pnCallState, char* pszCallStateName, char* pszErrMsg);
int Brkt_WaitCall(BTLINE* phBTLine, struct args_cc hBrktCCLow, int nWaitRingTimeOut, char* pszAni, char* pszDnis, char* pszSipCallId, char* pszErrMsg);
int Brkt_FaxMakeCall(BTLINE* phBTLine, struct args_cc hBrktCCLow, int fFaxTransportProtocol, char* pszMyNum, char* pszDestNum, int nMakeCallTimeOut, int* pnIsdnCause, int* pnSipCause,  int* pnBrktErrCode,  char* pszErrMsg);
int Brkt_WaitFaxCallConnect(BTLINE* phBTLine, struct args_cc hBrktCCLow, int nWaitFaxConnectTimeOut, int* pnBrktErrCode, char* pszErrMsg);
int Brkt_GetCallpLastData(BTLINE* phBTLine, struct args_telephone hBrktTel, char* pszCpOther );
int Brkt_SetRingDetect(BTLINE* phBTLine, struct args_cc hBrktCCLow, int* pnBrktErrCode, char* pszErrMsg);
int Brkt_ClearRingDetect(BTLINE* phBTLine, struct args_cc hBrktCCLow, int* pnBrktErrCode, char* pszErrMsg);
void Brkt_CloseFaxDevice(BTLINE* phBTLine, struct args_line_admin hBrktLineAdmin);
TFILE*  Brkt_OpenTiff(struct args_tiff hBrktTif, char* pszTifImgName, int nReadOrWrite,  char* pszErrMsg);
void Brkt_TiffFileClose(struct args_tiff hBrktTif, TFILE* pFile);
void Brkt_GetLineState(BTLINE* phBTLine, int* pnLineState, char* pszLineStateName);
void Brkt_FaxPagesFree(FAX_RES* pFaxRes, int* pnSuccessPages);
int Brkt_ProcessCallDropRelease(BTLINE* pBTLine, struct args_cc hBrktArgCCLow, int* pnBrktErrCode, char* pszErrMsg);
void Brkt_DiableLoopCurrentDetect(BTLINE* phBTLine, struct args_telephone hBrktTel);

int Brkt_EnableCallP(BTLINE* phBTLine, struct args_telephone hBrktTel);
void Brkt_DisableCallP(BTLINE* phBTLine, struct args_telephone hBrktTel);


int Brkt_IncommingCallReject(BTLINE* phBTLine, int nCause, int* pnBrktErrCode, char* pszErrMsg);


int Brkt_AnswerCall(BTLINE* phBTLine, int fFaxTransportProtocol ,int* pnIsdnCause,  int* pnSipCause,  char* pszErrMsg);

int Brkt_MonCallProgress(BTLINE* phBTLine, char *arg);
char* Brkt_GetCallProgressData(unsigned char cData);

char* Brkt_GetBchStateName(int nCallState);

int Brkt_FaxBeginSendTiff(BTLINE* phBTLine, 
struct args_fax* phBrktFax, 
struct args_tiff* phBrktTif,
	TFILE* phFile, 
	char* pszLocalId, 
	char* pszHeader,
	int fEcmYN,
	int nStartPageForSend, 
	int nPageCntOfTiff,
	char* pszRemoteFaxId,
	char* pszFaxHangup, 
	int* pnErrCoode,
	char* pszErrMsg);

int Brkt_SendFaxTiff(BTLINE* phBTLine, 
struct args_fax* phBrktFax, 
struct args_tiff* phBrktTif, 
	char* pszLocalId,
	int nStartPageForSend, 
	int nPageCntOfTiff,
	char* pszFaxHangup,
	int* pnBrktErrCoode,
	char* pszErrMsg);


int Brkt_FaxBeginRcvTiff(BTLINE* phBTLine, 
struct args_fax* phBrktFax, 
	TFILE* phFile, 
	char* pszLocalId,
	int fEcmYN,
	char* pszRemoteFaxId,
	char* pszFaxHangup, 
	int* pnBrktErrCoode,
	char* pszErrMsg);




int Brkt_RcvFaxTiff(BTLINE* phBTLine, 
struct args_fax* phBrktFax,
	TFILE* phFile,
	char* pszFaxHangup,
	int* pnBrktErrCoode,
	char* pszErrMsg);


// Tiff관련 함수


int Brkt_GetPageCntOfTiff(const char* pszTiffName, char* pszErrMsg);
int Brkt_cbTiffPage(TFILE *phTiff, struct ifd_field* pIfd, char* pszArg);


// fax 송수신
int Brkt_SetT30Param(BTLINE* phBTLine, struct args_fax_t30_params hBrktT30, int nModType, int nCompressType, int nTxGain, int nRxGain, char* pszErrMsg);
int Brkt_SetT30ParamEx(BTLINE* phBTLine, struct args_fax_t30_params hBrktT30,
	unsigned nBitRate, unsigned nModType, unsigned nCompressType,
	unsigned nScanTime, unsigned nIafBitRate, int nTxGain, int nRxGain, char* pszErrMsg);
//void Brkt_cbFaxSendingState(BTLINE* phBTLine, int	nStage, char* szOutStr);

//void Brkt_RegisterFaxPageFunc(BTLINE* phBTLine, char* pszReturn);
void Brkt_RegisterFaxPageFunc(BTLINE* phBTLine, void* pszFunc, char* pszReturn);
void Brkt_GetFaxResult(BTLINE *lp, FAX_RES *fres, int* pbEcmYN, char* pszFormat, char* pszSpeed, char* pszMediaType, char* pszFinalPhase);



void Brkt_GetDCSData(dcs_info* pDCSInfo, int* pnSignalRate, int* pnResolution, int* pnEcm, int* pnWidth, int* pnCoding);
void Brkt_GetDISData(dis_dtc_info* pDISInfo, int* pnSignalRate, int* pnResolution, int* pnEcm, int* pnWidth, int* pnCoding);

// util func
char* Brkt_GetT30HangupCode(int nLineStatusCode, int nDir);
char* Brkt_PrintPRICauseVaule(int causeVal);
char* Brkt_PrintConfirmValues(int nConf);

char* Brkt_PrintFaxMode(int nMode);
char* Brkt_PrintEncode(int nEncodeType);
char* Brkt_PrintDisDcsResolution(int nValue);
char* Brkt_PrintDisBitRate(int nValue);
char* Brkt_PrintDisDcsWidth(int nValue);
char* Brkt_PrintDisDcsEncode(int nValue);
char* Brkt_PrintDcsDisEcm(int nValue);
char* Brkt_PrintDcsBitRate(int nValue);
char* Brkt_PrintMediaGwState(const int nState);

#endif