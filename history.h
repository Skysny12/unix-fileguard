
#ifndef HISTORY_H
#define HISTORY_H

#include <stddef.h>
#include <sys/types.h>

// 파일 수정 및 복구 전 자동 백업
int backup_file(int fd, const char *filename,
                pid_t client_pid, const char *action);

// 변경 이력 조회 결과를 문자열 버퍼에 저장
int list_history(const char *filename,
                 char *buffer, size_t size);

// 이전 버전 복구
int restore_file(const char *filename, int version,
                 pid_t client_pid);

#endif

