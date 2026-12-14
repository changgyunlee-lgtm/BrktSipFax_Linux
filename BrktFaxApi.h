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
int Brkt_ResetLineDev(BTLINE* phBTLine, struct args_line_admin hBrktLineAdmin, char* pszErrMsg, const int nErrMsgLen);
void Brkt_GetCallState(BTLINE* phBTLine, struct args_cc hBrktCCLow, int* pnCallState, char* pszCallStateName, const int nCallStateNameLen, char* pszErrMsg, const int nErrMsgLen);
int Brkt_WaitCall(BTLINE* const phBTLine, struct args_cc hBrktCCLow, int nWaitRingTimeOut, char* pszAni, char* pszDnis, char* pszSipCallId, char* pszErrMsg, const int nErrMsgLen);
int Brkt_FaxMakeCall(BTLINE* phBTLine, struct args_cc hBrktCCLow, int fFaxTransportProtocol, char* pszMyNum, char* pszDestNum, int nMakeCallTimeOut, int* pnIsdnCause, int* pnSipCause,  int* pnBrktErrCode,  char* pszErrMsg, const int nErrMsgLen);
int Brkt_WaitFaxCallConnect(BTLINE* phBTLine, struct args_cc hBrktCCLow, int nWaitFaxConnectTimeOut, int* pnBrktErrCode, char* pszErrMsg, const int nErrMsgLen);
int Brkt_GetCallpLastData(BTLINE* const phBTLine, struct args_telephone hBrktTel, char* pszCpOther, const int nCpOtherLen );
int Brkt_SetRingDetect(BTLINE* const phBTLine, struct args_cc hBrktCCLow, int* pnBrktErrCode, char* pszErrMsg, const int nErrMsgLen);
int Brkt_ClearRingDetect(BTLINE* const phBTLine, struct args_cc hBrktCCLow, int* pnBrktErrCode, char* pszErrMsg, const int nErrMsgLen);
void Brkt_CloseFaxDevice(BTLINE* const phBTLine, struct args_line_admin hBrktLineAdmin);
TFILE*  Brkt_OpenTiff(struct args_tiff hBrktTif, char* pszTifImgName, int nReadOrWrite,  char* pszErrMsg, const int nErrMsgLen);
void Brkt_TiffFileClose(struct args_tiff hBrktTif, TFILE* pFile);
void Brkt_GetLineState(BTLINE* const phBTLine, int* pnLineState, char* pszLineStateName, const int nLineStateNameLen);
void Brkt_FaxPagesFree(FAX_RES* pFaxRes, int* pnSuccessPages);
int Brkt_ProcessCallDropRelease(BTLINE* const pBTLine, struct args_cc hBrktArgCCLow, int* pnBrktErrCode, char* pszErrMsg, const int nErrMsgLen);
void Brkt_DiableLoopCurrentDetect(BTLINE* const phBTLine, struct args_telephone hBrktTel);

int Brkt_EnableCallP(BTLINE* const phBTLine, struct args_telephone hBrktTel);
void Brkt_DisableCallP(BTLINE* const phBTLine, struct args_telephone hBrktTel);


int Brkt_IncommingCallReject(BTLINE* const phBTLine, int nCause, int* pnBrktErrCode, char* pszErrMsg, const int nErrMsgLen);


int Brkt_AnswerCall(BTLINE* const phBTLine, int fFaxTransportProtocol ,int* pnIsdnCause,  int* pnSipCause,  char* pszErrMsg, const int nErrMsgLen);

int Brkt_MonCallProgress(BTLINE* const phBTLine, char *arg);
char* Brkt_GetCallProgressData(unsigned char cData);

char* Brkt_GetBchStateName(const int nCallState);

void Brkt_GetCallInfo(CALL_RES* phCallRes, 
	char* pszCalled, 
	const int nCalledLen, 
	char* pszCalling, 
	const int nCallingLen, 
	char* pszSipCallId, 
	const int nSipCallIdLen);

int Brkt_FaxBeginSendTiff(BTLINE* const phBTLine, 
	struct args_fax* phBrktFax, 
	struct args_tiff* phBrktTif,
	TFILE* phFile, 
	char* pszLocalId, 
	char* pszHeader,
	int fEcmYN,
	int nStartPageForSend, 
	int nPageCntOfTiff,
	char* pszRemoteFaxId,
	const int nRemoteFaxId,
	char* pszFaxHangup, 
	const int nFaxHangupLen,
	int* pnBrktErrCoode,
	char* pszErrMsg, 
	const int nErrMsgLen);

int Brkt_SendFaxTiff(BTLINE* const phBTLine, 
	struct args_fax* phBrktFax, 
	struct args_tiff* phBrktTif, 
	char* pszLocalId,
	int nStartPageForSend, 
	int nPageCntOfTiff,
	char* pszFaxHangup,
	const int nFaxHangupLen,
	int* pnBrktErrCoode,
	char* pszErrMsg,
	const int nErrMsgLen);


int Brkt_FaxBeginRcvTiff(BTLINE* const phBTLine, 
	struct args_fax* phBrktFax, 
	TFILE* phFile, 
	char* pszLocalId,
	int fEcmYN,
	char* pszRemoteFaxId,
	const int nRemoteFaxId, 
	char* pszFaxHangup,
	const int nFaxHangupLen, 
	int* pnBrktErrCoode,
	char* pszErrMsg,
	const int nErrMsgLen);




int Brkt_RcvFaxTiff(BTLINE* const phBTLine, 
	struct args_fax* phBrktFax,
	TFILE* phFile,
	char* pszFaxHangup,
	const int nFaxHangupLen,
	int* pnBrktErrCoode,
	char* pszErrMsg, 
	const int nErrMsgLen);


// Tiff관련 함수


int Brkt_GetPageCntOfTiff(const char* pszTiffName, char* pszErrMsg, const int nErrMsgLen);
int Brkt_cbTiffPage(TFILE *phTiff, struct ifd_field* pIfd, char* pszArg);


// fax 송수신
int Brkt_SetT30Param(BTLINE* phBTLine, struct args_fax_t30_params hBrktT30, int nModType, int nCompressType, int nTxGain, int nRxGain, char* pszErrMsg, const int nErrMsgLen);
int Brkt_SetT30ParamEx(BTLINE* phBTLine, struct args_fax_t30_params hBrktT30,
	unsigned nBitRate, unsigned nModType, unsigned nCompressType,
	unsigned nScanTime, unsigned nIafBitRate, int nTxGain, int nRxGain, char* pszErrMsg, const int nErrMsgLen);
//void Brkt_cbFaxSendingState(BTLINE* phBTLine, int	nStage, char* szOutStr);

//void Brkt_RegisterFaxPageFunc(BTLINE* phBTLine, char* pszReturn);
void Brkt_RegisterFaxPageFunc(BTLINE* phBTLine, void* pszFunc, char* pszReturn, const int nRetStrLen);
void Brkt_GetFaxResult(BTLINE *lp, FAX_RES *fres, int* pbEcmYN, char* pszFormat, char* pszSpeed, char* pszMediaType, char* pszFinalPhase);



void Brkt_GetDCSData(const dcs_info* pDCSInfo, int* pnSignalRate, int* pnResolution, int* pnEcm, int* pnWidth, int* pnCoding);
void Brkt_GetDISData(const dis_dtc_info* pDISInfo, int* pnSignalRate, int* pnResolution, int* pnEcm, int* pnWidth, int* pnCoding);

// util func
char* Brkt_GetT30HangupCode(const int nLineStatusCode, const int nDir);
char* Brkt_PrintPRICauseVaule(const int causeVal);
char* Brkt_PrintConfirmValues(const int nConf);

char* Brkt_PrintFaxMode(const int nMode);
char* Brkt_PrintEncode(const int nEncodeType);
char* Brkt_PrintDisDcsResolution(const int nValue);
char* Brkt_PrintDisBitRate(const int nValue);
char* Brkt_PrintDisDcsWidth(const int nValue);
char* Brkt_PrintDisDcsEncode(const int nValue);
char* Brkt_PrintDcsDisEcm(const int nValue);
char* Brkt_PrintDcsBitRate(const int nValue);
char* Brkt_PrintMediaGwState(const int nState);

#endif