



extern "C"
{
#include "btlib.h"
#include "iisdn.h"
}


#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ctype.h>

#include "BrktFaxApi.h"



/****************************************************************
*        NAME 		: BTLINE * Brkt_OpenFaxDevice(unsigned int nIdx)
* DESCRIPTION 	    : Brkt Line Device를 Open하여 handle을 구한다.
*       INPUT 	    : unsigned int nIdx : ch idx ( 0부터 시작)				  
*      OUTPUT       : None 
*     RETURNS 		: BTLINE * : Line Device Handle
*    CAUTIONS 		: BRKT SR140 :
*	   EDITOR 		: CGLEE
* MODIFY DATE 	    : 2024.02,02
****************************************************************/
BTLINE * Brkt_OpenFaxDevice(unsigned int nIdx, struct args_line_admin hBrktLineAdmin)
{
	//struct args_line_admin hBrktLineAdmin;

	BT_ZERO(hBrktLineAdmin);
	hBrktLineAdmin.unit = nIdx;
	return(BfvLineAttach(&hBrktLineAdmin));
}




/****************************************************************
*        NAME 		 : voidBrkt_CloseFaxDevice(BTLINE* phBTLine)
* DESCRIPTION : Brkt Line Device를 Close한다.
*       INPUT 	    : BTLINE* phBTLine : 	BfvLineAttach()을 통하 구한 handle	  
*      OUTPUT      : None 
*     RETURNS 	 : BTLINE * : Line Device Handle
*    CAUTIONS 	 : BRKT SR140 :
*	   EDITOR 		 : CGLEE
* MODIFY DATE 	    : 2024.02.13
****************************************************************/
void Brkt_CloseFaxDevice(BTLINE* const phBTLine, struct args_line_admin hBrktLineAdmin)
{
	//struct args_line_admin hBrktLineAdmin;
	if (!phBTLine ) {
		return;
	}

	BT_ZERO(hBrktLineAdmin);
	BfvLineDetach (phBTLine, &hBrktLineAdmin);
}







/****************************************************************
*        NAME 		: TFILE*  Brkt_OpenTiff(char* pszTifImgName,   int nReadOrWrite, char* pszErrMsg)
* DESCRIPTION 	    : tiff를 Open한다.
*       INPUT 	    : char* pszTifImgName : 	절대경로 포함 파일 이름	  
*					  int nReadOrWrite : 읽기 or 쓰기 모드
*      OUTPUT       : char* pszErrMsg :  
*     RETURNS 		: TFILE*
*    CAUTIONS 		: BRKT SR140
*	   EDITOR 		: CGLEE
* MODIFY DATE 	    : 2024.02.05
****************************************************************/
TFILE*  Brkt_OpenTiff(struct args_tiff hBrktTif, char* pszTifImgName, int nReadOrWrite,  char* pszErrMsg, const int nErrMsgLen)
{
	if (!pszErrMsg || nErrMsgLen <= 0) {
		return (NULL);
	}

	if(!pszTifImgName) {
		snprintf(pszErrMsg, nErrMsgLen, "!pszTifImgName");
		return (NULL);
	}

	//struct args_tiff hBrktTif;
	TFILE* pTiff = NULL;
	BTERR bterr;
	// 발송을 위해 tiff를 open한다.
	BT_ZERO(hBrktTif);
	hBrktTif.fname = pszTifImgName;
	if(nReadOrWrite == FILE_OPEN_READ) {
		hBrktTif.fmode = "r";
	}
	else {
		hBrktTif.fmode = "w";
	}
	pTiff = BfvTiffOpen(&hBrktTif);
	if (pTiff == NULL) {
		BfvErrorMessage(NULL,&hBrktTif.res, &bterr);
		snprintf(pszErrMsg, nErrMsgLen, "BfvTiffOpen() { BfvErrorMessage=(%s, %s) }", bterr.short_msg, bterr.long_msg);
	}

	return(pTiff);
}



/****************************************************************
*        NAME 		: unsigned int Brkt_GetPageCntOfTiff(const char* pszTiffName, char* pszErrMsg)
* DESCRIPTION 	    : tiff 문서의 전체 페이지를 구한다.
*       INPUT 	    : char* pszTiffName : Tiff문서명 (전체경로 포함)				  
*      OUTPUT       : char* pszErrMsg : 에러메지리 
*     RETURNS 		: -1 : 실패, 성공 시 tiff 문서 페이지
*    CAUTIONS 		: BRKT SR140
*	   EDITOR 		: CGLEE
* MODIFY DATE 	    : 2024.02,02
****************************************************************/
int Brkt_GetPageCntOfTiff(const char* pszTiffName, char* pszErrMsg, const int nErrMsgLen)
{
	if (!pszErrMsg || nErrMsgLen <= 0) {
		return (-1);
	}

	if (!pszTiffName) {
		snprintf(pszErrMsg, nErrMsgLen, "%s", "!pszTiffName");
		return(-1);
	}

	struct args_tiff hTiff;
	TFILE *tp = NULL;
	BTERR bterr;

	int nTmp;

	int nPageNum;

	BT_ZERO(hTiff);
	hTiff.fname = (char*)pszTiffName;
	hTiff.fmode = "r"; 
	tp = BfvTiffOpen(&hTiff);
	if (tp == NULL) {
		BfvErrorMessage(NULL,&hTiff.res, &bterr);
		snprintf(pszErrMsg, nErrMsgLen,"BfvTiffOpen: %s",bterr.long_msg);
		return(-1);
	}

	nPageNum = 0;
	for(;;)
	{
		hTiff.tp = tp;
		hTiff.func = Brkt_cbTiffPage;
		nTmp = BfvTiffReadIFD(&hTiff);
		if(nTmp == 0) { break; }
		if (nTmp < 0) {
			BfvErrorMessage(NULL, &hTiff.res,&bterr);
			snprintf(pszErrMsg, nErrMsgLen, "BfvTiffReadIFD() { nTmp=(%d): %s }", nTmp, bterr.long_msg);
			BT_ZERO(hTiff);
			hTiff.tp = tp;
			BfvTiffClose(&hTiff);
			return(-1);
		}
		nPageNum++;
	}

	BT_ZERO(hTiff);
	hTiff.tp = tp;
	BfvTiffClose(&hTiff);
	return(nPageNum);
}


/****************************************************************
*        NAME 		: Brkt_GetLineState(BTLINE* pBTLine, int* pnLineState, char* pszLineStateName)
* DESCRIPTION 	    : 회선의 상태를 구한다.
*       INPUT 	    : BTLINE* phBTLine : Device Handle		  
*      OUTPUT       : int* pnLineState : 회선 상태값
*					  char* pszLineStateName : 회선 상태 이름
*     RETURNS 		: None
*    CAUTIONS 		: BRKT SR140
*	   EDITOR 		: CGLEE
* MODIFY DATE 	    : 2024.02,02
****************************************************************/
void Brkt_GetLineState(BTLINE* const phBTLine, int* pnLineState, char* pszLineStateName, const int nLineStateNameLen)
{
	if(!phBTLine) { return; }

	int nLineState = LINE_STATE(phBTLine);
	if (pnLineState) {
		*pnLineState = nLineState;
	}
	if (!pszLineStateName || nLineStateNameLen <= 0) {
		return;
	}

	switch(nLineState)
	{
	case LINE_STATE_AWAIT_TRAINING: snprintf(pszLineStateName, nLineStateNameLen, "%s", "LINE_STATE_AWAIT_TRAINING"); return;
	case LINE_STATE_CONNECTED: snprintf(pszLineStateName, nLineStateNameLen, "%s", "LINE_STATE_CONNECTED"); return;
	case LINE_STATE_FAX_MODE: snprintf(pszLineStateName, nLineStateNameLen, "%s", "LINE_STATE_FAX_MODE"); return;
	case LINE_STATE_HOLDUP: snprintf(pszLineStateName, nLineStateNameLen, "%s", "LINE_STATE_HOLDUP"); return;
	case LINE_STATE_IDLE: snprintf(pszLineStateName, nLineStateNameLen, "%s", "LINE_STATE_IDLE"); return;
	case LINE_STATE_NOLOOP: snprintf(pszLineStateName, nLineStateNameLen, "%s", "LINE_STATE_NOLOOP"); return;
	case LINE_STATE_OFF_HOOK: snprintf(pszLineStateName, nLineStateNameLen, "%s", "LINE_STATE_OFF_HOOK"); return;

	case LINE_STATE_RCV_INFO: snprintf(pszLineStateName, nLineStateNameLen, "%s", "LINE_STATE_RCV_INFO"); return;
	case LINE_STATE_RESETTING: snprintf(pszLineStateName, nLineStateNameLen, "%s", "LINE_STATE_RESETTING"); return;
	case LINE_STATE_RETAIN: snprintf(pszLineStateName, nLineStateNameLen, "%s", "LINE_STATE_RETAIN"); return;
	case LINE_STATE_RINGING: snprintf(pszLineStateName, nLineStateNameLen, "%s", "LINE_STATE_RINGING"); return;
	case LINE_STATE_TURNAROUND: snprintf(pszLineStateName, nLineStateNameLen, "%s", "LINE_STATE_TURNAROUND"); return;
	default: 
		snprintf(pszLineStateName, nLineStateNameLen, "%s", "LINE_STATE_UNDEFINED"); return;
	}
}



/****************************************************************
*        NAME 		: void Brkt_GetCallState(BTLINE* phBTLine, int* pnCallState, char* pszCallStateName, char* pszErrMsg)
* DESCRIPTION 	    : 콜 상태를 구한다.
*       INPUT 	    : BTLINE* phBTLine : Device Handle		  
*      OUTPUT       : int* pnCallState : 콜 상태 값
*					  char* pszCallStateName :  콜생태 이름
*					  char* pszErrMsg : BfvCallStatus() 에러시
*     RETURNS 		: None
*    CAUTIONS 		: BRKT SR140
*	   EDITOR 		: CGLEE
* MODIFY DATE 	    : 2024.02,02
****************************************************************/
void Brkt_GetCallState(BTLINE* const phBTLine,
	struct args_cc hBrktCCLow, 
	int* pnCallState, 
	char* pszCallStateName, 
	const int nCallStateNameLen,
	char* pszErrMsg, 
	const int nErrMsgLen)
{
	if (!pszErrMsg || nErrMsgLen <= 0) {
		return;
	}

	if (!phBTLine) {
		snprintf(pszErrMsg, nErrMsgLen, "%s", "!phBTLine");
		return;
	}

	//struct args_cc hBrktCCLow;
	BTERR bterr;


	BT_ZERO(hBrktCCLow);

	BfvCallStatus(phBTLine, &hBrktCCLow);
	if(hBrktCCLow.res.status != BT_STATUS_OK) {
		BfvErrorMessage(phBTLine, &hBrktCCLow.res, &bterr);
		snprintf(pszErrMsg, nErrMsgLen, "BfvCallStatus() { BfvErrorMessage=(%s, %s) }", bterr.short_msg, bterr.long_msg);
		return;
	}

	snprintf(pszErrMsg, nErrMsgLen, "BfvCallStatus() { No Err }");
	

	if (pnCallState) {
		*pnCallState = hBrktCCLow.state;
	}
	if (pszCallStateName && nCallStateNameLen > 0) {
		snprintf(pszCallStateName, nCallStateNameLen, "%s", Brkt_GetBchStateName(hBrktCCLow.state));
	}

	/*
	switch(hBrktCCLow.state)
	{
	case BST_ALERTING: if (pszCallStateName) snprintf(pszCallStateName, MAX_SIZE_128, "%s", "BST_ALERTING"); return;
	case BST_CALL_DETECTED: if (pszCallStateName) snprintf(pszCallStateName, MAX_SIZE_128, "%s", "BST_CALL_DETECTED"); return;
	case BST_CLEAR_CALL: if (pszCallStateName) snprintf(pszCallStateName, MAX_SIZE_128, "%s", "BST_CLEAR_CALL"); return;
	case BST_CONNECTED: if (pszCallStateName) snprintf(pszCallStateName, MAX_SIZE_128, "%s", "BST_CONNECTED"); return;
	case BST_DIAL: if (pszCallStateName) snprintf(pszCallStateName, MAX_SIZE_128, "%s", "BST_DIAL"); return;
	case BST_DIAL_COMPLETE: if (pszCallStateName) snprintf(pszCallStateName, MAX_SIZE_128, "%s", "BST_DIAL_COMPLETE"); return;
	case BST_DOWN: if (pszCallStateName) snprintf(pszCallStateName, MAX_SIZE_128, "%s", "BST_DOWN"); return;

	case BST_IDLE: if (pszCallStateName) snprintf(pszCallStateName, MAX_SIZE_128, "%s", "BST_IDLE"); return;
	case BST_WAIT_FOR_CALL: if (pszCallStateName) snprintf(pszCallStateName, MAX_SIZE_128, "%s", "BST_WAIT_FOR_CALL"); return;

	default: if (pszCallStateName) snprintf(pszCallStateName, MAX_SIZE_128, "%s", "BST_UNDEFINE"); return;
	}
	*/

	
}








/****************************************************************
*        NAME 		: void Brkt_SetT30Param(BTLINE *lp, int nModType, int nCompressType, int nTxGain, int nRxGain )
* DESCRIPTION 	    : 필요한 경우 송수신 전 T.30 파라메터를 설정한다.
*       INPUT 	    : BTLINE *phBTLine : Device Handle
*					  int nModType :  (1 ~ 4)
*                     int nCompressType : LINECOMPR_ANY(No restriction), LINECOMPR_MH (MH only), LINECOMPR_MR_MH(MH or MR only), LINECOMPR_MMR_MR_MH(MH or MR or MMR), LINECOMPR_MMR_MH
*					  int nTxGain : btcall.cfg에 기록된 tx gain보드 높일지 낮출지 (0.5 dB steps) (0=No change,1=0.5dB,2=1.0dB,-1=-0.5dB,-2=-1.0dB,etc)",
*					  int nRxGain : btcall.cfg에 기록된 rx gain보드 높일지 낮출지 (0.5 dB steps) (0=No change,1=0.5dB,2=1.0dB,-1=-0.5dB,-2=-1.0dB,etc)",
*      OUTPUT       : char* pszErrMsg
*     RETURNS 		: 0 : 성공, -1 : 실패
*    CAUTIONS 		: BRKT SR140
*	   EDITOR 		: CGLEE
* MODIFY DATE 	    : 2024.01.30
****************************************************************/
int Brkt_SetT30Param(BTLINE* const phBTLine, struct args_fax_t30_params hBrktT30, int nModType, int nCompressType, int nTxGain, int nRxGain, char* pszErrMsg, const int nErrMsgLen)
{
	if (!pszErrMsg || nErrMsgLen <= 0) {
		return(-1);
	}

	if (!phBTLine) {
		snprintf(pszErrMsg, nErrMsgLen, "%s", "!phBTLine");
		return (-1);
	}

	//struct args_fax_t30_params hBrktT30;
	BTERR bterr;

	// Start : 매 콜별로 값을 조정해야 할 경우	
	BT_ZERO(hBrktT30);

	if(nCompressType > LINECOMPR_ANY && nCompressType <= LINECOMPR_MMR_MH) {
		hBrktT30.line_compression = nCompressType; // // 
	}
	else {
		hBrktT30.line_compression = LINECOMPR_ANY; 
	}

	// MODULATION_V27(4800bps), MODULATION_V29(9600bps), MODULATION_V33, MODULATION_V17, MODULATION_V34, MODULATION_IAF(T.38)
	if(nModType == MAX_SPEED_4800) { 
		hBrktT30.modulation_type = MODULATION_V27;
	}
	else if(nModType == MAX_SPEED_9600) { 
		hBrktT30.modulation_type = MODULATION_V29;
	}
	else if(nModType == MAX_SPEED_14400) { 
		hBrktT30.modulation_type = MODULATION_V17;
	}
	else if(nModType == MAX_SPEED_33600) { 
		hBrktT30.modulation_type = MODULATION_V34;
	}
	else {
		hBrktT30.modulation_type = MODULATION_GENERIC;
	}

	// 송신 gain
	if(nTxGain < -10 ) {
		int nMinimum = -10;
		hBrktT30.xmt_level = (char)nMinimum; 
	}
	else if(nTxGain > 10 ) {
		int nMaximum = 10;
		hBrktT30.xmt_level = (char)nMaximum; 
	}
	else {
		hBrktT30.xmt_level = (char)nTxGain;
	}

	// 수신 gain
	if(nRxGain < -10 ) {
		int nMinimum = -10;
		hBrktT30.rcv_level = (char)nMinimum; 
	}
	else if(nRxGain > 10 ) {
		int nMaximum = 10;
		hBrktT30.rcv_level = (char)nMaximum; 
	}
	else {
		hBrktT30.rcv_level = (char)nRxGain;
	}

	hBrktT30. bit_rate = BITRATE_GENERIC;

	BfvFaxT30Params(phBTLine, &hBrktT30);
	if (hBrktT30.res.status != BT_STATUS_OK) {
		BfvErrorMessage(phBTLine, &hBrktT30.res, &bterr);
		snprintf(pszErrMsg, nErrMsgLen, "BfvFaxT30Params() { BfvErrorMessage=(%s, %s) }", bterr.short_msg, bterr.long_msg);
		return (-1);
	}
	return (0);

	// End : 매 콜별로 값을 조정해야 할 경우	
}

// BfvFaxT30Params() 전체 항목(7개)을 직접 지정하여 적용하는 확장 함수
int Brkt_SetT30ParamEx(BTLINE* const phBTLine, struct args_fax_t30_params hBrktT30,
	unsigned nBitRate, unsigned nModType, unsigned nCompressType,
	unsigned nScanTime, unsigned nIafBitRate, int nTxGain, int nRxGain, char* pszErrMsg, const int nErrMsgLen)
{
	if (!pszErrMsg || nErrMsgLen <= 0) {
		return(-1);
	}

	if (!phBTLine) {
		snprintf(pszErrMsg, nErrMsgLen, "%s", "!phBTLine");
		return (-1);
	}
		
	BTERR bterr;
	BT_ZERO(hBrktT30);
	hBrktT30.bit_rate         = nBitRate;
	hBrktT30.modulation_type  = nModType;
	hBrktT30.line_compression = nCompressType;
	hBrktT30.scan_time        = nScanTime;
	if (nModType == MODULATION_IAF && nIafBitRate > 0) {
		hBrktT30.iaf_bit_rate = nIafBitRate;
	}

	if (nTxGain < -10) {
		nTxGain = -10;
	}
	else if (nTxGain > 10)  {
		nTxGain = 10;
	}
	hBrktT30.xmt_level = (char)nTxGain;

	if (nRxGain < -10) {
		nRxGain = -10;
	}
	else if (nRxGain > 10) { 
		nRxGain = 10;
	}
	hBrktT30.rcv_level = (char)nRxGain;

	BfvFaxT30Params(phBTLine, &hBrktT30);
	if (hBrktT30.res.status != BT_STATUS_OK) {
		BfvErrorMessage(phBTLine, &hBrktT30.res, &bterr);
		snprintf(pszErrMsg, nErrMsgLen, "BfvFaxT30Params() { BfvErrorMessage=(%s, %s) }", bterr.short_msg, bterr.long_msg);		
		return (-1);
	}
	return (0);
}



//=========================================================================
//		  NAME : int Brkt_SetRingDetect(BTLINE* phBTLine)
// DESCRIPTION : Ring이 발생하는것을 ap가 알도록 설정
//		 INPUT : BTLINE* phBTLine : 
//		OUTPUT : int* pnBrktErrCode : .res.line_status
//				 char* pszErrMsg : 에러 메세지
// *     RETURNS 		: -1 : 실패, 0 : 성공
// *    CAUTIONS 		: BRKT SR140
// *	   EDITOR 		: CGLEE
// * MODIFY DATE 	    : 2024.01.26
//	****************************************************************/
int Brkt_SetRingDetect(BTLINE* const phBTLine, struct args_cc hBrktCCLow, int* pnBrktErrCode, char* pszErrMsg, const int nErrMsgLen)
{
	if (!pszErrMsg || nErrMsgLen <= 0) {
		return(-1);
	}

	if(!phBTLine) { 
		snprintf(pszErrMsg, nErrMsgLen, "%s", "!phBTLine"); 
		return(-1); 
	}
	//struct args_cc hBrktCCLow;
	BTERR bterr;

	BT_ZERO(hBrktCCLow);
	// RING_STATIC_ON(지속적 수신 대기 ON): 한 번 켜두면 BfvCallWaitForSetup()이 타임아웃 나거나 다음 루프로 돌아가도, 끄기 전까지 링(SIP INVITE) 감지 상태가 계속 유지됨
	// RING_DETECT_ON_STATIC_OFF(정적 수신 대기 OFF): RING_STATIC_ON으로 켜둔 지속 감지를 해제 (발신 전환 시 등)
	// RING_DETECT_ON(단발성 수신 대기 ON): 링/착신이 1회 감지되면 자동 해제됨 (매번 다시 켜야 함)
	hBrktCCLow.mode = RING_STATIC_ON; // RING_DETECT_ON_STATIC_OFF 0,  RING_STATIC_ON -1, RING_DETECT_ON 1
	BfvCallRingDetect(phBTLine, &hBrktCCLow); 
	if (hBrktCCLow.res.status != BT_STATUS_OK) {
		if (pnBrktErrCode) { *pnBrktErrCode = hBrktCCLow.res.status; }
		BfvErrorMessage(phBTLine, &hBrktCCLow.res, &bterr);
		snprintf(pszErrMsg, nErrMsgLen, "BfvCallRingDetect() { BfvErrorMessage=(%s, %s) }", bterr.short_msg, bterr.long_msg);
		return (-1);
	}
	return (0);
}

// 발신 전환 시 정적 링 감지(RING_STATIC_ON)를 해제한다.
int Brkt_ClearRingDetect(BTLINE* const phBTLine, struct args_cc hBrktCCLow, int* pnBrktErrCode, char* pszErrMsg, const int nErrMsgLen)
{
	if (!pszErrMsg || nErrMsgLen <= 0) {
		return(-1);
	}

	if(!phBTLine) { 
		snprintf(pszErrMsg, nErrMsgLen, "%s", "!phBTLine"); 
		return(-1); 
	}

	BTERR bterr;

	BT_ZERO(hBrktCCLow);
	hBrktCCLow.mode = RING_DETECT_ON_STATIC_OFF;
	BfvCallRingDetect(phBTLine, &hBrktCCLow);
	if (hBrktCCLow.res.status != BT_STATUS_OK) {
		if (pnBrktErrCode) { *pnBrktErrCode = hBrktCCLow.res.status; }
		BfvErrorMessage(phBTLine, &hBrktCCLow.res, &bterr);
		snprintf(pszErrMsg, nErrMsgLen, "BfvCallRingDetect(OFF) { BfvErrorMessage=(%s, %s) }", bterr.short_msg, bterr.long_msg);
		return (-1);
	}
	return (0);
}




//=========================================================================
//		  NAME : int Brkt_ResetLineDev(BTLINE* phBTLine, char* pszErrMsg)
// DESCRIPTION : 채널을 초기화 한다. 
//		 INPUT : BTLINE* phBTLine : 
//		OUTPUT : char* pszErrMsg : 에러 메세지
//     RETURNS : -1 : 실패, 0 : 성공
//    CAUTIONS : BRKT SR140 (You should call this function at the end of every phone call, whether or not an error occurred)
//    EDITOR   : CGLEE
// MODIFY DATE : 2024.01.26
//	****************************************************************/
int Brkt_ResetLineDev(BTLINE* const phBTLine, struct args_line_admin hBrktLineAdmin, char* pszErrMsg, const int nErrMsgLen)
{
	if (!pszErrMsg || nErrMsgLen <= 0) {
		return(-1);
	}

	if(!phBTLine) { 
		snprintf(pszErrMsg, nErrMsgLen, "%s", "!phBTLine"); 
		return(-1); 
	}

	//struct args_line_admin hBrktLineAdmin;
	BTERR bterr;

	int nRet;

	BT_ZERO(hBrktLineAdmin);
	hBrktLineAdmin.config_file_name = BTCALL_CFG;
	nRet = BfvLineReset(phBTLine, &hBrktLineAdmin);
	if(nRet < 0 || hBrktLineAdmin.res.status != BT_STATUS_OK) {		
		BfvErrorMessage(phBTLine, &hBrktLineAdmin.res, &bterr);
		
		snprintf(pszErrMsg, nErrMsgLen, "BfvLineReset() { nRet=(%d), status=(%d), msg=(%.48s, %.64s), reset=(0x%lX), cfg=(%.48s) }", 
			nRet, hBrktLineAdmin.res.status, bterr.short_msg, bterr.long_msg, hBrktLineAdmin.reset_status, BTCALL_CFG);
		return (-1);
	}
	return (0);
}





/****************************************************************
*        NAME 		: int Brkt_FaxMakeCall(BTLINE* phBTLine, ,,, char* pszErrMsg)
* DESCRIPTION 	    : 팩스 전용으로 전화를 건다.
*       INPUT 	    : BTLINE *phBTLine : Device Handle
*					  struct args_cc hBrktCCLow : 
*					  int fFaxTransportProtocol : g711 or t38
*					  char* pszMyNum : 내 전화번호 ( yyyyy@ip주소)
*					  char* pszDestNum : 목적지 전화번호
*					  int nMakeCallTimeOut - Sec
*      OUTPUT       :  int* pnIsdnCause : isdn canse
*								  int* pnSipCause : sip cause
*								int* pnBrktErrCode - res.line_status
*					  char* pszErrMsg
*     RETURNS 		: 0 : 성공(팩스가 받음), -1 : 실패
*    CAUTIONS 		: BRKT SR140
*	   EDITOR 		: CGLEE
* MODIFY DATE 	    : 2024.02.05
****************************************************************/
int Brkt_FaxMakeCall(BTLINE* const phBTLine, 
	struct args_cc hBrktCCLow, 
	int fFaxTransportProtocol, 
	char* pszMyNum, 
	char* pszDestNum, 
	int nMakeCallTimeOut, 
	int* pnIsdnCause, 
	int* pnSipCause,  
	int* pnBrktErrCode,  
	char* pszErrMsg,
	const int nErrMsgLen)
{
	if (!pszErrMsg || nErrMsgLen <= 0) {
		return(-1);
	}

	if(!phBTLine) { 
		snprintf(pszErrMsg, nErrMsgLen, "%s", "!phBTLine"); 
		return(-1); 
	}
	if(!pszMyNum || !pszDestNum) {
		snprintf(pszErrMsg, nErrMsgLen, "%s", "!pszMyNum or !pszDestNum");
		return(-1);
	}

	//struct args_cc hBrktCCLow;
	BTERR bterr;

	BT_ZERO(hBrktCCLow);
	hBrktCCLow.call_protocol_code = CALL_PROTOCOL_FAX;
	hBrktCCLow.phonenum = pszDestNum;
	hBrktCCLow.calling_party=pszMyNum;
	hBrktCCLow.calling_party_presentation = ECC_PRES_ALLOWED;

	if (fFaxTransportProtocol == FAX_TRANSPORT_PROTOCOL_RTP_ONLY) {
		hBrktCCLow.per_call_fax_transport_protocol = PER_CALL_FAX_TRANSPORT_PROTOCOL_RTP_ONLY;
	}
	else if (fFaxTransportProtocol == FAX_TRANSPORT_PROTOCOL_RTP) {
		hBrktCCLow.per_call_fax_transport_protocol = PER_CALL_FAX_TRANSPORT_PROTOCOL_RTP_PREFERRED;
	}
	else {
		hBrktCCLow.per_call_fax_transport_protocol = PER_CALL_FAX_TRANSPORT_PROTOCOL_DEFAULT;
	}

	BfvCallSetup(phBTLine, &hBrktCCLow); // low-level func : args_cc_tel의 조건으로 전화를 건다
	if (hBrktCCLow.res.status != BT_STATUS_OK) {
		if (pnBrktErrCode) { *pnBrktErrCode = hBrktCCLow.res.line_status; }
		if (pnIsdnCause) { *pnIsdnCause = hBrktCCLow.cause; }
		if (pnSipCause) { *pnSipCause = hBrktCCLow.subcause; }

		BfvErrorMessage(phBTLine, &hBrktCCLow.res, &bterr);
		snprintf(pszErrMsg, nErrMsgLen, "BfvCallSetup() { BfvErrorMessage=(%s, %s) }", bterr.short_msg, bterr.long_msg);
		return (-1);
	}

	/*
	 * 삼성 SCM 등 180 Ringing 없이 183 Session Progress -> 200 OK로 진행하는
	 * 교환기에서는 BfvCallWaitForAlerting()이 183 수신 시 BT_STATUS_ERROR_DIAL(500)을
	 * 반환할 수 있으므로 생략하고, 바로 BfvCallWaitForComplete()에서 200 OK를 대기합니다.
	 */
#if 0
	BT_ZERO(hBrktCCLow);
	hBrktCCLow.timeout = nMakeCallTimeOut * 1000;
	BfvCallWaitForAlerting(phBTLine, &hBrktCCLow);
	if (hBrktCCLow.res.status != BT_STATUS_OK) {
		*pnBrktErrCode = hBrktCCLow.res.line_status;
		*pnIsdnCause = hBrktCCLow.cause;
		*pnSipCause = hBrktCCLow.subcause;
		BfvErrorMessage(phBTLine, &hBrktCCLow.res,&bterr);
		snprintf(pszErrMsg, nErrMsgLen, "BfvCallWaitForAlerting() { BfvErrorMessage=(%s, %s) }", bterr.short_msg, bterr.long_msg);
		return (-1);
	}
#endif

	return (0);
}


/****************************************************************
*        NAME 		: int Brkt_WaitFaxCallConnect(BTLINE* phBTLine, int nWaitFaxConnectTimeOut, char* pszErrMsg)
* DESCRIPTION 	    : Outbound팩스가 연결될때 까지 기다린다.
*       INPUT 	    : BTLINE *phBTLine : Device Handle
*					  struct args_cc hBrktCCLow : 
*					  int nWaitFaxConnectTimeOut : 팩스가 연결되기까지 기다리는 시간
*      OUTPUT       : int* pnBrktErrCode : res.line_status
*					  char* pszErrMsg
*     RETURNS 		: 0 : 성공, 1 : timeOut,  -1 : 실패
*    CAUTIONS 		: BRKT SR140
*	   EDITOR 		: CGLEE
* MODIFY DATE 	    : 2024.02.05
****************************************************************/
int Brkt_WaitFaxCallConnect(BTLINE* const phBTLine, struct args_cc hBrktCCLow,  int nWaitFaxConnectTimeOut, int* pnBrktErrCode, char* pszErrMsg, const int nErrMsgLen)
{
	if (!pszErrMsg || nErrMsgLen <= 0) {
		return(-1);
	}

	if(!phBTLine) { 
		snprintf(pszErrMsg, nErrMsgLen, "%s", "!phBTLine"); 
		return(-1); 
	}

	//struct args_cc hBrktCCLow;
	BTERR bterr;
	int nRet;

	int nLineState;
	char szLineState[128];

	int nFaxConTimeout = 30;

	BT_ZERO(hBrktCCLow);
	hBrktCCLow.call_protocol_code = CALL_PROTOCOL_FAX;
	//hBrktCCLow.call_protocol_code = CALL_PROTOCOL_RAW;

	if(nWaitFaxConnectTimeOut > 10) {
		nFaxConTimeout = nWaitFaxConnectTimeOut;
	}
	
	hBrktCCLow.timeout = nFaxConTimeout * 1000;
	//hBrktCCLow.func = Brkt_MonCallProgress;

	nRet = BfvCallWaitForComplete(phBTLine, &hBrktCCLow);	 // 0 Timeout has expired, <0 Error, >0 Successful return
	if(nRet == 0) {
		return(MAKECALL_TIMEOUT); // makecall timeout
	}
	else if(nRet < 0) {
		if (pnBrktErrCode) { *pnBrktErrCode = hBrktCCLow.res.line_status; }
		BfvErrorMessage(phBTLine, &hBrktCCLow.res, &bterr);
		snprintf(pszErrMsg, nErrMsgLen, "BfvCallWaitForComplete() { BfvErrorMessage=(%s, %s) }", bterr.short_msg, bterr.long_msg);
		return(MAKECALL_ERR);
	}
	else {
		if (hBrktCCLow.res.status != BT_STATUS_OK) {
			if (pnBrktErrCode) { *pnBrktErrCode = hBrktCCLow.res.line_status; }
			BfvErrorMessage(phBTLine, &hBrktCCLow.res, &bterr);
			snprintf(pszErrMsg, nErrMsgLen, "BfvCallWaitForComplete() { BfvErrorMessage=(%s, %s) }", bterr.short_msg, bterr.long_msg);
			return(MAKECALL_ERR);
		}

		// 실제 회선이 BST_CONNECTED 상태인지 최종 검증 (거절/조기해제 시 APIERR_NOTCONNECTED 방지)
		struct args_cc stStatus;
		BT_ZERO(stStatus);
		BfvCallStatus(phBTLine, &stStatus);
		if (stStatus.res.status != BT_STATUS_OK || stStatus.state != BST_CONNECTED) {
			if (pnBrktErrCode) { *pnBrktErrCode = hBrktCCLow.res.line_status; }
			snprintf(pszErrMsg, nErrMsgLen,
				"BfvCallWaitForComplete() not connected { state=(%d:%s), cause=(%d), sip_subcause=(%d) }",
				stStatus.state, Brkt_GetBchStateName(stStatus.state), hBrktCCLow.cause, hBrktCCLow.subcause);
			return(MAKECALL_ERR);
		}
		return (0);
	}
}






/****************************************************************
*        NAME 		: void Brkt_GetDCSData(dcs_info* pDCSInfo, int* pnSignalRate, int* pnResolution, int* pnEcm, int* pnWidth, int* pnCoding)
* DESCRIPTION 	    : DCS정보로부터 필요한 부분을 추출한다.
*       INPUT 	    : dcs_info* pDCSInfo : 수신된  DCS데이터 			  
*      OUTPUT       : int* pnSignalRate :
*					  int* pnResolution : 
*					  int* pnEcm :  
*					  int* pnWidth :  
*					  int* pnCoding :  
*     RETURNS 		: None
*    CAUTIONS 		: BRKT SR140
*	   EDITOR 		: CGLEE
* MODIFY DATE 	    : 2024.02.02
****************************************************************/
void Brkt_GetDCSData(const dcs_info* pDCSInfo, int* pnSignalRate, int* pnResolution, int* pnEcm, int* pnWidth, int* pnCoding)
{
	if(!pDCSInfo) { return; }

	if (pnSignalRate) { *pnSignalRate = (int)pDCSInfo->Data_Signalling_Rate; }
	if (pnResolution) { *pnResolution = (int)pDCSInfo->Resolution; }
	if (pnEcm)        { *pnEcm = (int)pDCSInfo->Error_Correction_Mode; }
	if (pnWidth)      { *pnWidth = (int)pDCSInfo->Recording_Width; }
	if (pnCoding) {
		if((int)pDCSInfo->MMR == 1) {
			*pnCoding = 2;  // mmr 
		} 
		else {
			if((int)pDCSInfo->TwoD_Coding == 1) {
				*pnCoding = 1; // mr 
			}
			else {
				*pnCoding = 0; // mh 
			}
		}
	}
}




/****************************************************************
*        NAME 		: void Brkt_GetDISData(dis_info* pDCSInfo, int* pnSignalRate, int* pnResolution, int* pnEcm, int* pnWidth, int* pnCoding)
* DESCRIPTION 	    : DIS정보로부터 필요한 부분을 추출한다.
*       INPUT 	    : dis_dtc_info* pDISInfo : 수신된  DIS데이터 			  
*      OUTPUT       : int* pnSignalRate :
*					  int* pnResolution : 
*					  int* pnEcm :  
*					  int* pnWidth :  
*					  int* pnCoding :  
*     RETURNS 		: None
*    CAUTIONS 		: BRKT SR140
*	   EDITOR 		: CGLEE
* MODIFY DATE 	    : 2024.02.14
****************************************************************/
void Brkt_GetDISData(const dis_dtc_info* pDISInfo, int* pnSignalRate, int* pnResolution, int* pnEcm, int* pnWidth, int* pnCoding)
{
	if(!pDISInfo) { return; }

	if (pnSignalRate) { *pnSignalRate = (int)pDISInfo->Data_Signalling_Rate; }
	if (pnResolution) { *pnResolution = (int)pDISInfo->Resolution; }
	if (pnEcm)        { *pnEcm = (int)pDISInfo->Error_Correction_Mode; }
	if (pnWidth)      { *pnWidth = (int)pDISInfo->Recording_Width; }
	if (pnCoding) {
		if((int)pDISInfo->MMR == 1) {
			*pnCoding = 2;  // mmr 
		} 
		else {
			if((int)pDISInfo->TwoD_Coding == 1) {
				*pnCoding = 1; // mr 
			}
			else {
				*pnCoding = 0; // mh 
			}
		}
	}
}





int Brkt_GetCallpLastData(BTLINE* const phBTLine, struct args_telephone hBrktTel, char* pszCpOther, const int nCpOtherLen )
{
	if(!phBTLine) { 
		return(-1); 
	}

	//struct args_telephone hBrktTel;
	int nRet; // 0 New data is available and is stored in args.type and args.data.
			 // 1 No new data available


	BT_ZERO(hBrktTel);
	nRet = BfvDataCP (phBTLine, &hBrktTel);
	if(nRet == 1) {
		return (CP_DATA_NO);
	}



	if (hBrktTel.type == CP_TYPE_CED) {
		return(CP_FAX);
	}
	else if (hBrktTel.type == CP_TYPE_BOARD_DET) {
		//return((int)hBrktTel.data);
		if(hBrktTel.data == CS_ANSWER) { 
			return(CP_ANSM); 
		}
		else if(hBrktTel.data == CS_HUMAN)  { 
			return(CP_HUMAN); 
		} 

		if(pszCpOther && nCpOtherLen > 0) {
			snprintf(pszCpOther, nCpOtherLen, "data=(%d:%s)",  (int)hBrktTel.data, Brkt_GetCallProgressData(hBrktTel.data));
		}
		return(CP_OTHER); 	
	}
	return(CP_OTHER);
}



int Brkt_EnableCallP(BTLINE* const phBTLine, struct args_telephone hBrktTel)
{
	if(!phBTLine) { 
		return(-1); 
	}

	BT_ZERO(hBrktTel);
	hBrktTel.call_protocol_code = CALL_PROTOCOL_FAX;
	hBrktTel.call_mode = BT_ORIGINATE;

	return(BfvLineCallProgressEnable(phBTLine, &hBrktTel));
}


void Brkt_DisableCallP(BTLINE* const phBTLine, struct args_telephone hBrktTel)
{
	if(!phBTLine) { 
		return; 
	}

	BT_ZERO(hBrktTel);
	BfvLineCallProgressDisable(phBTLine, &hBrktTel);
}




/****************************************************************
*        NAME 		: int Brkt_MonCallProgress(BTLINE* phBTLine, char *arg)
* DESCRIPTION 	    : 호 진행을 모니터링 한다.
*       INPUT 	    : BTLINE *phBTLine : Device Handle
*					  char *arg : 
*      OUTPUT       : None
*     RETURNS 		: 0 : 성공
*    CAUTIONS 		: BRKT SR140
*	   EDITOR 		: CGLEE
* MODIFY DATE 	    : 2024.02.05
****************************************************************/
int Brkt_MonCallProgress(BTLINE* const phBTLine, char *pszArg)
{
	if(!phBTLine) { 
		return(-1); 
	}

	int nChIdx;
	struct args_telephone hBrktTel;

	nChIdx = LINE_UNIT_NUM(phBTLine);


	BT_ZERO(hBrktTel);
	while(BfvDataCP (phBTLine, &hBrktTel) == 0)
	{
		if (hBrktTel.type == CP_TYPE_CED) {
			printf("BfvDataCP( nChidx=%d) { type=CP_TYPE_CED } \n", nChIdx);		
			return (0);
		}
		else {
			printf("BfvDataCP( nChidx=%d) { type=(%d), data=(%d:%s) pszArg=(%s) } \n", 
				nChIdx, hBrktTel.type, (int)hBrktTel.data, Brkt_GetCallProgressData(hBrktTel.data), pszArg);
		}
	}

	return (0);
}




// 송신dyd tiff의 page를 구할때 사용하는 콜백 - 변경없이 그래로 사용
int Brkt_cbFaxIdf(TFILE *l_tp, struct ifd_field *ifd, char *arg)
{
	if (ifd == NULL)
		return(0);

	return(0);
}










/****************************************************************
*        NAME 		: Brkt_GetFaxResult(const char* pszTiffName, char* pszErrMsg)
* DESCRIPTION 	    : 팩스 송/수신 정보를 얻어온다
*       INPUT 	    : BTLINE *lp : Device Handle
*					  FAX_RES *fres : 팩스 세션 정보		  
*      OUTPUT       : int* pbEcmYN : ecm 여부
*					  char* pszFormat : 인코딩 (mh/mr/mmr)
*					  char* pszSpeed : 
*					  char* pszMediaType :  TDM/T.38/RTP
*					  char* pszFinalPhase : 마지막 Phase
*     RETURNS 		: None
*    CAUTIONS 		: BRKT SR140
*	   EDITOR 		: CGLEE
* MODIFY DATE 	    : 2024.02.03
****************************************************************/
void Brkt_GetFaxResult(BTLINE* const lp, FAX_RES *fres, int* pbEcmYN, char* pszFormat, char* pszSpeed, char* pszMediaType, char* pszFinalPhase)
{
	if(!lp || !fres) { 
		return; 
	}

	static char *bft_names[] = { NULL,"T.434","BTM",NULL,"DTM",NULL,NULL,NULL,"EDIFACT" };
	static char *bit_rates[] = { "2400 V.27","4800 V.27","7200 V.29","9600 V.29", "7200 V.17","9600 V.17","12000 V.17","14400 V.17",
	"12000 V.33","14400 V.33", "2400 V.34","4800 V.34","7200 V.34","9600 V.34","12000 V.34", "14400 V.34","16800 V.34","19200 V.34","21600 V.34","24000 V.34",
	"26400 V.34","28800 V.34","31200 V.34","33600 V.34"};

	static int ecm_vals[] = {0,256,64};
	static char *fmt_names[2][2] = {{"MH","MR"},{"MMR","MMR"}};
	static char *res_names[] = 
	{"200Hx100V",
	"200Hx200V",
	"200Hx400V",
	"300Hx300V",
	"400Hx400V",
	"600Hx600V", 
	"1200Hx1200V",
	"300Hx600V",
	"400Hx800V",
	"600Hx1200V",
	"100Hx100V",
	};
	static char *width_names[] = {"A4","B4","A3"};
	static char *term_phase_names[] =
	{"PHASE_A","PHASE_B_PRE_MSG","PHASE_B_POST_MSG",
	"PHASE_C","PHASE_D","PHASE_E"};
	static char *ffom_names[] =
	{"UNDEF",
	"Compl MaxSp ErrFree",
	"Compl MaxSp Errored",
	"Compl MaxSp SevErrored",
	"Compl NonmaxSp ErrFree",
	"Compl NonmaxSp Errored",
	"Compl NonmaxSp SevErrored",
	"Incompl",
	};
	static char *media_type_names[] = {"TDM","TDM","T.38","RTP"};
#define NUM_BFT_NAMES (sizeof(bft_names)/sizeof(*bft_names))
#define NUM_BIT_RATES (sizeof(bit_rates)/sizeof(*bit_rates))
#define NUM_ECM_VALS (sizeof(ecm_vals)/sizeof(*ecm_vals))
#define NUM_FMT_NAMES1 (sizeof(fmt_names)/sizeof(*fmt_names))
#define NUM_FMT_NAMES2 (sizeof(*fmt_names)/sizeof(**fmt_names))
#define NUM_RES_NAMES (sizeof(res_names)/sizeof(*res_names))
#define NUM_WIDTH_NAMES (sizeof(width_names)/sizeof(*width_names))
#define NUM_TERM_PHASE_NAMES (sizeof(term_phase_names)/sizeof(*term_phase_names))
#define NUM_FFOM_NAMES (sizeof(ffom_names)/sizeof(*ffom_names))
#define NUM_MEDIA_TYPE_NAMES (sizeof(media_type_names)/sizeof(*media_type_names))

#define GET_STR_ENTRY_INT(arr,val,arr_size) \
	((0 <= val && val < arr_size) ? arr[val] : "UNKNOWN")
#define GET_STR_ENTRY_UNS(arr,val,arr_size) \
	((val < arr_size) ? arr[val] : "UNKNOWN")
#define GET_STR_STR_ENTRY_INT(arr,val1,val2,arr_size1,arr_size2) \
	((0 <= val1 && val1 < arr_size1 && 0 <= val2 && val2 < arr_size2) \
	? arr[val1][val2] : "UNKNOWN")
#define GET_STR_STR_ENTRY_UNS(arr,val1,val2,arr_size1,arr_size2) \
	((val1 < arr_size1 && val2 < arr_size2) ? arr[val1][val2] : "UNKNOWN")
#define GET_INT_ENTRY_INT(arr,val,arr_size) \
	((0 <= val && val < arr_size) ? arr[val] : -1)
#define GET_INT_ENTRY_UNS(arr,val,arr_size) \
	((val < arr_size) ? arr[val] : -1)


	if (LINE_DCS(lp)) {
		if (pbEcmYN) { *pbEcmYN = GET_INT_ENTRY_UNS(ecm_vals, LINE_DCS(lp)->Error_Correction_Mode, NUM_ECM_VALS); }
		if (pszFormat) snprintf(pszFormat, MAX_SIZE_32, "%s", GET_STR_STR_ENTRY_UNS(fmt_names, LINE_DCS(lp)->MMR, LINE_DCS(lp)->TwoD_Coding, NUM_FMT_NAMES1, NUM_FMT_NAMES2));
	}
	if (pszSpeed) snprintf(pszSpeed, MAX_SIZE_64, "%s", GET_STR_ENTRY_UNS(bit_rates,fres->initial_bit_rate,	NUM_BIT_RATES));
	if (pszMediaType) snprintf(pszMediaType, MAX_SIZE_64, "%s", GET_STR_ENTRY_UNS(media_type_names,fres->media_type, NUM_MEDIA_TYPE_NAMES));
	if (pszFinalPhase) snprintf(pszFinalPhase, MAX_SIZE_64, "%s", GET_STR_ENTRY_UNS(term_phase_names,fres->termination_phase, NUM_TERM_PHASE_NAMES));
}








/****************************************************************
*        NAME 		: void Brkt_GetCallInfo(CALL_RES* phCallRes, char* pszCalled, char* pszCalling, char* pszSipCallId)
* DESCRIPTION 	    : 연결된 호 정보를 구한다.
*       INPUT 	    : CALL_RES* phCallRes : 호 연결 정보	  
*      OUTPUT       : char* pszCalled : 
*					  char* pszCalling : 
*					  char* pszSipCallId : 
*     RETURNS 		: None
*    CAUTIONS 		: BRKT SR140
*	   EDITOR 		: CGLEE
* MODIFY DATE 	    : 2024.02.03
****************************************************************/
void Brkt_GetCallInfo(CALL_RES* phCallRes, char* pszCalled, const int nCalledLen, char* pszCalling, const int nCallingLen, char* pszSipCallId, const int nSipCallIdLen)
{
	if(!phCallRes) { return; }

	if (strlen(phCallRes->called_party_number)) {
		if (pszCalled && nCalledLen > 0) snprintf(pszCalled, nCalledLen, "%s", phCallRes->called_party_number);
	}

	if (strlen(phCallRes->calling_party_number)) {
		if (pszCalling && nCallingLen > 0) snprintf(pszCalling, nCallingLen, "%s", phCallRes->calling_party_number);
	}

	if (strlen(phCallRes->sip_call_id)) {
		if (pszSipCallId && nSipCallIdLen > 0) snprintf(pszSipCallId, nSipCallIdLen, "%s", phCallRes->sip_call_id);
	}
}



/****************************************************************
*        NAME 		: int Brkt_ProcessCallDropRelease(BTLINE *lp, struct args_cc* pBrktCCLow)
* DESCRIPTION 	    : 호를 정리한다. 
*       INPUT 	    : BTLINE* pBTLine :   
*      OUTPUT       : int* pnBrktErrCode : res.line_status
*					  char* pszErrMsg : 
*     RETURNS 		: None
*    CAUTIONS 		: BRKT SR140
*	   EDITOR 		: CGLEE
* MODIFY DATE 	    : 2024.02.03
****************************************************************/
int Brkt_ProcessCallDropRelease(BTLINE* const pBTLine, struct args_cc hBrktArgCCLow, int* pnBrktErrCode, char* pszErrMsg, const int nErrMsgLen)
{
	if (!pszErrMsg || nErrMsgLen <= 0) {
		return(-1);
	}

	if(!pBTLine) { 
		snprintf(pszErrMsg, nErrMsgLen, "%s", "!pBTLine"); 
		return(-1); 
	}

	int nChIdx;
	//struct args_cc hBrktArgCCLow;
	BTERR bterr;




	nChIdx = LINE_UNIT_NUM(pBTLine);
	BT_ZERO(hBrktArgCCLow);
	BfvCallStatus(pBTLine, &hBrktArgCCLow); // Retrieves the channel’s current call state
	if (hBrktArgCCLow.res.status == BT_STATUS_OK && hBrktArgCCLow.state == BST_CONNECTED) {
		struct args_fax hBrktFax;
		BT_ZERO(hBrktFax);
		BfvFaxAbort(pBTLine, &hBrktFax);

		BT_ZERO(hBrktArgCCLow);
		hBrktArgCCLow.cause = IISDNcausNORML_CLR; 
		BfvCallDisconnect(pBTLine, &hBrktArgCCLow);
		if (hBrktArgCCLow.res.status != BT_STATUS_OK){
			BfvErrorMessage(pBTLine, &hBrktArgCCLow.res, &bterr);
			snprintf(pszErrMsg, nErrMsgLen, "BfvCallDisconnect() { BfvErrorMessage=(%s, %s) }", bterr.short_msg, bterr.long_msg);
			return(-1);
		}
	}

	BT_ZERO(hBrktArgCCLow);
	BfvCallWaitForRelease(pBTLine, &hBrktArgCCLow);
	if (hBrktArgCCLow.res.status != BT_STATUS_OK){
		if (pnBrktErrCode) { *pnBrktErrCode = hBrktArgCCLow.res.line_status; }
		BfvErrorMessage(pBTLine, &hBrktArgCCLow.res, &bterr);
		snprintf(pszErrMsg, nErrMsgLen, "BfvCallWaitForRelease() { BfvErrorMessage=(%s, %s) }", bterr.short_msg, bterr.long_msg);
		return(-1);
	}

	// printf ("BfvCallWaitForRelease(nChIdx=%d) \n", nChIdx, BrktArgCCLow.cause);
	//printf ("\t{ status=(%d), cause=(%d), cause_location=(%d), SIP subcause=(%d) }\n", BrktArgCCLow.res.status, BrktArgCCLow.cause, BrktArgCCLow.cause_location, BrktArgCCLow.subcause);

	return(0);		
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
* MODIFY DATE 	    : 2024.02.02
****************************************************************/
int Brkt_cbTiffPage(TFILE *phTiff, struct ifd_field* pIfd, char* pszArg)
{
	if (pIfd == NULL)
		return(0);

	return(0);
}




/****************************************************************
*        NAME 		: Brkt_FaxBeginSendTiff(BTLINE* phBTLine,...)
* DESCRIPTION 	    : 팩스를 발송하기 시작한다. 
*       INPUT 	    : struct args_fax* phBrktFax : 
*					  struct args_tiff* phBrktTif : 
*					  TFILE* phFile : 발송 문서 Handle
*					  char* pszLocalId : 
*					  char* pszHeader : Header에 작성될 기본 포멧
*					  int fEcmYN : ecm Y/N
*					  int nStartPageForSend : 멀티페이지중 시작 페이지
*					  int nPageCntOfTiff : 전체 문서 장수
*      OUTPUT       : char* pszRemoteFaxId : 상대방 팩스 id
*					  char* pszFaxHangup : T.30 hangup
*					  int* pnBrktErrCoode : 에러코드
*					  char* pszErrMsg : 에러시 
*     RETURNS 		: 0 : 성공, -1  에러
*    CAUTIONS 		: BRKT SR140 ( 실제로 이미지 전송을 하지는 않는다.)
*	   EDITOR 		: CGLEE
* MODIFY DATE 	    : 2024.02.06
****************************************************************/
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
	const int nRemoteFaxIdLen,
	char* pszFaxHangup, 
	const int nFaxHangupLen,
	int* pnBrktErrCoode,
	char* pszErrMsg, 
	const int nErrMsgLen)
{
	if (!pszErrMsg || nErrMsgLen <= 0) {
		return(-1);
	}

	if (!pszFaxHangup || nFaxHangupLen <= 0) {
		return(-1);
	}

	if (!pszRemoteFaxId || nRemoteFaxIdLen <= 0) {
		return(-1);
	}

	if(!phBTLine) { snprintf(pszErrMsg, nErrMsgLen, "%s", "!phBTLine"); return (-1); }
	if(!phBrktFax) { snprintf(pszErrMsg, nErrMsgLen, "%s", "!phBrktFax"); return (-1); }
	if(!phBrktTif) { snprintf(pszErrMsg, nErrMsgLen, "%s", "!phBrktTif"); return (-1); }
	if(!phFile) { snprintf(pszErrMsg, nErrMsgLen, "%s", "!phFile"); return (-1); }
	if(!pszLocalId || !pszHeader) { snprintf(pszErrMsg, nErrMsgLen, "%s", "!pszLocalId or !pszHeader"); return (-1); }

	
	int nCurPage;
	struct args_tiff hBrktTif;
	BTERR bterr;
	int nFaxDir = FAX_DIR_OUT;

	phBrktFax->s_tp = phFile;
	phBrktFax->local_id = pszLocalId;
	BfvFaxSetLocalId(phBTLine, phBrktFax);

	// nStartPageForSend는 1보다 크고 ,전체 페이지 수보다 작거나 같아야 한다.
	// 멀티page tif의 시작 페이지를 설정한다.
	if(nPageCntOfTiff > 1 ) {
		if( (nStartPageForSend > 1)  && (nStartPageForSend <= nPageCntOfTiff) ) {
			nCurPage = 1;
			for(;;)
			{
				if(nCurPage >= nStartPageForSend) { break; }
				//printf ("Skip This Page { nCurPage=(%d), nStartPageForSend=(%d) \n", nCurPage, nStartPageForSend);
				nCurPage++;

				phBrktTif->tp = phFile;
				phBrktTif->func = Brkt_cbTiffPage;
				BfvTiffReadIFD(phBrktTif);
			}
		}
	}

	phBrktFax->label = pszHeader;
	phBrktFax->placement = HDR_HEADER;
	phBrktFax->insert_mode = HDR_MODE_INSERT;
	phBrktFax->ecm_override = fEcmYN; 
	
	BfvFaxBeginSendTiff (phBTLine, phBrktFax); // 팩스 송신 세션 시작 / 초기화 (T.30 Phase A~B 진입)
	if (phBrktFax->res.status != BT_STATUS_OK) {
		if(phBrktFax->res.status == BT_STATUS_ERROR_HANGUP) { // //  get t.30 hangup code			
			snprintf(pszFaxHangup, nFaxHangupLen, "%s", Brkt_GetT30HangupCode(phBrktFax->res.line_status, nFaxDir));
		}
		if (pnBrktErrCoode) { *pnBrktErrCoode = phBrktFax->res.line_status; }
		BfvErrorMessage(phBTLine, &phBrktFax->res, &bterr);
		snprintf(pszErrMsg, nErrMsgLen, "BfvFaxBeginSendTiff() { BfvErrorMessage=(%s, %s) }", bterr.short_msg, bterr.long_msg);
		return (-1);
	}
	//printf("BfvFaxBeginSendTiff() \n");

	BfvFaxGetRemoteInfo(phBTLine, phBrktFax);
	if (phBrktFax->res.status != BT_STATUS_OK) {
		if(phBrktFax->res.status == BT_STATUS_ERROR_HANGUP) { // //  get t.30 hangup code			
			snprintf(pszFaxHangup, nFaxHangupLen, "%s", Brkt_GetT30HangupCode(phBrktFax->res.line_status, nFaxDir));
		}
		if (pnBrktErrCoode) { *pnBrktErrCoode = phBrktFax->res.line_status; }
		BfvErrorMessage(phBTLine, &phBrktFax->res, &bterr);
		snprintf(pszErrMsg, nErrMsgLen, "BfvFaxGetRemoteInfo() { BfvErrorMessage=(%s, %s) }", bterr.short_msg, bterr.long_msg);
		return (-1);
	}
	else {
		snprintf(pszRemoteFaxId, nRemoteFaxIdLen, "%s", phBrktFax->remote_info.remote_id );
	}

	//printf( "BfvFaxWaitForTraining\n" );
	BfvFaxWaitForTraining(phBTLine, phBrktFax);
	if (phBrktFax->res.status != BT_STATUS_OK) {
		if(phBrktFax->res.status == BT_STATUS_ERROR_HANGUP) { // //  get t.30 hangup code			
			snprintf(pszFaxHangup, nFaxHangupLen, "%s", Brkt_GetT30HangupCode(phBrktFax->res.line_status, nFaxDir));
		}
		if (pnBrktErrCoode) { *pnBrktErrCoode = phBrktFax->res.line_status; }

		BfvErrorMessage(phBTLine,&phBrktFax->res,&bterr);
		snprintf(pszErrMsg, nErrMsgLen, "BfvFaxWaitForTraining() { BfvErrorMessage=(%s, %s) }", bterr.short_msg, bterr.long_msg);
		return(-1);
	}
	return(0);
}




	/****************************************************************
	*        NAME 		: Brkt_SendFaxTiff(BTLINE* phBTLine,...)
	* DESCRIPTION 	    : 실제 이미지 전송을 시작한다.
	*       INPUT 	    : struct args_fax* phBrktFax : 
	*					  struct args_tiff* phBrktTif : 
	*					  char* pszLocalId : 
	*					  int nStartPageForSend : 멀티페이지중 시작 페이지
	*					  int nPageCntOfTiff : 전체 문서 장수
	*      OUTPUT       :
	*					  char* pszFaxHangup : T.30 hangup
	*					  int* pnBrktErrCoode : 
	*					  char* pszErrMsg : 에러시 
	*     RETURNS 		: 0 : 성공, 1 : 부분 성공, -1 : 에러 ( 한장도 성공하지 못함)
	*    CAUTIONS 		: BRKT SR140 ( 전송이 완료될때까지 기다린다.)
	*	   EDITOR 		: CGLEE
	* MODIFY DATE 	    : 2024.02.06
	****************************************************************/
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
	const int nErrMsgLen)
{
	if (!pszErrMsg || nErrMsgLen <= 0) {
		return(SENDFAX_ERROR);
	}
	if (!phBTLine || !phBrktFax || !phBrktTif || !pszLocalId) {
		snprintf(pszErrMsg, nErrMsgLen, "%s", "!phBTLine or !phBrktFax or !phBrktTif or !pszLocalId");
		return(SENDFAX_ERROR);
	}

	if(!pszFaxHangup || nFaxHangupLen<= 0) {
		snprintf(pszErrMsg, nErrMsgLen, "%s", "!pszFaxHangup || nFaxHangupLen<= 0");
		return(SENDFAX_ERROR);
	}

	struct args_tiff hBrktTif;
	BTERR bterr;
	
	char szHeader[128];

	int nSentFaxPagesCnt;
	int nFaxDir = FAX_DIR_OUT; 

	for (;;) /* for each page */
	{
		phBrktFax->combine = 0;

		// 전송할 페이지의 데이터를 읽어 들인다.
		if (BfvFaxNextPageTiff(phBTLine, phBrktFax) <= 0 ) {
			if(phBrktFax->res.status == BT_STATUS_ERROR_HANGUP) { // //  get t.30 hangup code			
				snprintf(pszFaxHangup, nFaxHangupLen, "%s", Brkt_GetT30HangupCode(phBrktFax->res.line_status, nFaxDir));
			}
			if (pnBrktErrCoode) { *pnBrktErrCoode = phBrktFax->res.line_status; }
			if (phBrktFax->res.status != BT_STATUS_OK) {
				BfvErrorMessage(phBTLine, &phBrktFax->res, &bterr);
				snprintf(pszErrMsg, nErrMsgLen, "BfvFaxNextPageTiff() { BfvErrorMessage=(%s, %s) }", bterr.short_msg, bterr.long_msg);
				// 다음 페이지가 없으므로 전송이 완료되기까지 BfvFaxEndOfDocument()에서 기다린다.
// 				BfvTiffClose(phBrktTif);
// 				return (-1);
			}
			break;
		}
		// printf("BfvFaxNextPageTiff() \n");

		if( (nStartPageForSend > 0)  && (nStartPageForSend <= nPageCntOfTiff) ) {
			memset(szHeader, 0x00, sizeof(szHeader));
			snprintf(szHeader, sizeof(szHeader), "%s :  %%y-%%m-%%d %%H:%%M, page %d/%d", pszLocalId, nStartPageForSend, nPageCntOfTiff);

			nStartPageForSend++;
		}
		else {
			memset(szHeader, 0x00, sizeof(szHeader));
			snprintf(szHeader, sizeof(szHeader), "%s :  %%y-%%m-%%d %%H:%%M, page %d", pszLocalId, nPageCntOfTiff);
		}
		phBrktFax->label = szHeader;
		phBrktFax->placement = HDR_HEADER;
		phBrktFax->insert_mode = HDR_MODE_REPLACE;
		BfvFaxHeader(phBTLine, phBrktFax);
		

		BfvFaxSendPageTiff(phBTLine, phBrktFax); // 현재 페이지의 실제 이미지 데이터 전송 (T.30 Phase C~D)
		if (phBrktFax->res.status != BT_STATUS_OK) {
			if(phBrktFax->res.status == BT_STATUS_ERROR_HANGUP) { // //  get t.30 hangup code			
				snprintf(pszFaxHangup, nFaxHangupLen, "%s", Brkt_GetT30HangupCode(phBrktFax->res.line_status, nFaxDir));
			}
			if (pnBrktErrCoode) { *pnBrktErrCoode = phBrktFax->res.line_status; }
			BfvErrorMessage(phBTLine, &phBrktFax->res, &bterr);
			snprintf(pszErrMsg, nErrMsgLen, "BfvFaxSendPageTiff() { BfvErrorMessage=(%s, %s) }", bterr.short_msg, bterr.long_msg);
			return(SENDFAX_ERROR);
		}
		//printf("BfvFaxSendPageTiff() { %s } \n", szHeader);
	}

	//printf("BfvFaxEndOfDocument() \n");
	// 발송이 끝날때 까지 기다린다.
	if (BfvFaxEndOfDocument(phBTLine, phBrktFax) < 0) {
		if(phBrktFax->res.status == BT_STATUS_ERROR_HANGUP) { // //  get t.30 hangup code			
			snprintf(pszFaxHangup, nFaxHangupLen, "%s", Brkt_GetT30HangupCode(phBrktFax->res.line_status, nFaxDir));
		}
		if (pnBrktErrCoode) { *pnBrktErrCoode = phBrktFax->res.line_status; }
		BfvErrorMessage(phBTLine, &phBrktFax->res, &bterr);

		snprintf(pszErrMsg, nErrMsgLen, "BfvFaxEndOfDocument() 실패 { status=(%d), line_status=(%d), long_msg=(%s, %s) }", 
			phBrktFax->res.status, phBrktFax->res.line_status, bterr.short_msg, bterr.long_msg);
		return(SENDFAX_ERROR);
	}

	return (SENDFAX_COMPLITE);
}




/****************************************************************
*        NAME 		: Brkt_IncommingCallReject(BTLINE* phBTLine,...)
* DESCRIPTION 	    : 팩스 수신신 특정 원인으로 호를 리젝트 할 경우 
*       INPUT 	    : BTLINE* phBTLine :  
*					  int nCause : 1(결번), 2(서비스 번호 변경) - 여기서는 2개 정도만 사용한다..
*      OUTPUT       : int* pnBrktErrCode : 
*					  char* pszErrMsg : 에러시 
*     RETURNS 		: 0 : 성공, -1 : 에러
*    CAUTIONS 		: BRKT SR140
*	   EDITOR 		: CGLEE
* MODIFY DATE 	    : 2024.02.06
****************************************************************/
int Brkt_IncommingCallReject(BTLINE* const phBTLine, int nCause, int* pnBrktErrCode, char* pszErrMsg, const int nErrMsgLen)
{
	if (!pszErrMsg || nErrMsgLen <= 0) { return (-1); }
	if(!phBTLine) { snprintf(pszErrMsg, nErrMsgLen, "%s", "!phBTLine"); return (-1); }

	struct args_cc hBrktCCLow;
	BTERR bterr;

	BT_ZERO(hBrktCCLow);


	if(nCause == UNALOCATE_NUM) { // DID를 사용하지 않을 경우 
		hBrktCCLow.cause = IISDNcausUNALOC_NUM;
	}
	else if(nCause == SERVICENUM_CHANGED)  {
		hBrktCCLow.cause = IISDNcausNUM_CHANGED; // ISDN cause code 22 (0x16)
	}
	else {
		hBrktCCLow.cause = IISDNcausNORML_CLR;
	}
	hBrktCCLow.timeout = 0;

	BfvCallReject(phBTLine, &hBrktCCLow);
	if (hBrktCCLow.res.status != BT_STATUS_OK) {	
		if (pnBrktErrCode) { *pnBrktErrCode = hBrktCCLow.res.line_status; }
		BfvErrorMessage(phBTLine,&hBrktCCLow.res, &bterr);
		snprintf(pszErrMsg, nErrMsgLen, "BfvCallReject() { BfvErrorMessage=(%s, %s) }", bterr.short_msg, bterr.long_msg);
		return(-1);
	}
	return(0);
	//printf( "BfvCallReject() { cause=(%d) } \n", args_cc_low.cause );
}



/****************************************************************
*        NAME 		: void Brkt_TiffFileClose(TFILE* pFile)
* DESCRIPTION 	    : 송수신용으로 Open된 Tif Handle을 close한다. 
*       INPUT 	    : TFILE* pFile :  Open된 tif handle
*      OUTPUT       : None
*     RETURNS 		: None
*    CAUTIONS 		: BRKT SR140
*	   EDITOR 		: CGLEE
* MODIFY DATE 	    : 2024.02.06
****************************************************************/
void Brkt_TiffFileClose(struct args_tiff hBrktTif, TFILE* pFile)
{
	if(!pFile) { return; }

	//struct args_tiff hBrktTif;

	BT_ZERO(hBrktTif);
	hBrktTif.tp = pFile;
	BfvTiffClose(&hBrktTif);
}






/****************************************************************
*        NAME 		 : Brkt_WaitCall(BTLINE* phBTLine,...)
* DESCRIPTION		 : 전화가 오기를 기다린다.
*       INPUT 	     : BTLINE* phBTLine :  
*					  int nWaitRingTimeOut : event queue에 ring 이벤트가 있는지 대기하는 시간( 이시간이 지나면 'WAIT_FOR_CALL_TIMEOUT' 발생
*      OUTPUT       : char* pszAni : 발신자 번호
*					  char* pszDnis : 수신자 번호
*					  char* pszSipCallId : sip의 경우 call id 
*					  char* pszErrMsg : 에러시 
*     RETURNS 		: 0 : 성공, -1 : 에러
*    CAUTIONS 		: BRKT SR140
*	   EDITOR 		: CGLEE
* MODIFY DATE 	    : 2024.02.08
****************************************************************/
int Brkt_WaitCall(BTLINE* const phBTLine, struct args_cc hBrktCCLow, int nWaitRingTimeOut, char* pszAni, char* pszDnis, char* pszSipCallId, char* pszErrMsg, const int nErrMsgLen)
{
	if (!pszErrMsg || nErrMsgLen <= 0) {
		return(WAITCALL_ERR);
	}
	if (!phBTLine) {
		snprintf(pszErrMsg, nErrMsgLen, "%s", "!phBTLine");
		return(WAITCALL_ERR);
	}

	// sip invite를 nWaitRingTimeOut(ms) 동안 기다린다.
	// (Brkt_SetRingDetect(RING_STATIC_ON)은 대기 루프 진입 전 1회만 호출)
	BT_ZERO(hBrktCCLow);
	hBrktCCLow.timeout = nWaitRingTimeOut;
	BfvCallWaitForSetup(phBTLine, &hBrktCCLow);
	if (hBrktCCLow.res.status == BT_STATUS_OK) {
		if(hBrktCCLow.res.line_status == WAIT_FOR_CALL_TIMEOUT) {
			snprintf(pszErrMsg, nErrMsgLen, "BfvCallWaitForSetup() { nWaitRingTimeOut=(%d) }", nWaitRingTimeOut );
			return(WAITCALL_TIMEOUT); // timeout
		}
		else {	
			Brkt_GetCallInfo(&hBrktCCLow.cres, pszDnis, MAX_DID, pszAni, MAX_DID, pszSipCallId, MAX_DID);
			return(WAITCALL_RINGDETECT);
		}
	}
	else if (hBrktCCLow.res.status == BT_STATUS_TIMEOUT) {
		snprintf(pszErrMsg, nErrMsgLen, "BfvCallWaitForSetup() { status == BT_STATUS_TIMEOUT }");
		return(WAITCALL_TIMEOUT); // timeout
	}
	else {
		snprintf(pszErrMsg, nErrMsgLen, "BfvCallWaitForSetup() { status == %d(%s) }", hBrktCCLow.res.status, Brkt_GetBchStateName(hBrktCCLow.res.status) );
		return(WAITCALL_UNEXPECTED); // 예상하지 못한 경우
	}
}


/****************************************************************
*        NAME 		 : Brkt_AnswerCall(BTLINE* phBTLine,...)
* DESCRIPTION : 전화받기를 시도한다.
*       INPUT 	     : BTLINE* phBTLine :  
*					  int fFaxTransportProtocol : rto or t38
*      OUTPUT       : int* pnIsdnCause : isdn cause
*								 int* pnSipCause 	: sip cause 							
*								 char* pszErrMsg : 에러시 
*     RETURNS 		: ANSWERCALL_SUCCESS(0) : 성공, ANSWERCALL_ERR(-1) : 에러
*    CAUTIONS 		: BRKT SR140
*	   EDITOR 		: CGLEE
* MODIFY DATE 	    : 2024.02.08
****************************************************************/
int Brkt_AnswerCall(BTLINE* const phBTLine, int fFaxTransportProtocol ,int* pnIsdnCause,  int* pnSipCause,  char* pszErrMsg, const int nErrMsgLen)
{
	if (!pszErrMsg || nErrMsgLen <= 0) {
		return(ANSWERCALL_ERR);
	}
	if (!phBTLine) {
		snprintf(pszErrMsg, nErrMsgLen, "%s", "!phBTLine");
		return(ANSWERCALL_ERR);
	}

	BTERR bterr;
	

	// Answering Start
	struct args_cc hBrktCCLow;
	BT_ZERO(hBrktCCLow);
	BfvCallAccept (phBTLine, &hBrktCCLow);

	// Wait for Inbound Connect
	BT_ZERO(hBrktCCLow);
	if (fFaxTransportProtocol == FAX_TRANSPORT_PROTOCOL_RTP_ONLY) {
		hBrktCCLow.per_call_fax_transport_protocol = PER_CALL_FAX_TRANSPORT_PROTOCOL_RTP_ONLY;
	}
	else if (fFaxTransportProtocol == FAX_TRANSPORT_PROTOCOL_RTP) {
		hBrktCCLow.per_call_fax_transport_protocol = PER_CALL_FAX_TRANSPORT_PROTOCOL_RTP_PREFERRED;
	}
	else {
		hBrktCCLow.per_call_fax_transport_protocol = PER_CALL_FAX_TRANSPORT_PROTOCOL_DEFAULT;
	}
	hBrktCCLow.call_protocol_code = CALL_PROTOCOL_FAX;
	hBrktCCLow.timeout = 1000; 
	BfvCallWaitForAccept(phBTLine, &hBrktCCLow);
	if (hBrktCCLow.res.status == BT_STATUS_OK ) {
		return(ANSWERCALL_SUCCESS);
	}
	else {
		BfvErrorMessage(phBTLine, &hBrktCCLow.res,&bterr);

		if (pnIsdnCause) { *pnIsdnCause = hBrktCCLow.cause; }
		if (pnSipCause) { *pnSipCause = hBrktCCLow.subcause; }

		snprintf(pszErrMsg, nErrMsgLen, "BfvCallWaitForAccept() { BfvErrorMessage=(%s, %s), isdn cause=(%d), sip cause=(%d)  }", 
			bterr.short_msg, bterr.long_msg, hBrktCCLow.cause, hBrktCCLow.subcause);
		return(ANSWERCALL_ERR);
	}	
}






/****************************************************************
*        NAME 		: Brkt_FaxBeginRcvTiff(BTLINE* phBTLine,...)
* DESCRIPTION 	    : 팩스를 수신하기 시작한다. 
*       INPUT 	    : BTLINE* phBTLine : 
*					  struct args_tiff* phBrktTif : 
*					  TFILE* phFile : 발송 문서 Handle
*					  char* pszLocalId : 
*					  int fEcmYN : ecm Y/N
*					  int nRemoteFaxIdLen : 
*					  int nFaxHangupLen :
*					  int nErrMsgLen : 
*      OUTPUT       : char* pszRemoteFaxId : 상대방 팩스 id
*					  char* pszFaxHangup : T.30 hangup
*					  int* pnBrktErrCoode : 에러코드
*					  char* pszErrMsg : 에러시 
*     RETURNS 		: 0 : 성공, -1  에러
*    CAUTIONS 		: BRKT SR140 ( 실제로 이미지 전송을 하지는 않는다.)
*	   EDITOR 		: CGLEE
* MODIFY DATE 	    : 2024.02.06
****************************************************************/
int Brkt_FaxBeginRcvTiff(BTLINE* const phBTLine, 
	struct args_fax* phBrktFax, 
	TFILE* phFile, 
	char* pszLocalId,
	int fEcmYN,
	char* pszRemoteFaxId,
	const int nRemoteFaxIdLen, 
	char* pszFaxHangup,
	const int nFaxHangupLen, 
	int* pnBrktErrCoode,
	char* pszErrMsg,
	const int nErrMsgLen)
{
	if (!pszErrMsg || nErrMsgLen <= 0) {
		return(-1);
	}
	if (!phBTLine || !phBrktFax || !phFile || !pszLocalId) {
		snprintf(pszErrMsg, nErrMsgLen, "%s", "!phBTLine or !phBrktFax or !phFile or !pszLocalId");
		return(-1);
	}

	if (!pszFaxHangup || nFaxHangupLen <= 0) {
		snprintf(pszErrMsg, nErrMsgLen, "%s", "!pszFaxHangup || nFaxHangupLen <= 0");
		return(-1);
	}


	if(!pszRemoteFaxId || nRemoteFaxIdLen <= 0) {
		snprintf(pszErrMsg, nErrMsgLen, "%s", "!pszRemoteFaxId || nRemoteFaxIdLen <= 0");
		return(-1);
	}

	BTERR bterr;

	int nFaxDir = FAX_DIR_IN;

	phBrktFax->r_tp = phFile;
	phBrktFax->local_id = pszLocalId;
	BfvFaxSetLocalId(phBTLine, phBrktFax);
	
	phBrktFax->ecm_override = fEcmYN; 

	if (BfvFaxBeginReceive(phBTLine, phBrktFax) < 0) {
		if(phBrktFax->res.status == BT_STATUS_ERROR_HANGUP) { // //  get t.30 hangup code			
			snprintf(pszFaxHangup, nFaxHangupLen, "%s", Brkt_GetT30HangupCode(phBrktFax->res.line_status, nFaxDir));
		}
		if (pnBrktErrCoode) { *pnBrktErrCoode = phBrktFax->res.line_status; }

		BfvErrorMessage(NULL, &phBrktFax->res, &bterr);
		snprintf(pszErrMsg, nErrMsgLen, "BfvFaxBeginReceive() { BfvErrorMessage=(%s, %s) }", bterr.short_msg, bterr.long_msg);
		return(-1);
	}

	BfvFaxGetRemoteInfo(phBTLine, phBrktFax);
	if (phBrktFax->res.status != BT_STATUS_OK) {
		if(phBrktFax->res.status == BT_STATUS_ERROR_HANGUP) { // //  get t.30 hangup code			
			snprintf(pszFaxHangup, nFaxHangupLen, "%s", Brkt_GetT30HangupCode(phBrktFax->res.line_status, nFaxDir));
		}
		if (pnBrktErrCoode) { *pnBrktErrCoode = phBrktFax->res.line_status; }

		BfvErrorMessage(phBTLine, &phBrktFax->res,&bterr);
		snprintf(pszErrMsg, nErrMsgLen, "BfvFaxGetRemoteInfo() { BfvErrorMessage=(%s, %s) }", bterr.short_msg, bterr.long_msg);
		return(-1);
	}

	snprintf(pszRemoteFaxId, nRemoteFaxIdLen,  "%s",  phBrktFax->remote_info.remote_id );
	
	BfvFaxWaitForTraining(phBTLine, phBrktFax);
	if (phBrktFax->res.status != BT_STATUS_OK) {
		if(phBrktFax->res.status == BT_STATUS_ERROR_HANGUP) { // //  get t.30 hangup code			
			snprintf(pszFaxHangup, nFaxHangupLen, "%s", Brkt_GetT30HangupCode(phBrktFax->res.line_status, nFaxDir));
		}
		if (pnBrktErrCoode) { *pnBrktErrCoode = phBrktFax->res.line_status; }

		BfvErrorMessage(phBTLine, &phBrktFax->res,&bterr);
		snprintf(pszErrMsg, nErrMsgLen, "BfvFaxWaitForTraining() { BfvErrorMessage=(%s, %s) }", bterr.short_msg, bterr.long_msg);
		return(-1);
	}

	return(0);
}



/****************************************************************
*        NAME 		: Brkt_RcvFaxTiff(BTLINE* phBTLine,...)
* DESCRIPTION 	    : 실제 이미지 수신을 시작한다.
*       INPUT 	    : struct args_fax* phBrktFax : 
*					  struct args_tiff* phBrktTif : 
*					  TFILE* phFile : 
*      OUTPUT       : 
*					  char* pszFaxHangup : T.30 hangup
*					  int* pnBrktErrCoode : 
*					  char* pszErrMsg : 에러시 
*     RETURNS 		: 0 : 성공, 1 : 부분 성공, -1 : 에러 ( 한장도 성공하지 못함)
*    CAUTIONS 		: BRKT SR140 ( 전송이 완료될때까지 기다린다.)
*	   EDITOR 		: CGLEE
* MODIFY DATE 	    : 2024.02.06
****************************************************************/
int Brkt_RcvFaxTiff(BTLINE* const phBTLine, 
	struct args_fax* phBrktFax,
	TFILE* phFile,
	char* pszFaxHangup,
	const int nFaxHangupLen,
	int* pnBrktErrCoode,
	char* pszErrMsg,
	const int nErrMsgLen)
{
	if (!pszErrMsg || nErrMsgLen <= 0) {
		return(RCVFAX_ERROR);
	}
	if (!phBTLine || !phBrktFax || !phFile) {
		snprintf(pszErrMsg, nErrMsgLen, "%s", "!phBTLine or !phBrktFax or !phFile");
		return(RCVFAX_ERROR);
	}

	if (!pszFaxHangup || nFaxHangupLen <= 0) {
		snprintf(pszErrMsg, nErrMsgLen, "%s", "!pszFaxHangup || nFaxHangupLen <= 0");
		return(RCVFAX_ERROR);
	}

	BTERR bterr;
	int nFaxDir = FAX_DIR_IN; 

	int nContinue;

	do
	{
		phBrktFax->r_tp = phFile;
		nContinue = BfvFaxRcvPageTiff(phBTLine, phBrktFax);
		if (nContinue < 0) {
			if(phBrktFax->res.status == BT_STATUS_ERROR_HANGUP) { // //  get t.30 hangup code			
				snprintf(pszFaxHangup, nFaxHangupLen, "%s", Brkt_GetT30HangupCode(phBrktFax->res.line_status, nFaxDir));
			}
			if (pnBrktErrCoode) { *pnBrktErrCoode = phBrktFax->res.line_status; }

			BfvErrorMessage(phBTLine, &phBrktFax->res, &bterr);
			snprintf(pszErrMsg, nErrMsgLen, "BfvFaxRcvPageTiff() { BfvErrorMessage=(%s, %s) }", bterr.short_msg, bterr.long_msg);
			return(RCVFAX_ERROR);
		}
	}
	while ( nContinue );
        

	if (BfvFaxEndReception(phBTLine, phBrktFax) < 0) {
		if(phBrktFax->res.status == BT_STATUS_ERROR_HANGUP) { // //  get t.30 hangup code			
			snprintf(pszFaxHangup, nFaxHangupLen, "%s", Brkt_GetT30HangupCode(phBrktFax->res.line_status, nFaxDir));
		}
		if (pnBrktErrCoode) { *pnBrktErrCoode = phBrktFax->res.line_status; }
		BfvErrorMessage(phBTLine, &phBrktFax->res, &bterr);
		snprintf(pszErrMsg, nErrMsgLen, "BfvFaxEndReception() { BfvErrorMessage=(%s, %s) }", bterr.short_msg, bterr.long_msg);
		return(RCVFAX_ERROR);
	}

	return (RCVFAX_COMPLITE);
}


/****************************************************************
*        NAME 		: void Brkt_FaxPagesFree(FAX_RES* pFaxRes, int* pnSuccessPages)
* DESCRIPTION 	    : 팩스Page정보를 위해 할당된 메모리 Free 및 page수를 구한다.
*       INPUT 	    : FAX_RES* pFaxRes
*      OUTPUT       : int* pnSuccessPages : 송/수신 성공한 page수					  
*     RETURNS 		: None
*    CAUTIONS 		: BRKT SR140 
*	   EDITOR 		: CGLEE
* MODIFY DATE 	    : 2024.02.21
****************************************************************/
void Brkt_FaxPagesFree(FAX_RES* pFaxRes, int* pnSuccessPages)
{
	PAGE_RES *pageres;
	PAGE_RES *temp;
	int nPages;

	nPages=0;
	

	if(!pFaxRes) { 
		if (pnSuccessPages) { *pnSuccessPages = nPages; }
		return; 
	}

	

	// loop down the page res list
	pageres = pFaxRes->reslist_head;
	while (pageres)
	{
		nPages++;
		
		temp = pageres;
		pageres = pageres->next;
#ifdef MILL_DLL
		_dll_free(temp);
#else
		free(temp);
#endif
	}
	if (pnSuccessPages) { *pnSuccessPages = nPages; }
}


/****************************************************************
*        NAME 		: Brkt_DiableLoopCurrentDetect(BTLINE* phBTLine, struct args_telephone hBrktTel)
* DESCRIPTION 	    : 팩스중 loopcurrent detect를 disable시킨다.(pri disconnect가 발생하더라도 팩스 timeout이 발생할때까지 끊아지지 않는다.)
*       INPUT 	    : BTLINE* phBTLine
*                     struct args_telephone hBrktTel :
*      OUTPUT       : None					  
*     RETURNS 		: None
*    CAUTIONS 		: BRKT SR140 : You must call this function after the call has been established and before calling any fax or voice functions
*					  팩스를 빨리 끊고 싶으면 이 함수를 호출하지 말아야 한다.
*	   EDITOR 		: CGLEE
* MODIFY DATE 	    : 2024.02.21
****************************************************************/
void Brkt_DiableLoopCurrentDetect(BTLINE* const phBTLine, struct args_telephone hBrktTel)
{
	if (!phBTLine) { return; }
	BT_ZERO(hBrktTel);
	BfvLoopCurrentDetectDisable(phBTLine, &hBrktTel);
}




char* Brkt_PrintFaxMode(const int nMode)
{
	switch(nMode)
	{
	case MAX_SPEED_4800: return("MODULATION_V27 : Max4800");
	case MAX_SPEED_9600: return("MODULATION_V29 : Max9600");
	case MAX_SPEED_14400: return("MODULATION_V17 : Max14400");
	case MAX_SPEED_33600: return("MODULATION_V34 : Max33600");
	default: return("UnDefined");
	}
}



char* Brkt_PrintEncode(const int nEncodeType)
{
	switch(nEncodeType)
	{
	case LINECOMPR_MH: return("LINECOMPR_MH");
	case LINECOMPR_MR_MH: return("LINECOMPR_MR_MH");
	case LINECOMPR_MMR_MR_MH: return("LINECOMPR_MMR_MR_MH");
	case LINECOMPR_MMR_MH: return("LINECOMPR_MMR_MH");
	case LINECOMPR_ANY: return("LINECOMPR_ANY");
	default: return("UnDefined");
	}
}



/****************************************************************
*        NAME 		: char* Brkt_PrintConfirmValues(int nConf)
* DESCRIPTION 	    : 마지막 T.30 Value값 프린트
*       INPUT 	    : int nConf : value값	  
*      OUTPUT       : None
*     RETURNS 		: char* value string
*    CAUTIONS 		: BRKT SR140
*	   EDITOR 		: CGLEE
* MODIFY DATE 	    : 2024.02.03
****************************************************************/
char* Brkt_PrintConfirmValues(const int nConf)
{
	switch (nConf)
	{
	case FSK_MCF_1:
	case FSK_MCF_2:
		return("MCF");
	case FSK_RTN_1:
	case FSK_RTN_2:
		return("RTN");
	case FSK_RTP_1:
	case FSK_RTP_2:
		return("RTP");
	case FSK_PIN_1:
	case FSK_PIN_2:
		return("PIN");
	case FSK_PIP_1:
	case FSK_PIP_2:
		return("PIP");
	case FSK_ERR_1:
	case FSK_ERR_2:
		return("ERR");
	default:
		return("?");
	}
}


/****************************************************************
*        NAME 		: char* Brkt_GetBchStateName(int nCallState)
* DESCRIPTION 	    : B-Channel states Name
*       INPUT 	    : int nCallState : Bch 상태 값	  
*      OUTPUT       : None
*     RETURNS 		: char* 
*    CAUTIONS 		: BRKT SR140
*	   EDITOR 		: CGLEE
* MODIFY DATE 	    : 2024.02.06
****************************************************************/
char* Brkt_GetBchStateName(const int nCallState)
{
	switch(nCallState)
	{
	case BST_IDLE: return("BST_IDLE");
	case BST_DIAL: return("BST_DIAL");
	case BST_DIAL_COMPLETE: return("BST_DIAL_COMPLETE");
	case BST_ALERTING: return("BST_ALERTING");
	case BST_WAIT_FOR_CALL: return("BST_WAIT_FOR_CALL");
	case BST_CALL_DETECTED: return("BST_CALL_DETECTED");
	case BST_CONNECTED: return("BST_CONNECTED");
	case BST_CLEAR_CALL: return("BST_CLEAR_CALL");
	case BST_DOWN: return("BST_DOWN");
	default: return("BST_UnKnown");
	}
}



//=========================================================================
//		  NAME : char * Brkt_PrintPRICauseVaule(int causeVal)
// DESCRIPTION : cause value값의 정의를 print한다.ㅜ 
//		 INPUT : int causeVal : q.931 casue value 
//		OUTPUT : None
//	   RETURNS : char *
//=========================================================================
char* Brkt_PrintPRICauseVaule(const int causeVal)
{
	switch(causeVal)
	{
		// Normal event (001)
	case 1:			return("Normal event : Unallocated(unsigned)number");					break;
	case 2:			return("Normal event : no route to specified transit network");			break;
	case 3:			return("Normal event : no route to destination");					break;
	case 4:			return("Normal event : Unallocated(unsigned)numbe");					break;
		//		case 5:			return("channel unacceptabl");					break;
	case 6:			return("Normal event : channel unacceptable");					break;
	case 7:			return("Normal event : call awarded and being delivered in an extablished channel");					break;

	case 16:		return("Normal event : normal call clearing");					break;
	case 17:		return("Normal event : user busy");					break;
	case 18:		return("Normal event : no user responding");					break;
	case 19:			return("Normal event : no answer from user(user alerted)");					break;
	case 21:		return("Normal event : call rejected");					break;
	case 22:		return("Normal event : number changed");					break;
	case 26:		return("Normal event : non-selected user clearing");					break;
	case 27:		return("Normal event : destination out of order");					break;
	case 28:		return("Normal event : invalid number format(address incomplete)");					break;
	case 29:		return("Normal event : facility rejected");					break;
	case 30:		return("Normal event : response to STATUSENQUIRY");					break;
	case 31:		return("Normal event : normal,unspecified");					break;


		// Resource unavailable (010)
	case 34:		return("Resource unavailable : no circuit/channel available");					break;
	case 38:		return("Resource unavailable : :network out of order");			break;
	case 41:		return("Resource unavailable : temporary failure");					break;
	case 42:		return("Resource unavailable : switching equipment congestion");					break;
	case 43:		return("Resource unavailable : access information discarded");					break;
	case 44:		return("Resource unavailable : requested circuit/channel not available");					break;
	case 47:		return("Resource unavailable : resource unavailable,unspecified");					break;

		// Service or option not available (011)
	case 49:		return("Service or option not available : Quality of Service not available");					break;
	case 50:		return("Service or option not available : requested facility no subscribed");					break;
	case 57:		return("Service or option not available : bearer capability not authorized");					break;
	case 58:		return("Service or option not available : bearer capability not presently available");					break;
	case 63:		return("Service or option not available : service or option not available,unspecified");					break;

		// Service or option not implemented (100)
	case 65:		return("Service or option not implemented : bearer capability not implemented");					break;
	case 69:		return("Service or option not implemented : requestedfacilitynotimplemented");					break;
	case 70:		return("Service or option not implemented : only restricted digital information bearer capability is available");					break;
	case 79:		return("Service or option not implemented : service or option not implemented,unspecified");					break;

		// Invalidmessage(e.gparameteroutofrange) (101)
	case 81:		return("Invalid message : invalidcallreferencevalue");					break;
	case 82:		return("Invalid message : identified channel does not exist");					break;
	case 83:		return("Invalid message : a suspended call exists,but this call identity does not resume");					break;
	case 84:		return("Invalid message : call identity in use");					break;
	case 85:		return("Invalid message : no call suspended");					break;
	case 86:		return("Invalid message : call having the requested call identity has been cleared");					break;
	case 88:		return("Invalid message : incompatible destination");					break;
	case 91:		return("Invalid message : invalid transit network selection");					break;
	case 95:		return("Invalid message : invalid message,unspecified");					break;
	case 96:		return("Invalid message : mandatory information element is missing");					break;

		// Protocol error(e.g unknown message) (110)
	case 97:		return("Protocol error : :message type non-existent or not implemented");					break;
	case 98:		return("Protocol error : message not compatible with call state ");					break;
	case 99:		return("Protocol error : information element non-existen or not implemented ");					break;
	case 100:		return("Protocol error : invalid information element contents");					break;
	case 101:		return("Protocol error : message not compatible with call state");					break;
	case 102:		return("Protocol error : recovery on timer expiry");					break;
	case 111:		return("Protocol error : protocol error,unspecified");					break;
	case 127:		return("Protocol error : Interworking, unspecified") ;					break;

	default:
		return ("Undefined Cause Value ");
	}
}



/****************************************************************
*        NAME 		: char* Brkt_PrintDisDcsResolution(int nValue)
* DESCRIPTION : dis / dcs의 Resolution 값 
*       INPUT 	    : int nValue : dis / dcs의 Resolution 값 
*      OUTPUT       : None
*     RETURNS 		: char* 
*    CAUTIONS 		: BRKT SR140
*	   EDITOR 		: CGLEE
* MODIFY DATE 	    : 2024.02.06
****************************************************************/
char* Brkt_PrintDisDcsResolution(const int nValue)
{
	switch(nValue) 
	{
	case 0: return ("200Hx100V");
	case 1: return ("200Hx200V");
	case 2: return ("200Hx400V");
	case 3: return ("300Hx300V");
	case 4: return ("400Hx400V");
	case 5: return ("600Hx600V");
	case 6: return ("1200Hx1200V");
	case 7: return ("300Hx600V");
	case 8: return ("400Hx800V");
	case 9: return ("600Hx1200V");
	case 10: return ("100Hx100V");
	default: return("UnKnown");
	}
}


char* Brkt_PrintDcsBitRate(const int nValue)
{
	switch(nValue) 
	{
	case 0: return ("2400 V.27");
	case 1: return ("4800 V.27");

	case 2: return ("7200 V.29");
	case 3: return ("9600 V.29");

	case 4: return ("7200 V.17");
	case 5: return ("9600 V.17");
	case 6: return ("12000 V.17");
	case 7: return ("14400 V.17");

	case 8: return ("12000 V.33");
	case 9: return ("14400 V.33");

	case 10: return ("2400 V.34");
	case 11: return ("4800 V.34 ");
	case 12: return ("7200 V.34");
	case 13: return ("9600 V.34");
	case 14: return ("12000 V.34");
	case 15: return ("14400 V.34");
	case 16: return ("16800 V.34");
	case 17: return ("19200 V.34");
	case 18: return ("21600 V.34");
	case 19: return ("24000 V.34");
	case 20: return ("26400 V.34");
	case 21: return ("28800 V.34 ");
	case 22: return ("31200 V.34");
	case 23: return ("33600 V.34");
	default: return("UnKnown");
	}

}


char* Brkt_PrintDisBitRate(const int nValue)
{
	switch(nValue) 
	{
	case 0: return ("2400 bit/s only     (V.27 ter fallback mode)");
	case 1: return ("4800 or 2400 bit/s  (V.27 ter)");
	case 2: return ("9600 or 7200 bit/s  (V.29)");
	case 3: return (" 9600, 7200, 4800 or 2400 (V.27 ter and V.29)");
	case 4: return ("14400, 12000, 9600, 7200, 4800 or 2400 (V.27 ter, V.29, and V.33) ");
	case 5: return ("14400, 12000, 9600, 7200, 4800 or 2400 (V.27 ter, V.29, V.33, and V.17)");
	case 6: return ("33600, 31200,.or 2400 (V.34)");
	case 255: return ("Invalid specification");

	default: return("UnKnown");
	}
}


char* Brkt_PrintDisDcsWidth(const int nValue)
{
	switch(nValue) 
	{
	case 0: return ("1728 pixels in 215 mm (A4)");
	case 1: return ("1728 pixels in 215 mm and  2048 pixels in 255 mm (B4)");
	case 2: return ("1728 pixels in 215 mm and 2048 pixels in 255 mm and 2432 pixels in 303 mm (A3)");
	case 3: return ("1216 pixels in 151 mm");
	case 4: return ("864 pixels in 107 mm");
	case 5: return ("1728 pixels in 151 mm");
	case 6: return ("1728 pixels in 107 mm");
	case 255: return ("Invalid specification");

	default: return("UnKnown");
	}
}


char* Brkt_PrintDisDcsEncode(const int nValue)
{
	switch(nValue) 
	{
	case 0: return ("MH");
	case 1: return ("MR");
	case 2: return ("MMR");
	default: return("UnKnown");
	}
}


char* Brkt_PrintDcsDisEcm(const int nValue)
{
	switch(nValue) 
	{
	case 0: return ("disable");
	case 1: return (" enable, with 256 byte frames");
	case 2: return (" enable, with 64 byte frames");
	default: return("UnKnown");
	}
}



//=========================================================================
//		  NAME : char* Brkt_GetT30HangupCode(int nLineStatusCode, int nDir)
// DESCRIPTION : T30 Hangup-code를 구한다.
//		 INPUT : int nLineStatusCode : 
//		OUTPUT : None

// *     RETURNS 		: -1 : 실패, 0 : 성공, 1: 부분 성공
// *    CAUTIONS 		: BRKT SR140
// *	   EDITOR 		: CGLEE
// * MODIFY DATE 	    : 2024.01.26
//	****************************************************************/
char* Brkt_GetT30HangupCode(const int nLineStatusCode, const int nDir)
{

	switch(nLineStatusCode)
	{
		// Call Placement Codes
	case HNG_NORMAL_XMIT: return("HNG_NORMAL_XMIT = Normal and proper end of connection");
	case HNG_RNG_DET: return("HNG_RNG_DET = Ring detected without a successful handshake");
	case HNG_ABORT: return("HNG_ABORT = Call Aborted");
	case HNG_NO_LOOP_CURRENT: //return("HNG_NO_LOOP_CURRENT = No loop current");
	case HNG_ISDN_DISCONNECT: return("HNG_ISDN_DISCONNECT = ISDN disconnection");
		// Transmit Phase A Codes
	case HNG_T1_TIMEOUT: return("HNG_T1_TIMEOUT = No answer, T.30 T1 timeout");

	case HNG_INTERRUPT_ACK: return("HNG_INTERRUPT_ACK = No interrupt acknowledge, timeout");
	case HNG_COMM_FAULT: return("HNG_COMM_FAULT = NLoop current still present while playing recorder tone after timeout");
	case HNG_T30_HOLDUP: return("HNG_T30_HOLDUP = T.30 holdup timeout");
	case HNG_HOLDUP_DCN: return("HNG_HOLDUP_DCN = DCN received from host in receive holdup section for FAX PAD mode");
	case HNG_HOLDUP_DCN_NON_FPAD: return("HNG_HOLDUP_DCN_NON_FPAD = DCN received from host in receive holdup section for non-FAX PAD mode");
	case HNG_ERROR_INTERRUPT: return("HNG_ERROR_INTERRUPT = An error interrupt occurred");
	case HNG_INTERRUPT_OVERRUN: return("HNG_INTERRUPT_OVERRUN = The application was unable to process incoming interrupts/commands fast enough, and information was lost.");
	case HNG_UNEXPECTED_IRSDONE: return("HNG_UNEXPECTED_IRSDONE = The channel generated an unexpected 03 (reset done) or 7F interrupt, indicating the existence of a firmware or hardware problem");
	case HNG_IOCTL_ERROR: return("HNG_IOCTL_ERROR = An Bfv API command to the driver returned an error value, indicating that the driver or the operating system detected an erro");
	case HNG_OVERLAY_DLOAD_ERR: return("HNG_OVERLAY_DLOAD_ERR = Error reported at termination of fax overlay download");
	case HNG_MAX_TIMEOUT: return("HNG_MAX_TIMEOUT = Maximum timeout exceeded");
	}
	// Transmit Phase B Codes
	if(nDir == FAX_DIR_OUT) // send
	{
		switch(nLineStatusCode)
		{
		case HNG_INVAL_POLL_ATT: return("HNG_INVAL_POLL_ATT = Invalid Polling Attempt");
		case HNG_XMITB_TIMEOUT: return("HNG_XMITB_TIMEOUT = Unspecified transmit Phase B error");
		case HNG_XMITB_NORM: return("HNG_XMITB_NORM = Remote cannot receive or send");
		case HNG_XMITB_MISC: return("HNG_XMITB_MISC = COMREC error, Phase B transmit");
		case HNG_XMITB_COMREC_VCNR: return("HNG_XMITB_COMREC_VCNR = COMREC invalid command received");
		case HNG_XMITB_SE: return("HNG_XMITB_SE = RSPREC error");
		case HNG_XMITB_DCS_FTC: return("HNG_XMITB_DCS_FTC = DCS sent three times without response");
		case HNG_XMITB_DIS_FTC: return("HNG_XMITB_DIS_FTC = DIS/DTC received three times; DCS not recognized");
		case HNG_XMITB_TRAINFAIL: return("HNG_XMITB_TRAINFAIL = Failure to train");
		case HNG_XMITB_RSPREC_VCNR: return("HNG_XMITB_RSPREC_VCNR = RSPREC invalid response received");
		case HNG_XMITB_COMREC_DCN: return("HNG_XMITB_COMREC_DCN = DCN received in COMREC");
		case HNG_XMITB_RSPREC_DCN: return("HNG_XMITB_RSPREC_VCNR = DCN received in RSPREC");
		case HNG_PHASEB_INCOMPAT_FMT: return("HNG_PHASEB_INCOMPAT_FMT = Incompatible fax formats, for example, a page width mismatch");
		case HNG_XMITB_INVAL_DMACNT: return("HNG_XMITB_INVAL_DMACNT = Invalid DMA count specified for transmitter");
		case HNG_XMITB_FTM_NOECM: return("HNG_XMITB_FTM_NOECM = Binary File Transfer specified, but ECM not enabled on transmitter");
		case HNG_XMITB_INCMP_FTM: return("HNG_XMITB_INCMP_FTM = Binary File Transfer mode specified, but not supported by receiver");
		case HNG_XMITB_INCMP_EFF: return("HNG_XMITB_INCMP_EFF = Remote does not support EFF page options required by host");
		case HNG_XMITB_NOEFF: return("HNG_XMITB_INCMP_FTM = Remote does not support EFF page coding");
			// Transmit Phase D Codes
		case HNG_XMITD_RR_NORES: return("HNG_XMITD_RR_NORES = No response to RR after three tries");
		case HNG_XMITD_CTC_NORES: return("HNG_XMITB_SE = No response to CTC, or response was not CTR");
		case HNG_XMITD_T5TO_RR: return("HNG_XMITD_T5TO_RR = T5 time out since receiving first RNR");
		case HNG_XMITD_NOCONT_NSTMSG: return("HNG_XMITD_NOCONT_NSTMSG = Do not continue with next message after receiving ERR");
		case HNG_XMITD_ERRRES_EOREOP: return("HNG_XMITD_ERRRES_EOREOP = ERR response to EOR-EOP or EOR-PRI-EOP");
		case HNG_XMITD_RTN_DCN: return("HNG_XMITD_RTN_DCN = Transmitted DCN after receiving RTN");
		case HNG_XMITD_PPR_EOR: return("HNG_XMITD_PPR_EOR = EOR-MPS, EOR-EOM, EOR-NULL, EOR-PRI-MPS, or EOR-PRI-EOM sent after fourth PPR received");
		case HNG_XMITD_SE: return("HNG_XMITD_SE = RSPREC error");
		case HNG_XMITD_MPS_FTC: return("HNG_XMITD_MPS_FTC = No response to MPS, repeated three times");
		case HNG_XMITD_MPS_VCNR: return("HNG_XMITD_MPS_VCNR = Invalid response to MPS");
		case HNG_XMITD_EOP_FTC: return("HNG_XMITD_EOP_FTC = No response to EOP repeated three times");
		case HNG_XMITD_EOP_VCNR: return("HNG_XMITD_EOP_VCNR = Invalid response to EOP");
		case HNG_XMITD_EOM_FTC: return("HNG_XMITD_EOM_FTC = No response to EOM, repeated three times");
		case HNG_XMITD_EOM_VCNR: return("HNG_XMITD_EOM_VCNR = Invalid response to EOM");
		case HNG_XMITD_RSPREC_DCN: return("HNG_XMITD_RSPREC_DCN = DCN received in RSPREC");
		case HNG_XMITD_PPSNULL_NORES: return("HNG_XMITD_PPSNULL_NORES = No response received after third try for PPS-NULL");
		case HNG_XMITD_PPSMPS_NORES: return("HNG_XMITD_PPSMPS_NORES = No response received after third try for PPS-MPS");
		case HNG_XMITD_PPSEOP_NORES: return("HNG_XMITD_PPSEOP_NORES = No response received after third try for PPS-EOP");
		case HNG_XMITD_PPSEOM_NORES: return("HNG_XMITD_PPSEOM_NORES = No response received after third try for PPS-EOM");
		case HNG_XMITD_EORNULL_NORES: return("HNG_XMITD_EORNULL_NORES = No response received after third try for EOR-NULL");
		case HNG_XMITD_EORMPS_NORES: return("HNG_XMITD_EORMPS_NORES = No response received after third try for EOR-MPS");
		case HNG_XMITD_EOREOP_NORES: return("HNG_XMITD_EOREOP_NORES = No response received after third try for EOR-EOP");
		case HNG_XMITD_EOREOM_NORES: return("HNG_XMITD_EOREOM_NORES = No response received after third try for EOR-EOM");
		}
	}
	else {
		// Receive Phase B Codes
		switch(nLineStatusCode)
		{
		case HNG_RCVB_TIMEOUT: return("HNG_RCVB_TIMEOUT = Unspecified receive Phase B error");
		case HNG_RCVB_SE: return("HNG_RCVB_SE = RSPREC error");
		case HNG_RCVB_MISC: return("HNG_RCVB_MISC = COMREC error");
		case HNG_T2_PNOTREC: return("HNG_T2_PNOTREC = T.30 T2 timeout, expected page not received");
		case HNG_RCVB_T1_TIMEOUT: return("HNG_RCVB_T1_TIMEOUT = T.30 T1 timeout after EOM received");
		case HNG_NORMAL_RCV: return("HNG_NORMAL_RCV = DCN received in COMREC");
		case HNG_RCVB_RSPREC_DCN: return("HNG_RCVB_RSPREC_DCN = DCN received in RSPREC");
		case HNG_T2_TIMEOUT: return("HNG_T2_TIMEOUT = T.30 T2 timeout, expected page received");
		case HNG_RCVB_INVAL_DMACNT: return("HNG_RCVB_INVAL_DMACNT = Invalid DMA count specified for receiver");
		case HNG_RCVB_FTM_NOECM: return("HNG_RCVB_FTM_NOECM = Binary File Transfer specified, but ECM not supported by receiver");
			// Receive Phase D Codes
		case HNG_RCVD_SE_VCNR: return("HNG_RCVD_SE_VCNR = RSPREC invalid response received");
		case HNG_RCVD_COMREC_VCNR: return("HNG_RCVD_COMREC_VCNR = COMREC invalid response received");
		case HNG_RCVD_T3TO_NORESP: return("HNG_RCVD_T3TO_NORESP = T3 timeout; no local response for remote voice interrupt");
		case HNG_RCVD_T2TO: return("HNG_RCVD_T2TO = T2 timeout; no command received after responding RNR");
		case HNG_RCVD_DCN_COMREC: return("HNG_RCVD_DCN_COMREC = DCN received for command received.");
		case HNG_RCVD_COMREC_ERR: return("HNG_RCVD_COMREC_ERR = Command receive error");
		case HNG_RCVD_BLKCT_ERR: return("HNG_RCVD_BLKCT_ERR = Receive block count error in ECM mode");
		case HNG_RCVD_PGCT_ERR: return("HNG_RCVD_PGCT_ERR = Receive page count error in ECM mode");
		case HNG_RCVD_EOR: return("HNG_RCVD_EOR = EOR received in phase D");
		case HNG_RCVD_RNRTO: return("HNG_RCVD_RNRTO = Timeout while repeating RNR");
			// Phase C Codes
		case HNG_RCVC_EOL_TIMEOUT: return("HNG_RCVC_EOL_TIMEOUT = No EOL received in a 5-second period");
		case HNG_RCVC_BAD_MMR: return("HNG_RCVC_BAD_MMR = Bad MMR data received from remote");
		case HNG_RCVC_ECM_ZERO_LINES: return("HNG_RCVC_ECM_ZERO_LINES = Zero lines received from remote in ECM mode");
		default: return("HNG_UNDEFINED");
		}
	}
	return("HNG_UNDEFINED");
}




/****************************************************************
*        NAME 		: char* Brkt_GetCallProgressData(unsigned char cData)
* DESCRIPTION 	    : 호 분석 데이터
*       INPUT 	    : unsigned char cData : BfvDataCP()로부터 받은 data
*      OUTPUT       : None
*     RETURNS 		: 코드 이름
*    CAUTIONS 		: BRKT SR140
*	   EDITOR 		: CGLEE
* MODIFY DATE 	    : 2024.02.05
****************************************************************/
char* Brkt_GetCallProgressData(unsigned char cData)
{
	switch(cData)
	{
	case CS_BUSY1 : return("CS_BUSY1");
	case CS_BUSY2 : return("CS_BUSY2");
	case CS_ROBUSY : return("CS_ROBUSY");
	case CS_RECALL : return("CS_RECALL");
	case CS_CONFIRM : return("CS_CONFIRM");
	case CS_PULSE : return("CS_PULSE");
	case CS_RING1 : return("CS_RING1");
	case CS_RING2 : return("CS_RING2");
	case CS_HUMAN : return("CS_HUMAN");
	case CS_ANSWER : return("CS_ANSWER");
	case CS_DIALTON : return("CS_DIALTON");

	case CS_SILENCE : return("CS_SILENCE");
	case CS_RNGNOANS : return("CS_RNGNOANS");
	case CS_G2DETCT : return("CS_G2DETCT");
	case CS_SITDETCT : return("CS_SITDETCT");
	case CS_QUIET : return("CS_QUIET");
	case CS_SITVACODE : return("CS_SITVACODE");
	case CS_SITREORD : return("CS_SITREORD");
	case CS_SITNOCIR : return("CS_SITNOCIR");
	case CS_CNGDETCT : return("CS_CNGDETCT");
	case CS_RMTOFFHK : return("CS_RMTOFFHK");

	case CS_SPECIALCP : return("CS_SPECIALCP");
	case CS_ISDN_CALL_PROGRESS : return("CS_ISDN_CALL_PROGRESS");
	case CS_ISDN_CALL_COLLISION : return("CS_ISDN_CALL_COLLISION");

	case CS_CUSTOM_DIS_FREQ0: return("CS_CUSTOM_DIS_FREQ0");
	case CS_CUSTOM_DIS_CAD0: return("CS_CUSTOM_DIS_CAD0");
	default: return("CS_CUSTOM_FREQ or CS_CUSTOM_CAD");
	}
}


/****************************************************************
*        NAME 		: char* Brkt_PrintMediaGwState(const int nState)
* DESCRIPTION 	    : Options 결과코드 프린트
*       INPUT 	    : int nState : MediaGW상태 코드
*      OUTPUT       : None
*     RETURNS 		: 상태코드 설명
*    CAUTIONS 		: BRKT SR140
*	   EDITOR 		: CGLEE
* MODIFY DATE 	    : 2024.03.11
****************************************************************/
char* Brkt_PrintMediaGwState(const int nState)
{
	if(nState == IP_CC_GATEWAY_STATUS_DOWN_DEF) { return ("State of MediaGw : Err(Down, IP NetErr...)"); } 
	if(nState == IP_CC_GATEWAY_STATUS_UP_DEF) { return ("State of MediaGw : Good"); } 
	return ("State of MediaGw : Unknown");
}