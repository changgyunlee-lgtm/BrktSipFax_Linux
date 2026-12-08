#ifndef _LINUX_COMPAT_H_
#define _LINUX_COMPAT_H_

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ctype.h>
#include <unistd.h>
#include <time.h>
#include <sys/time.h>
#include <sys/stat.h>
#include <sys/types.h>
#include <pthread.h>
#include <errno.h>
#include <signal.h>
#include <limits.h>

#ifndef INT8
typedef signed char INT8;
#endif

/* Safe null-terminated string copy */
static inline void safe_strcpy(char* dst, size_t dst_size, const char* src)
{
	if (!dst || dst_size == 0) {
		return;
	}
	if (!src) {
		dst[0] = '\0';
		return;
	}
	snprintf(dst, dst_size, "%s", src);
}

/* Safe null-terminated string append */
static inline void safe_strcat(char* dst, size_t dst_size, const char* src)
{
	size_t cur_len;
	if (!dst || dst_size == 0 || !src) {
		return;
	}
	cur_len = strnlen(dst, dst_size);
	if (cur_len >= dst_size - 1) {
		dst[dst_size - 1] = '\0';
		return;
	}
	snprintf(dst + cur_len, dst_size - cur_len, "%s", src);
}

/* Millisecond sleep compatible with Windows Sleep(ms) */
static inline void SleepMs(unsigned int ms)
{
	struct timespec ts;
	ts.tv_sec  = ms / 1000;
	ts.tv_nsec = (long)(ms % 1000) * 1000000L;
	while (nanosleep(&ts, &ts) == -1 && errno == EINTR) {
		/* retry if interrupted by signal */
	}
}

/* Trim leading and trailing whitespace in-place */
static inline char* trim_whitespace(char* str)
{
	char* end;
	while (*str && isspace((unsigned char)*str)) {
		str++;
	}
	if (*str == '\0') {
		return str;
	}
	end = str + strlen(str) - 1;
	while (end > str && isspace((unsigned char)*end)) {
		*end-- = '\0';
	}
	return str;
}

/* POSIX replacement for Windows GetPrivateProfileString */
static inline unsigned int GetPrivateProfileString(
	const char* lpAppName,
	const char* lpKeyName,
	const char* lpDefault,
	char* lpReturnedString,
	unsigned int nSize,
	const char* lpFileName)
{
	FILE* fp;
	char line[1024];
	char section[256];
	int in_section = 0;

	if (!lpReturnedString || nSize == 0) {
		return 0;
	}

	if (lpDefault) {
		snprintf(lpReturnedString, nSize, "%s", lpDefault);
	} else {
		lpReturnedString[0] = '\0';
	}

	if (!lpAppName || !lpKeyName || !lpFileName) {
		return (unsigned int)strlen(lpReturnedString);
	}

	fp = fopen(lpFileName, "r");
	if (!fp) {
		return (unsigned int)strlen(lpReturnedString);
	}

	snprintf(section, sizeof(section), "[%s]", lpAppName);

	while (fgets(line, sizeof(line), fp) != NULL) {
		char* p = trim_whitespace(line);
		if (*p == '\0' || *p == ';' || *p == '#' || (p[0] == '/' && p[1] == '/')) {
			continue;
		}
		if (*p == '[') {
			in_section = (strcasecmp(p, section) == 0);
			continue;
		}
		if (in_section) {
			char* eq = strchr(p, '=');
			if (!eq) {
				continue;
			}
			*eq = '\0';
			char* key = trim_whitespace(p);
			char* val = trim_whitespace(eq + 1);
			if (strcasecmp(key, lpKeyName) == 0) {
				snprintf(lpReturnedString, nSize, "%s", val);
				fclose(fp);
				return (unsigned int)strlen(lpReturnedString);
			}
		}
	}

	fclose(fp);
	return (unsigned int)strlen(lpReturnedString);
}

/* POSIX replacement for Windows GetPrivateProfileInt */
static inline int GetPrivateProfileInt(
	const char* lpAppName,
	const char* lpKeyName,
	int nDefault,
	const char* lpFileName)
{
	char buf[128];
	char def_buf[64];
	char* endptr = NULL;
	long val;
	snprintf(def_buf, sizeof(def_buf), "%d", nDefault);
	GetPrivateProfileString(lpAppName, lpKeyName, def_buf, buf, sizeof(buf), lpFileName);
	errno = 0;
	val = strtol(buf, &endptr, 10);
	if (endptr == buf || errno == ERANGE || val < INT_MIN || val > INT_MAX) {
		return nDefault;
	}
	return (int)val;
}

/* POSIX replacement for Windows WritePrivateProfileString */
static inline int WritePrivateProfileString(
	const char* lpAppName,
	const char* lpKeyName,
	const char* lpString,
	const char* lpFileName)
{
	FILE* fp;
	FILE* tmp_fp;
	char tmp_path[512];
	char line[1024];
	char orig_line[1024];
	char section[256];
	int in_section = 0;
	int section_found = 0;
	int key_written = 0;

	if (!lpAppName || !lpKeyName || !lpString || !lpFileName) {
		return 0;
	}

	snprintf(tmp_path, sizeof(tmp_path), "%s.tmp.%ld", lpFileName, (long)getpid());
	snprintf(section, sizeof(section), "[%s]", lpAppName);

	fp = fopen(lpFileName, "r");
	tmp_fp = fopen(tmp_path, "w");
	if (!tmp_fp) {
		if (fp) fclose(fp);
		return 0;
	}

	if (fp) {
		while (fgets(orig_line, sizeof(orig_line), fp) != NULL) {
			strncpy(line, orig_line, sizeof(line) - 1);
			line[sizeof(line) - 1] = '\0';
			char* p = trim_whitespace(line);

			if (*p == '[') {
				if (in_section && !key_written) {
					fprintf(tmp_fp, "%s = %s\n", lpKeyName, lpString);
					key_written = 1;
				}
				in_section = (strcasecmp(p, section) == 0);
				if (in_section) {
					section_found = 1;
				}
				fputs(orig_line, tmp_fp);
				continue;
			}

			if (in_section && *p != '\0' && *p != ';' && *p != '#' && !(p[0] == '/' && p[1] == '/')) {
				char* eq = strchr(p, '=');
				if (eq) {
					*eq = '\0';
					char* key = trim_whitespace(p);
					if (strcasecmp(key, lpKeyName) == 0) {
						fprintf(tmp_fp, "%s = %s\n", lpKeyName, lpString);
						key_written = 1;
						continue;
					}
				}
			}

			fputs(orig_line, tmp_fp);
		}
		fclose(fp);
	}

	if (!section_found) {
		fprintf(tmp_fp, "\n[%s]\n%s = %s\n", lpAppName, lpKeyName, lpString);
	} else if (in_section && !key_written) {
		fprintf(tmp_fp, "%s = %s\n", lpKeyName, lpString);
	}

	if (ferror(tmp_fp) || fclose(tmp_fp) != 0) {
		unlink(tmp_path);
		return 0;
	}
	if (rename(tmp_path, lpFileName) != 0) {
		unlink(tmp_path);
		return 0;
	}
	return 1;
}

#endif /* _LINUX_COMPAT_H_ */
