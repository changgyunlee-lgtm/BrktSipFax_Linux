#ifndef _GLOBAL_PARAM_H
#define _GLOBAL_PARAM_H

#define MAX_SIZE_08             8
#define MAX_SIZE_16             16
#define MAX_SIZE_32             32
#define MAX_SIZE_64             64
#define MAX_SIZE_128            128
#define MAX_SIZE_256            256
#define MAX_SIZE_512            512
#define MAX_SIZE_1024           1024
#define MAX_STRING_SIZE         1024
#define MAX_WRITE_BUFF_SIZE     2048

#define MAX_PATH_SIZE           256

#ifndef TRUE
#define TRUE 1
#endif
#ifndef FALSE
#define FALSE 0
#endif

#define YES 1
#define NO 0

#define MAX_SPEED_4800  1
#define MAX_SPEED_9600  2
#define MAX_SPEED_14400 3
#define MAX_SPEED_33600 4

// ecm 사용 여부 설정
#define USE_ECM_YES 1           // CFG 무시하고 강제로 사용
#define USE_ECM_NO -1           // CFG 무시하고 강제로 사용하지 않음
#define USE_ECM_CFG_DEFALUT 0   // CFG 그대로 사용

// 호 분석 결과
#define CP_DATA_NO 0
#define CP_FAX 1
#define CP_ANSM 2
#define CP_HUMAN 3
#define CP_OTHER 4
#define CP_TIMEOUT 5

// inbound호 reject 코드
#define UNALOCATE_NUM 1         // 결번
#define SERVICENUM_CHANGED 2    // 서비스 번호 변경

// 팩스 송신/수신
#define FAX_DIR_IN 0
#define FAX_DIR_OUT 1

// 팩스 송신 결과 (실패, 부분성공, 성공)
#define SENDFAX_ERROR    -1
#define SENDFAX_COMPLITE  0
#define SENDFAX_PARTIAL   1

// 팩스 수신 결과 (실패, 부분성공, 성공)
#define RCVFAX_ERROR    -1
#define RCVFAX_COMPLITE  0
#define RCVFAX_PARTIAL   1

#define RING_DETECT_ON_STATIC_OFF 0
#define RING_STATIC_ON -1
#define RING_DETECT_ON 1

#define MAKECALL_ERR -1         // MAKECALL ERROR
#define MAKECALL_RINGDETECT 0   // RING DETECT
#define MAKECALL_TIMEOUT 1      // WAITRING TIMEOUT
#define MAKECALL_UNEXPECTED 2   // 예상하지 못한 STATE 검출

#define WAITCALL_ERR -1         // WAIT CALL ERROR
#define WAITCALL_RINGDETECT 0   // RING DETECT
#define WAITCALL_TIMEOUT 1      // WAITRING TIMEOUT
#define WAITCALL_UNEXPECTED 2   // 예상하지 못한 STATE 검출

#define ANSWERCALL_ERR -1       // ANSWERCALL ERROR
#define ANSWERCALL_SUCCESS 0    // ANSWERCALL 완료

enum {
	ERR_NO = 0,
	ERR_APP,
	ERR_TIFF,
	ERR_FaxBeginSendTiff,
};

// file open 방식
#define FILE_OPEN_READ 0        // 읽기 방식
#define FILE_OPEN_WRITE 1       // 쓰기 방식

// Linux Brooktrout 설정 파일 경로
#define BTCALL_CFG      "/usr/sys/brooktrout/boston/config/btcall.cfg"
#define CALLCONTROL_CFG "/usr/sys/brooktrout/boston/config/callctrl.cfg"

#define FAX_TRANSPORT_PROTOCOL_DEFAULT   0
#define FAX_TRANSPORT_PROTOCOL_RTP       1
#define FAX_TRANSPORT_PROTOCOL_RTP_ONLY  2

enum {
	SIP_GW_DEVICE = -2,
	ALL_DEVICES = -1,

	USER_INFO = 0,
	USER_APICALL,
	BRKT_SIP_EVENT,
	BRKT_SIP_STATE,
	BRKT_SIP_MISC,
	BRKT_SIP_APICALL,
	BRKT_SIP_APICALL_RETURN,
	BRKT_SIP_APIERR,

	BRKT_FAX_EVENT = 40,
	BRKT_FAX_SUB,
	BRKT_FAX_STATE,
	BRKT_FAX_MISC,
	BRKT_FAX_APICALL,
	BRKT_FAX_APIERR,

	NEW_EVENT = 100,
	USER_WITH_NULL,
};

#endif
